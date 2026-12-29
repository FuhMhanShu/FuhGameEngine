#include <fuhgame/runtime/effect_particle_renderer.hpp>

#include <fuhgl/gl/loader.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace fuhgame::runtime {
namespace particles = fuhglgraphics::particles;

std::size_t EffectParticleRenderer::warmUp(std::size_t requested) noexcept {
    auto& api = fuhgl::gl::functions();
    if (!fuhgl::gl::isInitialized() || !api.glVertexAttribDivisor || !api.glDrawArraysInstanced) return allocatedCount();
    requested = std::min(requested, maxSystems);
    particles::EmitterConfig emitter;
    emitter.rate = 0.f;
    auto allocated = allocatedCount();
    try {
        for (auto& resource : resources_) {
            if (allocated >= requested) break;
            if (resource.instance || resource.system) continue;
            auto system = std::make_unique<particles::ParticleSystem>();
            if (!system->create(particlesPerSystem, emitter)) break;
            resource.system = std::move(system);
            ++allocated;
            ++createdCount_;
        }
        if (!ribbons_ && !ribbonCreateFailed_ && requested > 0) {
            auto renderer = std::make_unique<fuhglgraphics::render::RibbonRenderer>();
            if (renderer->create()) ribbons_ = std::move(renderer);
            else ribbonCreateFailed_ = true;
        }
    } catch (...) {
        // Warming is optional. The gameplay and existing idle resources remain usable.
    }
    return allocated;
}

void EffectParticleRenderer::onEffectLayer(EffectTransition transition, const EffectLayerView& view) noexcept {
    if (transition != EffectTransition::Stop) return;
    for (auto& resource : resources_) {
        if (resource.instance != view.instance || resource.layerIndex != view.layerIndex) continue;
        // Detach immediately even without another tick. Retain only healthy
        // storage in this renderer's current-context pool; idle is not drawable.
        if (resource.system && !resource.system->isReady()) resource.system.reset();
        resource.instance = {};
        resource.layerIndex = 0;
        resource.failed = false;
    }
}

void EffectParticleRenderer::onEffectAdvance(const EffectPool& pool, double seconds) noexcept {
    pendingCount_ = 0;
    pool.forEachActiveLayer([&](const EffectLayerView& view) {
        particles::EmitterConfig emitter;
        if (!effectEmitterConfig(view, emitter)) return;

        auto resource = std::find_if(resources_.begin(), resources_.end(), [&](const Resource& current) {
            return current.instance == view.instance && current.layerIndex == view.layerIndex;
        });
        if (resource == resources_.end()) {
            // Prefer a previously allocated idle slot before allocating more.
            resource = std::find_if(resources_.begin(), resources_.end(), [](const Resource& current) {
                return !current.instance && current.system;
            });
            if (resource == resources_.end())
                resource = std::find_if(resources_.begin(), resources_.end(), [](const Resource& current) {
                    return !current.instance;
                });
            if (resource == resources_.end()) { ++pendingCount_; return; }
            resource->instance = view.instance;
            resource->layerIndex = view.layerIndex;
            try {
                // Older contexts may not expose instancing. Do not call null
                // entry points or prevent the game from continuing without VFX.
                auto& api = fuhgl::gl::functions();
                if (fuhgl::gl::isInitialized() && api.glVertexAttribDivisor && api.glDrawArraysInstanced) {
                    if (resource->system) {
                        // Same context, capacity and backend: reset simulation
                        // state, not the programs, buffers or vertex arrays.
                        if (resource->system->reset(emitter)) ++reusedCount_;
                        else resource->system.reset();
                    } else {
                        auto system = std::make_unique<particles::ParticleSystem>();
                        if (system->create(particlesPerSystem, emitter)) {
                            resource->system = std::move(system);
                            ++createdCount_;
                        }
                    }
                } else {
                    resource->system.reset();
                }
            } catch (...) {
                // A failed reset must never publish an old simulation as active.
                resource->system.reset();
                // The logical scheduler must remain noexcept even if resource
                // allocation fails; keep other effects and gameplay running.
            }
            if (!resource->system) {
                resource->failed = true;
                std::fprintf(stderr, "VFX: particle layer unavailable (slot %zu, layer %zu)\n",
                             view.instance.slot, view.layerIndex);
            }
        }
        if (!resource->system) return;
        try {
            resource->system->setEmitter(emitter);
            // At a crossed start boundary simulate only its active portion.
            // Limit presentation catch-up after an unusually large time jump.
            const double activeSeconds = std::max(0.0, view.elapsed - view.layer->start);
            const float delta = float(std::min({seconds, activeSeconds, effectPresentationCatchup}));
            static_assert(particlesPerSystem == project::EffectLayer::maxBurstCount);
            if (delta > 0.f) resource->system->update(delta, effectBurstCount(view));
        } catch (...) {
            resource->system.reset();
            resource->failed = true;
            std::fprintf(stderr, "VFX: particle simulation allocation failed\n");
        }
    });
}

std::vector<const particles::ParticleSystem*> EffectParticleRenderer::systems(const fuhgl::Camera& camera) const {
    std::vector<const particles::ParticleSystem*> systems;
    for (const auto& resource : resources_)
        if (resource.instance && resource.system && resource.system->isReady())
            systems.push_back(resource.system.get());
    // Alpha blending is order-dependent. Sort whole systems back-to-front
    // when any layer uses alpha; particle-level sorting is not provided by
    // Graphics. Keep additive-only order unchanged for existing recipes.
    if (std::any_of(systems.begin(), systems.end(), [](const auto* system) {
            return system->emitter().blend == particles::BlendMode::Alpha;
        })) {
        const auto eye = camera.eye();
        const auto distance = [&](const auto* system) {
            const auto position = system->emitter().position;
            const double x = double(position.x) - eye.x, y = double(position.y) - eye.y,
                         z = double(position.z) - eye.z;
            return x*x + y*y + z*z;
        };
        if (std::isfinite(eye.x) && std::isfinite(eye.y) && std::isfinite(eye.z))
            std::stable_sort(systems.begin(), systems.end(), [&](const auto* first, const auto* second) {
                return distance(first) > distance(second);
            });
    }
    return systems;
}

std::size_t EffectParticleRenderer::draw(const fuhgl::Camera& camera, float aspect, const EffectPool* pool) const {
    auto drawn = particles::drawForwardParticles(camera, aspect, systems(camera));
    if (!pool || ribbonCreateFailed_) return drawn;
    const auto paths = gatherEffectRibbons(*pool);
    if (paths.empty()) return drawn;
    if (!ribbons_) {
        auto renderer = std::make_unique<fuhglgraphics::render::RibbonRenderer>();
        if (!renderer->create()) {
            ribbonCreateFailed_ = true;
            return drawn;
        }
        ribbons_ = std::move(renderer);
    }
    for (const auto& path : paths)
        if (ribbons_->draw(camera, aspect, path.points.data(), path.count, path.blend)) ++drawn;
    return drawn;
}

std::size_t EffectParticleRenderer::readyCount() const noexcept {
    return std::count_if(resources_.begin(), resources_.end(), [](const Resource& resource) {
        return resource.instance && resource.system && resource.system->isReady();
    });
}

std::size_t EffectParticleRenderer::allocatedCount() const noexcept {
    return std::count_if(resources_.begin(), resources_.end(), [](const Resource& resource) {
        return bool(resource.system);
    });
}

std::size_t EffectParticleRenderer::idleCount() const noexcept {
    return std::count_if(resources_.begin(), resources_.end(), [](const Resource& resource) {
        return !resource.instance && bool(resource.system);
    });
}

std::size_t EffectParticleRenderer::failedCount() const noexcept {
    return std::count_if(resources_.begin(), resources_.end(), [](const Resource& resource) {
        return resource.failed;
    });
}

void EffectParticleRenderer::clear() noexcept {
    ribbons_.reset();
    ribbonCreateFailed_ = false;
    for (auto& resource : resources_) resource = {};
    pendingCount_ = 0;
    createdCount_ = 0;
    reusedCount_ = 0;
}

} // namespace fuhgame::runtime

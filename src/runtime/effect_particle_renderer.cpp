#include <fuhgame/runtime/effect_particle_renderer.hpp>

#include <fuhgl/gl/loader.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace fuhgame::runtime {
namespace particles = fuhglgraphics::particles;

void EffectParticleRenderer::onEffectLayer(EffectTransition transition, const EffectLayerView& view) noexcept {
    if (transition != EffectTransition::Stop) return;
    for (auto& resource : resources_)
        if (resource.instance == view.instance && resource.layerIndex == view.layerIndex)
            resource = {}; // release even when there is no subsequent tick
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
                    auto system = std::make_unique<particles::ParticleSystem>();
                    if (system->create(particlesPerSystem, emitter)) resource->system = std::move(system);
                }
            } catch (...) {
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
            const float delta = float(std::min({seconds, activeSeconds, 0.1}));
            if (delta > 0.f) resource->system->update(delta);
        } catch (...) {
            resource->system.reset();
            resource->failed = true;
            std::fprintf(stderr, "VFX: particle simulation allocation failed\n");
        }
    });
}

std::size_t EffectParticleRenderer::draw(const fuhgl::Camera& camera, float aspect) const {
    std::vector<const particles::ParticleSystem*> systems;
    for (const auto& resource : resources_)
        if (resource.system) systems.push_back(resource.system.get());
    return particles::drawForwardParticles(camera, aspect, systems);
}

std::size_t EffectParticleRenderer::readyCount() const noexcept {
    return std::count_if(resources_.begin(), resources_.end(), [](const Resource& resource) {
        return bool(resource.system);
    });
}

std::size_t EffectParticleRenderer::failedCount() const noexcept {
    return std::count_if(resources_.begin(), resources_.end(), [](const Resource& resource) {
        return resource.failed;
    });
}

void EffectParticleRenderer::clear() noexcept {
    for (auto& resource : resources_) resource = {};
    pendingCount_ = 0;
}

} // namespace fuhgame::runtime

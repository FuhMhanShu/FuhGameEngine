#include <fuhgame/runtime/effect_particle_renderer.hpp>
#include <fuhgame/runtime/effect_fires.hpp>

#include <fuhgl/gl/loader.hpp>
#include "effect_texture_upload.hpp"

#include <algorithm>
#include <array>
#include <tuple>
#include <optional>
#include <cmath>
#include <cstdio>

namespace fuhgame::runtime {
namespace particles = fuhglgraphics::particles;



std::size_t EffectParticleRenderer::spriteTextureCount() const noexcept {
    return std::count_if(sprites_.begin(), sprites_.end(), [](const auto& entry) { return !entry.expired(); });
}

std::size_t EffectParticleRenderer::spriteTextureBytes() const noexcept {
    std::size_t bytes = 0;
    for (const auto& entry : sprites_)
        if (const auto resident = entry.lock()) bytes += resident->bytes;
    return bytes;
}

EffectParticleRenderer::SpriteLease EffectParticleRenderer::acquireSprite(
        const std::shared_ptr<const project::ImportedEffectAsset>& asset) {
    if (!asset || !asset->texture) return {};
    auto freeSlot = sprites_.end();
    for (auto entry = sprites_.begin(); entry != sprites_.end(); ++entry) {
        if (const auto resident = entry->lock()) {
            if (resident->asset == asset) return resident;
        } else if (freeSlot == sprites_.end()) freeSlot = entry;
    }
    if (freeSlot == sprites_.end()) return {};

    // Public registerRecipe callers can also provide snapshots. Recheck the
    // actual pack/extent before using its pointer or accounting GPU bytes.
    project::ImportedEffectTexture extent;
    std::string error;
    if (!project::validateImportedEffectTexture(*asset, extent, error) ||
        extent.width != asset->texture->width || extent.height != asset->texture->height) return {};
    const auto bytes = std::size_t(extent.width) * extent.height * 4;
    if (bytes > maxSpriteBytes - spriteTextureBytes()) return {};
    using namespace fuhgl::gl;
    auto& api = functions();
    if (!isInitialized() || !api.glGetIntegerv || !api.glPixelStorei || !api.glBindBuffer ||
        !api.glGetError || !api.glActiveTexture || !api.glBindTexture) return {};

    auto candidate = std::make_shared<SpriteTexture>();
    candidate->asset = asset;
    candidate->bytes = bytes;
    if (!candidate->texture.create(fuhgl::Texture::Target::Tex2D)) return {};
    {
        detail::EffectTextureUploadState state;
        candidate->texture.bind(state.unit());
        candidate->texture.setImage2D(0, GL_RGBA8, extent.width, extent.height,
                                      GL_RGBA, GL_UNSIGNED_BYTE, asset->bytes.data() + 16);
        candidate->texture.setParameteri(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        candidate->texture.setParameteri(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        candidate->texture.setParameteri(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        candidate->texture.setParameteri(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    if (api.glGetError() != GL_NO_ERROR) return {};
    *freeSlot = candidate;
    return candidate;
}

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
    if (transition == EffectTransition::Start) {
        if (view.layer && view.layer->kind == project::EffectLayerKind::Decal) {
            if (!decalPresentationEnabled_ || !view.spriteAssetLease ||
                view.layer->color[3] * view.layer->intensity <= 0.0) return;
            auto slot = std::find_if(decalResources_.begin(), decalResources_.end(),
                                    [](const DecalResource& current) { return !current.instance; });
            if (slot == decalResources_.end()) return;
            // Keep the identity even when acquisition fails. Never retry
            // an active window after another layer frees budget.
            slot->instance = view.instance;
            slot->layerIndex = view.layerIndex;
            try {
                slot->sprite = acquireSprite(view.spriteAssetLease);
            } catch (...) {
                // Optional presentation; the logical effect remains active.
            }
            return;
        }
        if (!view.layer || view.layer->kind != project::EffectLayerKind::Trail ||
            !view.layer->ribbon || !view.spriteAssetLease) return;
        auto slot = std::find_if(ribbonResources_.begin(), ribbonResources_.end(),
                                 [](const RibbonResource& current) { return !current.instance; });
        if (slot == ribbonResources_.end()) return;
        slot->instance = view.instance;
        slot->layerIndex = view.layerIndex;
        try {
            slot->sprite = acquireSprite(view.spriteAssetLease);
        } catch (...) {
            // Optional visual resource; preserve the active logical window.
        }
        if (!slot->sprite)
            std::fprintf(stderr, "VFX: ribbon texture unavailable, using untextured path\n");
        return;
    }
    for (auto& resource : decalResources_)
        if (resource.instance == view.instance && resource.layerIndex == view.layerIndex)
            resource = {};
    for (auto& resource : ribbonResources_)
        if (resource.instance == view.instance && resource.layerIndex == view.layerIndex)
            resource = {};

    for (auto& resource : resources_) {
        if (resource.instance != view.instance || resource.layerIndex != view.layerIndex) continue;
        release(resource);
    }
}

// Detach immediately even without another tick. Retain only healthy storage
// in this renderer's current-context pool; idle is not drawable.
void EffectParticleRenderer::release(Resource& resource) noexcept {
    if (resource.system && (!resource.system->isReady() ||
                            !resource.system->setSpriteTexture(nullptr))) resource.system.reset();
    resource.sprite.reset();
    resource.instance = {};
    resource.layerIndex = 0;
    resource.failed = false;
    resource.standIn = false;
}

void EffectParticleRenderer::setFireStandIn(bool enabled) noexcept {
    fireStandIn_ = enabled;
    if (!enabled) for (auto& resource : resources_) if (resource.standIn) release(resource);
}

bool EffectParticleRenderer::computed() noexcept {
    return fuhgl::gl::isInitialized() && fuhgl::gl::functions().glDispatchCompute;
}

void EffectParticleRenderer::onEffectAdvance(const EffectPool& pool, double seconds) noexcept {
    try { trails_.advance(pool, seconds); } catch (...) { trails_.clear(); } // only the picture
    pendingCount_ = 0;
    // More layers than places: the nearest keep theirs. Equal distances stay in
    // the order of the pool, so nothing flickers between two of them.
    const std::size_t places = std::min(budget_.systems, maxSystems);
    struct Wish { double far; std::size_t slot, layer; };
    std::array<Wish, maxSystems> nearest; // a heap, its farthest in front
    std::size_t kept = 0;
    bool full = false;
    const auto distance = [&](const EffectLayerView& view) {
        if (!budget_.eye) return 0.0;
        const double x = double(view.position.x) - budget_.eye->x, y = double(view.position.y) - budget_.eye->y, z = double(view.position.z) - budget_.eye->z;
        const double far = x * x + y * y + z * z;
        return std::isfinite(far) ? far : 1e30;
    };
    const auto before = [](const Wish& a, const Wish& b) { return std::tie(a.far, a.slot, a.layer) < std::tie(b.far, b.slot, b.layer); };
    const auto particleLayer = [&](const EffectLayerView& view) {
        return view.layer->kind == project::EffectLayerKind::Particles || (fireStandIn_ && view.layer->kind == project::EffectLayerKind::Fire);
    };
    pool.forEachActiveLayer([&](const EffectLayerView& view) {
        if (!particleLayer(view)) return;
        const Wish wish{distance(view), view.instance.slot, view.layerIndex};
        if (kept == places) {
            full = true;
            if (!kept || !before(wish, nearest.front())) return;
            std::pop_heap(nearest.begin(), nearest.begin() + std::ptrdiff_t(kept--), before);
        }
        nearest[kept++] = wish;
        std::push_heap(nearest.begin(), nearest.begin() + std::ptrdiff_t(kept), before);
    });
    std::optional<Wish> last; // the farthest that is still drawn, when not all are
    if (full) last = kept ? nearest.front() : Wish{-1.0, 0, 0};
    const auto drawn = [&](const EffectLayerView& view) { return !last || !before(*last, {distance(view), view.instance.slot, view.layerIndex}); };
    if (last) pool.forEachActiveLayer([&](const EffectLayerView& view) {
        if (!particleLayer(view) || drawn(view)) return;
        for (auto& resource : resources_) if (resource.instance == view.instance && resource.layerIndex == view.layerIndex) release(resource);
    });
    pool.forEachActiveLayer([&](const EffectLayerView& active) {
        if (!particleLayer(active)) return;
        auto view = active;
        std::optional<project::EffectLayer> flame;
        if (active.layer->kind == project::EffectLayerKind::Fire) {
            try { flame = effectFireStandIn(*active.layer); } catch (...) { return; }
            view.layer = &*flame;
        }
        particles::EmitterConfig emitter;
        if (!effectEmitterConfig(view, emitter)) return;
        if (!drawn(view)) { ++pendingCount_; return; }
        const float share = budget_.at({view.position.x, view.position.y, view.position.z});
        emitter.rate *= share;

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
            resource->standIn = flame.has_value();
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
            // The selection is borrowed by Graphics. Keep the immutable lease
            // until Stop or system destruction; an unsupported upload/budget
            // falls back to the existing untextured effect, not gameplay failure.
            if (resource->system && view.spriteAssetLease) {
                try {
                    auto sprite = acquireSprite(view.spriteAssetLease);
                    if (sprite && resource->system->setSpriteTexture(&sprite->texture))
                        resource->sprite = std::move(sprite);
                } catch (...) {
                    // Optional presentation resource; simulation remains valid.
                }
                if (!resource->sprite)
                    std::fprintf(stderr, "VFX: sprite unavailable, using untextured particles\n");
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
            if (delta > 0.f) resource->system->update(delta, budget_.births(effectBurstCount(view), share));
        } catch (...) {
            resource->system.reset();
            resource->sprite.reset();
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

fuhglgraphics::render::RibbonDraw EffectParticleRenderer::ribbonDraw(const EffectRibbonPath& path) const noexcept {
    auto draw = path.draw();
    if (!path.textureAsset) return draw;
    for (const auto& resource : ribbonResources_) {
        if (resource.instance == path.instance && resource.layerIndex == path.layerIndex &&
            resource.sprite && resource.sprite->asset == path.textureAsset) {
            draw.texture = &resource.sprite->texture;
            break;
        }
    }
    return draw;
}

void EffectParticleRenderer::setDecalPresentationEnabled(bool enabled) noexcept {
    decalPresentationEnabled_ = enabled;
    if (!enabled)
        for (auto& resource : decalResources_) resource = {};
}

std::vector<fuhglgraphics::render::Decal> EffectParticleRenderer::decalDraws(const EffectPool& pool) const {
    std::vector<fuhglgraphics::render::Decal> draws;
    if (!decalPresentationEnabled_) return draws;
    for (const auto& box : gatherEffectDecals(pool)) {
        const auto resource = std::find_if(decalResources_.begin(), decalResources_.end(),
            [&](const DecalResource& current) {
                return current.instance == box.instance && current.layerIndex == box.layerIndex &&
                       current.sprite && current.sprite->asset == box.textureAsset;
            });
        if (resource == decalResources_.end()) continue;
        auto draw = box.decal;
        draw.albedoTexture = &resource->sprite->texture;
        draws.push_back(draw);
    }
    return draws;
}

std::size_t EffectParticleRenderer::draw(const fuhgl::Camera& camera, float aspect, const EffectPool* pool) const {
    auto drawn = particles::drawForwardParticles(camera, aspect, systems(camera));
    if (!pool || ribbonCreateFailed_) return drawn;
    const auto paths = ribbonPaths(*pool);
    if (paths.empty()) return drawn;
    if (!ribbons_) {
        auto renderer = std::make_unique<fuhglgraphics::render::RibbonRenderer>();
        if (!renderer->create()) {
            ribbonCreateFailed_ = true;
            return drawn;
        }
        ribbons_ = std::move(renderer);
    }
    for (const auto& path : paths) {
        const auto description = ribbonDraw(path);
        if (ribbons_->draw(camera, aspect, description.points, description.count,
                           description.blend, description.texture)) ++drawn;
    }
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
    for (auto& resource : resources_) {
        // Assignment alone would release the lease before its borrowing system.
        resource.system.reset();
        resource = {};
    }
    for (auto& resource : ribbonResources_) resource = {};
    for (auto& resource : decalResources_) resource = {};
    for (auto& sprite : sprites_) sprite.reset();
    trails_.clear();
    pendingCount_ = 0;
    createdCount_ = 0;
    reusedCount_ = 0;
}

} // namespace fuhgame::runtime

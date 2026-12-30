#pragma once

#include <fuhgame/runtime/effect_pool.hpp>
#include <fuhgl/render/light.hpp>
#include <fuhglgraphics/particles/particle_system.hpp>
#include <fuhglgraphics/render/ribbon.hpp>

namespace fuhgame::runtime {

/// Translate a validated particle layer into the existing graphics emitter
/// configuration, including optional v1 emitter parameters. Sprite uploads are separate
/// context-owned resources in EffectParticleRenderer.
/// No GL resources are created; wrong layer types leave output unchanged.
bool effectEmitterConfig(const EffectLayerView& view, fuhglgraphics::particles::EmitterConfig& output) noexcept;

/// Maximum presentation catch-up in seconds (continuous and discrete births).
inline constexpr double effectPresentationCatchup = 0.1;

/// Discrete births in the final active interval of an advance. A zero-time
/// burst is consumed on the first positive tick; missed intervals are dropped.
/// Returns at most the fixed per-system particle budget, independent of rate.
int effectBurstCount(const EffectLayerView& view) noexcept;

/// Translate a light layer into a Core point light, without a GL context.
bool effectPointLight(const EffectLayerView& view, fuhgl::render::Light& output) noexcept;

/// Owned frame-local path storage; create borrowed draws only after collection.
struct EffectRibbonPath {
    std::array<fuhglgraphics::render::RibbonPoint, fuhglgraphics::render::maxRibbonPoints> points{};
    std::size_t count = 0;
    EffectHandle instance;
    std::size_t layerIndex = 0;
    std::shared_ptr<const project::ImportedEffectAsset> textureAsset;
    fuhglgraphics::render::RibbonBlend blend = fuhglgraphics::render::RibbonBlend::Alpha;
    fuhglgraphics::render::RibbonDraw draw() const noexcept { return {points.data(), count, blend}; }
};

/// Current active static paths in slot/layer order, respecting the Graphics frame cap.
std::vector<EffectRibbonPath> gatherEffectRibbons(const EffectPool& pool);

/// Append transient lights in slot/layer order, respecting the shared Core
/// light budget. Existing scene lights retain priority. Returns added count.
std::size_t appendEffectLights(const EffectPool& pool, std::vector<fuhgl::render::Light>& lights,
                               std::size_t budget = fuhgl::render::kMaxLights);

} // namespace fuhgame::runtime

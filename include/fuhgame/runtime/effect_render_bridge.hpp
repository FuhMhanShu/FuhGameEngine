#pragma once

#include <fuhgame/runtime/effect_budget.hpp>
#include <fuhgame/runtime/effect_pool.hpp>
#include <fuhgame/runtime/effect_trails.hpp>
#include <fuhgl/render/light.hpp>
#include <fuhglgraphics/particles/particle_system.hpp>
#include <fuhglgraphics/render/ribbon.hpp>
#include <fuhglgraphics/render/decals.hpp>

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
/// `steady`: for players who cannot bear flashes. A window shorter than half a
/// second gives no light, a longer one shines with the mean of its curve and
/// comes and goes softly. False also when nothing is left to shine.
bool effectPointLight(const EffectLayerView& view, fuhgl::render::Light& output, bool steady = false) noexcept;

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

/// Current active paths in slot/layer order, respecting the Graphics frame cap.
/// Moving bands need `trails`; they get thinner and fainter toward their end.
std::vector<EffectRibbonPath> gatherEffectRibbons(const EffectPool& pool, const EffectTrails* trails = nullptr);

/// Owned frame-local decal candidate. No GL texture is bound here: the
/// context-owned adapter must resolve the texture lease before submitting it.
/// Identity permits matching the same active layer across frames, without
/// borrowing a recipe pointer or retaining a GPU handle across pool mutations.
struct EffectDecalBox {
    fuhglgraphics::render::Decal decal;
    EffectHandle instance;
    std::size_t layerIndex = 0;
    std::shared_ptr<const project::ImportedEffectAsset> textureAsset;
};

/// Collect at most kMaxDecals active textured boxes in deterministic slot/layer
/// order. Missing textures, zero opacity and out-of-bounds positions are omitted.
/// A recipe's size is the full side length, color RGB is tint, alpha times
/// intensity (clamped to one) is opacity. No renderer or GL resources involved.
std::vector<EffectDecalBox> gatherEffectDecals(const EffectPool& pool);

/// Append transient lights in slot/layer order, respecting the shared Core
/// light budget. Existing scene lights retain priority. Returns added count.
std::size_t appendEffectLights(const EffectPool& pool, std::vector<fuhgl::render::Light>& lights,
                               std::size_t budget = fuhgl::render::kMaxLights, bool steady = false);
/// The nearest `budget.lights` of them, steady if the budget says so.
std::size_t appendEffectLights(const EffectPool& pool, std::vector<fuhgl::render::Light>& lights, const EffectBudget& budget);

} // namespace fuhgame::runtime

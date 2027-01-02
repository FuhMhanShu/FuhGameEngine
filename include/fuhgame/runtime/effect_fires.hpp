#pragma once

/// @file effect_fires.hpp
/// @brief The "fire" and "haze" layers of running effects: volumetric flames and
/// shimmering air for the deferred renderer, a particle flame for every other one. GL-free.

#include <fuhgame/runtime/effect_pool.hpp>
#include <fuhglgraphics/render/fire.hpp>

#include <vector>

namespace fuhgame::runtime {

/// The renderer looks at this many of them per picture.
inline constexpr std::size_t maxEffectFires = 4;
/// Real hot air bends light so little that nobody sees it from a game's camera.
inline constexpr float effectHazeScale = 30.f;

/// One layer as a source of the renderer; false for any other kind or when it has burnt out.
/// A fire is as high as the layer's size and brings its own hot air. A haze is hot air alone,
/// as high as the size, its intensity scales the shimmer. Both grow and fade for a moment at
/// the ends of their window, except where a loop joins its own beginning.
/// `seconds` is a clock that never jumps back with the loop.
bool effectFireSource(const EffectLayerView& view, double seconds, fuhglgraphics::render::FireSource& output) noexcept;

/// The nearest sources to the eye, at most `most`.
std::vector<fuhglgraphics::render::FireSource> gatherEffectFires(const EffectPool& pool, const fuhgl::math::Vec3& eye, double seconds,
                                                                 std::size_t most = maxEffectFires);

/// The particle flame that stands in for a fire layer without the deferred renderer.
project::EffectLayer effectFireStandIn(const project::EffectLayer& fire);

} // namespace fuhgame::runtime

#pragma once

#include <fuhgame/runtime/effect_pool.hpp>
#include <fuhgl/render/light.hpp>
#include <fuhglgraphics/particles/particle_system.hpp>

namespace fuhgame::runtime {

/// Translate a validated particle layer into the existing graphics emitter
/// configuration. Common v1 properties only: optional sprite assets and
/// specialized flame/trail parameters need a later renderer/asset adapter.
/// No GL resources are created; wrong layer types leave output unchanged.
bool effectEmitterConfig(const EffectLayerView& view, fuhglgraphics::particles::EmitterConfig& output) noexcept;

/// Translate a light layer into a Core point light, without a GL context.
bool effectPointLight(const EffectLayerView& view, fuhgl::render::Light& output) noexcept;

/// Append transient lights in slot/layer order, respecting the shared Core
/// light budget. Existing scene lights retain priority. Returns added count.
std::size_t appendEffectLights(const EffectPool& pool, std::vector<fuhgl::render::Light>& lights,
                               std::size_t budget = fuhgl::render::kMaxLights);

} // namespace fuhgame::runtime

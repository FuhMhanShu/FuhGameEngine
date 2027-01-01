#pragma once

/// @file effect_budget.hpp
/// @brief How much of the effects a machine draws and a player wants to see
/// (VFX-E). Only the picture: the logical effects, their sounds and the rules
/// of the game never depend on it. GL-free.

#include <fuhgl/math.hpp>

#include <cstddef>
#include <optional>

namespace fuhgame::runtime {

struct EffectBudget {
    static constexpr float fewest = 0.1f;
    static constexpr float nearMetres = 30.f, farMetres = 90.f, farShare = 0.35f;
    float amount = 1.f;          ///< share of the particles born, `fewest` .. 1
    std::size_t systems = 64;    ///< particle layers at once, the nearest to `eye` first
    std::size_t lights = 64;     ///< lights of effects at once, the nearest first; each one costs at every pixel of a forward renderer
    std::optional<fuhgl::math::Vec3> eye{}; ///< what the player looks at; without it distance does not matter
    bool steadyLight = false;    ///< no flashing: short lights are left out, changing ones shine evenly

    /// Share of the particles of an effect this far away.
    float at(const fuhgl::math::Vec3& place) const noexcept;
    /// A discrete number of births, never rounded to nothing.
    int births(int wanted, float share) const noexcept;
};

/// What decides about the budget.
struct EffectMachine {
    bool computed = true;  ///< particles on the graphics card (compute shaders); false = the processor does it
    bool high = true;      ///< picture "high"
    int saving = 0;        ///< level of the automatic saving, 0 = everything
    int percent = 100;     ///< wish of the player
    bool particles = true; ///< false: none at all, not even computed
    bool flashes = true;   ///< false: the player cannot bear them
};
EffectBudget effectBudget(const EffectMachine& machine, std::optional<fuhgl::math::Vec3> eye = {}) noexcept;

} // namespace fuhgame::runtime

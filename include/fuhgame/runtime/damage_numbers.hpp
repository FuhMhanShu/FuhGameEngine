#pragma once

/// @file damage_numbers.hpp
/// @brief Finds out who was hurt by watching health go down, so that no weapon has to report it. GL-free.

#include <fuhgl/math.hpp>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace fuhgame::runtime {

class DamageNumbers {
public:
    struct Number {
        fuhgl::math::Vec3 at{}; ///< above the target
        float amount = 0.f, age = 0.f, shift = 0.f;
        bool own = false;
        bool critical = false; ///< at least one of the displayed blows was critical
    };
    static constexpr float life = 1.1f;      ///< seconds
    static constexpr float patience = 0.6f;  ///< steady damage (a fight at a wall) is added up this long
    static constexpr std::size_t most = 48;

    /// Once per tick for everything with health. Rising health (healed, upgraded) is not shown.
    void watch(const std::string& id, float health, fuhgl::math::Vec3 above, bool own, std::uint32_t criticalHits = 0);
    /// After all watch() calls of the tick: ages the numbers, forgets who is gone.
    void step(float seconds);
    const std::vector<Number>& numbers() const noexcept { return numbers_; }
    /// "3", "1,5", "0,4", or "6!" for a critical hit (also legible without colour).
    static std::string text(float amount, bool critical = false);

private:
    struct Target { float health = 0.f, sum = 0.f, waited = 0.f; fuhgl::math::Vec3 above{}; bool own = false, seen = true, hit = false, critical = false; std::uint32_t criticalHits = 0; };
    void show(Target& target);
    std::map<std::string, Target> targets_;
    std::vector<Number> numbers_;
    unsigned count_ = 0;
};

} // namespace fuhgame::runtime

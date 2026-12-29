#pragma once

/// @file critical_hit.hpp
/// @brief Optional deterministic melee critical hits, independent of graphics and other random streams.

#include <cmath>
#include <cstdint>

namespace fuhgame::runtime {

struct CriticalHits {
    static constexpr std::uint32_t defaultSeed = 0x9e3779b9u;
    float chance = 0.f; ///< Probability per actual attack, 0..1; disabled by default.
    float multiplier = 1.f; ///< Damage factor when critical, at least 1.
    std::uint32_t seed = defaultSeed; ///< Persist this state to resume the same sequence.
};

struct CriticalHit {
    float damage;
    bool critical;
};

/// The existing xorshift32 pattern used for roaming, with an independent state per hero.
/// Disabled/invalid settings and nonpositive damage leave both the damage and RNG unchanged.
inline CriticalHit rollCriticalHit(float damage, CriticalHits& settings) noexcept {
    if (!(damage > 0.f) || !std::isfinite(damage) || !(settings.chance > 0.f) ||
        settings.chance > 1.f || !std::isfinite(settings.chance) || !(settings.multiplier > 1.f) ||
        !std::isfinite(settings.multiplier)) return {damage, false};
    const float boosted = damage * settings.multiplier;
    if (!std::isfinite(boosted)) return {damage, false};
    auto& seed = settings.seed;
    if (seed == 0u) seed = CriticalHits::defaultSeed;
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    // 24 bits fit exactly in a float; this is always in [0, 1).
    const float roll = float(seed >> 8) / 16777216.f;
    return roll < settings.chance ? CriticalHit{boosted, true} : CriticalHit{damage, false};
}

} // namespace fuhgame::runtime

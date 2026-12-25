#pragma once

/// @file roaming.hpp
/// @brief Scenery that strolls around its place: grazing cattle, villagers, a dog. No NPC: nothing
/// targets it, nothing collides with it, and game rules do not see it.

#include <fuhgl/math.hpp>

#include <cstdint>
#include <functional>

namespace fuhgame::runtime {

struct Roamer {
    // Set by the owner.
    fuhgl::math::Vec3 home{};
    float radius = 6.f;     ///< metres around `home`
    float speed = 1.f;      ///< m/s
    bool dayOnly = false;   ///< goes home at dusk and is away until morning
    std::uint32_t seed = 1; ///< the same seed strolls the same way

    // Written by roam().
    fuhgl::math::Vec3 at{}, goal{};
    float yaw = 0.f;    ///< radians, 0 = +Z
    float walked = 0.f; ///< metres, for the walking frames
    float rest = 0.f;   ///< seconds until the next stroll
    bool walking = false, away = false;
};

/// The straight way between two points is free (no house, no water, ground loaded).
using WayFree = std::function<bool(const fuhgl::math::Vec3& from, const fuhgl::math::Vec3& to)>;
/// Ground height at X/Z.
using GroundAt = std::function<float(float x, float z)>;

/// Puts it on its place.
void startRoaming(Roamer& roamer, float yaw, const GroundAt& ground);
/// One tick. `free` is asked only when a new stroll begins.
void roam(Roamer& roamer, float seconds, bool day, const WayFree& free, const GroundAt& ground);

} // namespace fuhgame::runtime

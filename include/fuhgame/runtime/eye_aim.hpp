#pragma once

/// @file eye_aim.hpp
/// @brief Opt-in, read-only view probe for native modules in the desktop Player.

#include <fuhgame/physics/collision_types.hpp>

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace fuhgame::runtime {

/// A conservative world-aligned volume of a live, targetable actor.
struct AimTarget {
    std::string id;
    physics::Aabb bounds;
};

/// One fixed-tick sample. World geometry wins equal-distance ties; an empty
/// ID never designates an actor. If nothing is hit, point is the range end.
struct EyeAimSample {
    bool valid = false;
    bool world = false;
    std::string target;
    fuhgl::math::Vec3 origin{}, direction{}, point{};
    float distance = 0.f;
};

/// Module owns the request entity and sets range (metres, 0 disables it).
/// Player writes sample immediately before native fixed systems, in Eyes mode.
/// The sample is transient: never serialize it or reuse it on a later tick.
struct EyeAim {
    float range = 0.f;
    EyeAimSample sample{};
};

using AimWorldQuery = std::function<std::optional<physics::RayHit>(
    fuhgl::math::Vec3 start, fuhgl::math::Vec3 end)>;

/// Uses the existing graphics ray/AABB helper, limited by the authoritative
/// world query. Invalid inputs return an invalid sample; no world mutation.
EyeAimSample probeEyeAim(fuhgl::math::Vec3 origin, fuhgl::math::Vec3 direction,
                         float range, const AimWorldQuery& world,
                         const std::vector<AimTarget>& targets);

} // namespace fuhgame::runtime

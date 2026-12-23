#pragma once

/// @file module_bodies.hpp
/// @brief Moving bodies, blasts and sensors a native module creates while the game runs: a boulder
/// that rolls through the streets, a powder barrel it sets off. GL-free, shared by all hosts.

#include <fuhgame/entity/registry.hpp>
#include <fuhgame/physics/dynamic_bodies.hpp>
#include <fuhgame/runtime/combat.hpp>

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace fuhgame::runtime {

/// A module's own entity: a body that falls, rolls and bounces off terrain and houses. The host keeps
/// the lower part up to date. The module destroys the entity, usually once `done` is set.
struct Body {
    std::string at;                      ///< placement it starts from
    fuhgl::math::Vec3 offset{};          ///< from there, turned like the placement (-Z = its front)
    fuhgl::math::Vec3 velocity{};        ///< first velocity, turned the same way
    physics::BodySettings settings;
    float damage = 0.f;                  ///< to every NPC it runs over, once each
    float seconds = 15.f;                ///< longest life
    std::string model;                   ///< `Model` around its centre; a ball rolls along -Z
    std::string impact;                  ///< `Model` played once where it ends
    // Written by the host:
    fuhgl::math::Vec3 position{};
    float yaw = 0.f, roll = 0.f;         ///< radians: direction of travel, angle rolled
    float age = 0.f;
    bool started = false, done = false;  ///< done: came to rest, ran into an `Obstacle` or water, or too old
};

/// `hit` is set once a `Body` or a `Blast` reaches the placement within `radius` metres.
struct Sensor {
    std::string at;
    float radius = 1.f;
    bool hit = false;
};

class ModuleBodies {
public:
    /// Position and turn (radians) of a placement.
    using Locate = std::function<bool(const std::string&, fuhgl::math::Vec3& position, float& yaw)>;
    /// One fixed tick, before runAttacks(), which reports who was hit or defeated. Adds to `impacts`
    /// only what ends here; blasts come from runAttacks().
    void update(entity::Registry& registry, NpcAgents& npcs, physics::CollisionWorld& world, const Locate& locate,
                float seconds, std::vector<Impact>& impacts);

private:
    struct Live { entity::Entity entity; std::size_t index; std::set<std::string> struck; float still = 0.f; };
    physics::DynamicBodies bodies_;
    std::map<std::uint64_t, Live> live_; ///< by entity
};

} // namespace fuhgame::runtime

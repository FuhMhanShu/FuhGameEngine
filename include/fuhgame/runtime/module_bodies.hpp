#pragma once

/// @file module_bodies.hpp
/// @brief Moving bodies, swinging beams, blasts and sensors a native module creates while the game
/// runs: a boulder that rolls through the streets, a powder barrel it sets off. GL-free, shared by all hosts.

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
    float push = 0.f;                    ///< metres it throws them forwards and aside
    float seconds = 15.f;                ///< longest life
    std::string model;                   ///< `Model` around its centre; a ball rolls along -Z
    std::string impact;                  ///< `Model` played once where it ends
    // Written by the host:
    fuhgl::math::Vec3 position{};
    float yaw = 0.f, roll = 0.f;         ///< radians: direction of travel, angle rolled
    float age = 0.f;
    bool started = false, done = false;  ///< done: came to rest, ran into an `Obstacle` or water, or too old
};

/// A module's own entity: a beam that turns on an upright post like a hinge with a motor and strikes
/// every NPC it sweeps over, once per turn. Computed, not simulated: it needs no Bullet and is always
/// the same, passes through walls and hurts only NPCs. The module destroys it once `done` is set.
struct Swing {
    std::string at;                      ///< placement of the post
    fuhgl::math::Vec3 offset{};          ///< hub from there, turned like the placement
    float length = 3.f, radius = 0.25f;  ///< of the beam, metres; at rest it points to the front (-Z)
    float speed = 6.f;                   ///< of the motor in radians per second, negative turns the other way
    float spinUp = 0.5f;                 ///< seconds the motor needs from rest to `speed`
    float turns = 2.f;                   ///< full turns until it is `done`
    float brake = 0.f;                   ///< share of its pace lost with every NPC struck; the motor speeds up again
    float damage = 1.f;
    float push = 0.f;                    ///< metres it throws everyone it strikes, along its turn and outwards
    std::string model;                   ///< `Model` around the hub, beam to the front
    std::string impact;                  ///< `Model` played once on everyone it strikes
    // Written by the host:
    fuhgl::math::Vec3 position{};
    float yaw = 0.f, angle = 0.f, pace = 0.f; ///< radians; angle turned so far and pace are never negative
    bool started = false, done = false;
};

/// `hit` is set once a `Body`, a `Swing` or a `Blast` reaches the placement within `radius` metres.
/// With `fire` only what burns counts: a `Fire`, someone burning, a `Blast` with `flames`.
struct Sensor {
    std::string at;
    float radius = 1.f;
    bool hit = false;
    bool fire = false;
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
    std::map<std::uint64_t, std::map<std::string, float>> swung_; ///< angle at which a Swing last struck whom
};

} // namespace fuhgame::runtime

#pragma once

/// @file combat.hpp
/// @brief TD-05 (first slice): fixed attackers that damage NPCs with health.
/// Projectiles with a flight time, area damage and slowing. GL-free; no teams yet.

#include <fuhgame/entity/registry.hpp>
#include <fuhgame/runtime/npc_agents.hpp>

#include <functional>
#include <string>
#include <vector>

namespace fuhgame::runtime {

/// A module's own entity; it stands on a placement and attacks on its own.
struct Attacker {
    std::string at;       ///< placement of the level
    float range = 10.f;   ///< metres on the ground
    float damage = 1.f;
    float interval = 1.f; ///< seconds between two hits
    float cooldown = 0.f; ///< seconds until the next hit
    std::string model;    ///< name of a `Model` (spawn.hpp); empty = a plain tower
    std::string turret;   ///< `Model` on top that turns to its target; its frames play once per hit
    float turretHeight = 0.f; ///< metres above the placement
    float minRange = 0.f; ///< does not aim at anything closer
    float speed = 0.f;    ///< metres per second of its projectile; 0 = hits at once
    float arc = 0.f;      ///< height of the flight as a share of the distance
    float muzzle = 1.2f;  ///< metres above `turretHeight` where projectiles start
    float splash = 0.f;   ///< > 0: hits the ground and everyone within this radius; else follows its target
    float slow = 0.f;     ///< 0..1: share of the walking speed it takes away ...
    float slowSeconds = 0.f; ///< ... for so long; does not add up
    std::string projectile; ///< `Model` in flight, pointing along -Z; its frames loop
    std::string impact;   ///< `Model` played once where it hits
};

/// Created when an NPC lost its last health. The module destroys it.
struct Defeated {
    std::string id;
};

/// A projectile on its way, created and removed by runAttacks(). Hosts draw it.
struct Projectile {
    Attacker by;          ///< values at the time of the shot
    std::string target;   ///< NPC it follows; empty with `splash`
    fuhgl::math::Vec3 from, to;
    float time = 0.f, duration = 1.f;
    fuhgl::math::Vec3 position() const noexcept;
    float yaw() const noexcept, pitch() const noexcept; ///< radians, along the flight
};

struct Impact {
    fuhgl::math::Vec3 at;
    std::string model;    ///< see Attacker::impact
};

struct Shot {
    fuhgl::math::Vec3 from, to;
    std::string at; ///< placement of the attacker
};

using LocatePlacement = std::function<bool(const std::string&, fuhgl::math::Vec3&)>;

/// One fixed tick. Each ready attacker hits the NPC in range that is farthest
/// along its route; one that slows takes those first that are not slowed yet. `shots` is replaced with
/// the shots of this tick, `impacts` with the places where one hit.
void runAttacks(entity::Registry& registry, NpcAgents& npcs, const LocatePlacement& locate, float seconds,
                std::vector<Shot>& shots, std::vector<Impact>* impacts = nullptr);

} // namespace fuhgame::runtime

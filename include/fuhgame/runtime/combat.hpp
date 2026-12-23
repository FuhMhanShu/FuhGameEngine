#pragma once

/// @file combat.hpp
/// @brief TD-05 (first slice): fixed attackers that damage NPCs with health.
/// GL-free; no teams, projectiles or area effects yet.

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
};

/// Created when an NPC lost its last health. The module destroys it.
struct Defeated {
    std::string id;
};

struct Shot {
    fuhgl::math::Vec3 from, to;
    std::string at; ///< placement of the attacker
};

using LocatePlacement = std::function<bool(const std::string&, fuhgl::math::Vec3&)>;

/// One fixed tick. Each ready attacker hits the NPC in range that is farthest
/// along its route. `shots` is replaced with the hits of this tick.
void runAttacks(entity::Registry& registry, NpcAgents& npcs, const LocatePlacement& locate, float seconds,
                std::vector<Shot>& shots);

} // namespace fuhgame::runtime

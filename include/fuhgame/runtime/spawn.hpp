#pragma once

/// @file spawn.hpp
/// @brief TD-02 (first slice): a native module asks for NPCs at run time by
/// creating an own entity with one of these components. The host takes the
/// requests after the tick and destroys their entities. Player only so far.

#include <fuhgame/entity/registry.hpp>

#include <string>
#include <vector>

namespace fuhgame::runtime {

struct SpawnRequest {
    std::string id;    ///< unique among the NPCs that are present
    std::string asset; ///< manifest ID of a prefab with "npc.agent"
    std::string at;    ///< placement of the level whose position is used
    std::vector<std::string> route; ///< placements to walk to in order (TD-04); empty = prefab behaviour
    float health = 0.f; ///< > 0: attackers can defeat it (TD-05)
};

struct DespawnRequest {
    std::string id;
};

/// Created by the host once an NPC reached the end of its route. The module destroys it.
struct Arrived {
    std::string id;
};

/// Change a rule variable ("game.lives"); rules see it in the next tick.
struct VariableRequest {
    std::string variable;
    double add = 0.0;
};

/// Removes all request entities from `registry` and returns their contents.
void takeSpawnRequests(entity::Registry& registry, std::vector<SpawnRequest>& spawns,
                       std::vector<DespawnRequest>& despawns,
                       std::vector<VariableRequest>& variables);

} // namespace fuhgame::runtime

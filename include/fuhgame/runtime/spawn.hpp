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
};

struct DespawnRequest {
    std::string id;
};

/// Removes all request entities from `registry` and returns their contents.
void takeSpawnRequests(entity::Registry& registry, std::vector<SpawnRequest>& spawns,
                       std::vector<DespawnRequest>& despawns);

} // namespace fuhgame::runtime

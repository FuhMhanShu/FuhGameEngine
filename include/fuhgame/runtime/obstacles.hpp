#pragma once

/// @file obstacles.hpp
/// @brief Keeps the navigation grid in step with the `Obstacle` components of the modules.
/// Shared by the Player and the editor's play run.

#include <fuhgame/entity/registry.hpp>
#include <fuhgame/runtime/npc_agents.hpp>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace fuhgame::runtime {

class Obstacles {
public:
    /// Position and turn (radians) of a placement; false when the level has none with this name.
    using Locate = std::function<bool(const std::string&, fuhgl::math::Vec3& position, float& yaw)>;
    /// One tick: striking NPCs lower the health of their obstacle, a fallen one opens the way and
    /// creates `Broken`. Returns the placements that fell now.
    std::vector<std::string> update(entity::Registry& registry, NpcAgents& npcs, const Locate& locate, float seconds);

private:
    struct Barrier { float halfX, halfZ, health, detour, gap, friendGap; bool broken = false; };
    std::map<std::string, Barrier> known_; ///< by placement
};

} // namespace fuhgame::runtime

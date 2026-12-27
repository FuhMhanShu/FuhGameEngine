#pragma once

/// @file scenery_ground.hpp
/// @brief How the scenery of a landscape stands on the ground, and what of it nobody can walk through.
/// The Player and the editor's play test share this. GL-free.

#include <fuhgame/physics/collision_world.hpp>
#include <fuhgame/project/level_landscape.hpp>
#include <fuhgame/project/model_mesh.hpp>
#include <fuhgame/runtime/roaming.hpp>

#include <fuhgl/math/quat.hpp>

#include <fuhgame/entity/registry.hpp>
#include <fuhgame/runtime/npc_agents.hpp>

#include <functional>
#include <map>
#include <memory>
#include <string>

namespace fuhgame::runtime {

/// Lower part of a model: where it touches the ground, half extents around `middle` in metres.
struct Footprint {
    fuhgl::math::Vec2 middle{}, half{}; ///< x and z of the model
    bool tilts = false;
    bool empty() const noexcept { return half.x <= 0.f || half.y <= 0.f; }
};
/// Empty for ModelStand::Upright.
Footprint footprint(const project::ModelMesh& model);

struct SceneryPose {
    fuhgl::math::Vec3 at{};
    fuhgl::math::Quat turn{};
};
/// A model with its origin above (x, z), turned by `yaw` radians: on the ground as its ModelStand says.
SceneryPose standOn(float x, float z, float yaw, float size, const Footprint& foot, const GroundAt& ground);
inline SceneryPose sceneryPose(const project::LevelScenery& item, const Footprint& foot, const GroundAt& ground) {
    return standOn(float(item.x), float(item.z), float(item.turn) * 0.01745329f, float(item.size), foot, ground);
}

/// A model by name; null when there is none.
using FindModel = std::function<std::shared_ptr<const project::ModelMesh>(const std::string& name)>;

/// Makes the scenery solid that has ModelMesh::solid, all of it as one mesh. Call it once, before
/// NpcAgents::build, so figures find ways around it. What strolls stays without collision.
/// `triangles` returns how many were added.
bool addSolidScenery(const project::LevelLandscape& landscape, const GroundAt& ground, const FindModel& find,
                     physics::CollisionWorld& collision, std::size_t& triangles, std::string& error);

/// What of a model with ModelMesh::solid stands in the way of a walker, seen from above in its own X/Z:
/// for Mesh its walls between knee and head, for Box one rectangle. Empty for ModelSolid::No.
std::vector<std::vector<fuhgl::math::Vec2>> solidPlan(const project::ModelMesh& model);

/// Closes the ground below the `Prop`s of a module whose model is solid: towers, castle walls, a camper.
/// They appear and vanish while the game runs, so they are obstacles of the navigation, not part of the collision world.
class SolidProps {
public:
    /// Position and turn (radians) of a placement; false when the level has none with this name.
    using Locate = std::function<bool(const std::string&, fuhgl::math::Vec3& position, float& yaw)>;
    /// Once per tick; only new, changed and gone props cost anything.
    void update(entity::Registry& registry, NpcAgents& npcs, const Locate& locate, const FindModel& find);
    std::size_t count() const noexcept { return closed_; }

private:
    std::map<std::string, std::string> known_; ///< model by `Prop::at`
    std::size_t closed_ = 0;
};

} // namespace fuhgame::runtime

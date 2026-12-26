#pragma once

/// @file scenery_ground.hpp
/// @brief How the scenery of a landscape stands on the ground, and what of it nobody can walk through.
/// The Player and the editor's play test share this. GL-free.

#include <fuhgame/physics/collision_world.hpp>
#include <fuhgame/project/level_landscape.hpp>
#include <fuhgame/project/model_mesh.hpp>
#include <fuhgame/runtime/roaming.hpp>

#include <fuhgl/math/quat.hpp>

#include <functional>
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

} // namespace fuhgame::runtime

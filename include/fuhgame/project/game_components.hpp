#pragma once

/// @file game_components.hpp
/// @brief Runtime building blocks as prefab components: "physics.body" (a
/// primitive that falls, bounces and can be pushed) and "trigger.zone" (an
/// invisible box that reports when the player or a body enters it). The
/// components hold parameters only; the runtime builds the simulation.

#include <fuhgame/project/level_scene.hpp>
#include <fuhgame/project/scene_prefab.hpp>

#include <optional>
#include <string>
#include <vector>

namespace fuhgame::project {

/// ECS value of "physics.body" v1. The entity's node origin is the bottom
/// center of the shape (a body placed at Y = 0 stands on the ground).
struct GameBody {
    std::string shape = "box";              ///< box, ball, capsule, cylinder (stationary: box)
    fuhgl::math::Vec3 size{1.f, 1.f, 1.f};  ///< full extents (ball: diameter=x, round x=z, capsule y=total height)
    double mass = 1.0;                      ///< 0.05 .. 1000 kg
    double bounce = 0.3;                    ///< 0..1
    double friction = 0.5;                  ///< 0..1
    bool continuousCollision = true;       ///< Bullet CCD; optional in existing v1 prefabs
    bool stationary = false;                ///< solid fixed box, not simulated as a dynamic body
    fuhgl::math::Vec3 colliderOffset{};      ///< additive offset from default bottom-centre, unscaled
    std::optional<LevelContactMaterial> materialOverride = std::nullopt; ///< explicit instance contact material
};

/// ECS value of "trigger.zone" v1. The node origin is the bottom center of the zone.
struct GameTrigger {
    fuhgl::math::Vec3 size{2.f, 2.f, 2.f};  ///< full extents
    bool once = true;                       ///< fire only the first time
    std::string message;                    ///< shown when it fires ("" = none)
    std::string who = "player";             ///< "player", "things" or "any"
};

/// Register "physics.body" v1 and "trigger.zone" v1 (no scene adapters: the
/// node keeps its transform; the runtime reads the components).
bool registerGameComponents(ComponentSchemas& schemas, std::string& error);
bool validateGameBody(const GameBody& body, std::string& error);
bool validateGameTrigger(const GameTrigger& trigger, std::string& error);

/// One body or trigger of a materialized level at its rest pose.
struct PlacedGameObject {
    std::string placement;      ///< owning level placement
    std::string entity;         ///< prefab entity ID
    fuhgl::math::Mat4 model{};  ///< node world matrix
    fuhgl::math::Vec3 origin{}; ///< node world position (bottom center)
    fuhgl::math::Vec3 scale{1.f, 1.f, 1.f}; ///< node world scale (column lengths)
    std::optional<GameBody> body;
    std::optional<GameTrigger> trigger;
};

/// Collect every body and trigger component of a materialized level, in
/// placement then entity order.
bool collectGameObjects(const entity::Registry& registry, const LevelInstance& level,
                        std::vector<PlacedGameObject>& output, std::string& error);

} // namespace fuhgame::project

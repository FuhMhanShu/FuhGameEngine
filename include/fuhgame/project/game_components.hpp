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

/// ECS value of "audio.source" v1: a sound that plays from this node's place in
/// the world (AUD-5). `sound` is a project asset ID (.wav, .ogg or a
/// .sound.json generator recipe, AUD-7). A source on a placement with a
/// "physics.body" follows that body.
struct GameAudioSource {
    std::string sound;                      ///< project asset ID (checked against the manifest when playing)
    std::string bus = "effects";            ///< effects, music, voice or ambient
    double gain = 1.0;                      ///< 0 .. 2
    bool loop = true;
    double minDistance = 2.0;               ///< full volume within this distance (m)
    double maxDistance = 30.0;              ///< silent beyond this distance (m)
    bool occlusion = true;                  ///< walls and bodies in between muffle it
};

/// ECS value of "npc.agent" v1 (M6 basis): a walking figure that finds its way
/// over a navigation grid. The node origin is its feet.
///  - "patrol": walks between its place and place + `patrol`, chases the
///    player it sees within `sight` and goes back when it lost them
///  - "chase": waits at its place until it sees the player, then chases
///  - "guard": stays at its place and turns to face the player
/// Touching the player starts rules with the event "npc_touch".
struct GameNpc {
    std::string behavior = "patrol";        ///< patrol, chase or guard
    double speed = 2.0;                     ///< 0.5 .. 8 m/s
    double sight = 8.0;                     ///< 1 .. 60 m, needs a free line of sight
    fuhgl::math::Vec3 patrol{4.f, 0.f, 0.f}; ///< second patrol point in the node frame (turns with it; -100 .. 100 m)
    double radius = 0.4;                    ///< 0.2 .. 2 m
    double height = 1.8;                    ///< 0.5 .. 4 m
};

/// Register "physics.body", "trigger.zone", "audio.source" and "npc.agent" v1 (no scene
/// adapters: the node keeps its transform; the runtime reads the components).
bool registerGameComponents(ComponentSchemas& schemas, std::string& error);
bool validateGameBody(const GameBody& body, std::string& error);
bool validateGameTrigger(const GameTrigger& trigger, std::string& error);
bool validateGameAudioSource(const GameAudioSource& source, std::string& error);
bool validateGameNpc(const GameNpc& npc, std::string& error);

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

/// One "audio.source" of a materialized level at its rest pose.
struct PlacedAudioSource {
    std::string placement;      ///< owning level placement
    std::string entity;         ///< prefab entity ID
    fuhgl::math::Vec3 origin{}; ///< node world position
    GameAudioSource source;
};

/// Collect every audio source of a materialized level, in placement then
/// entity order. Kept apart from collectGameObjects: sources are not physics.
bool collectAudioSources(const entity::Registry& registry, const LevelInstance& level,
                         std::vector<PlacedAudioSource>& output, std::string& error);

/// One "npc.agent" of a materialized level at its rest pose.
struct PlacedNpc {
    std::string placement;      ///< owning level placement
    std::string entity;         ///< prefab entity ID
    fuhgl::math::Vec3 origin{}; ///< node world position (feet)
    float yaw = 0.f;            ///< node heading about +Y (radians, 0 = facing -Z)
    GameNpc npc;                ///< patrol already turned into a world offset
};

/// Collect every NPC of a materialized level, in placement then entity order.
bool collectNpcs(const entity::Registry& registry, const LevelInstance& level,
                 std::vector<PlacedNpc>& output, std::string& error);

} // namespace fuhgame::project

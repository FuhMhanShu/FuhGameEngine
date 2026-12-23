#pragma once

/// @file spawn.hpp
/// @brief TD-02 (first slice): a native module asks for NPCs at run time by
/// creating an own entity with one of these components. The host takes the
/// requests after the tick and destroys their entities: the Player, and the
/// editor's play run with `ModuleScene`.

#include <fuhgame/entity/registry.hpp>
#include <fuhgame/project/model_mesh.hpp>

#include <string>
#include <utility>
#include <vector>

namespace fuhgame::runtime {

struct SpawnRequest {
    std::string id;    ///< unique among the NPCs that are present
    std::string asset; ///< manifest ID of a prefab with "npc.agent"
    std::string at;    ///< placement of the level whose position is used
    std::vector<std::string> route; ///< placements to walk to in order (TD-04); empty = prefab behaviour
    float health = 0.f; ///< > 0: attackers can defeat it (TD-05)
    std::string model;  ///< name of a `Model`; empty = the engine's own figure
    std::string deathModel; ///< `Model` played once where it is removed with no health left
    std::string arriveModel;  ///< `Model` played once where it is removed after reaching its goal
    float arriveDistance = 0.f; ///< metres from the last route point that count as arrived; 0 = default
    float strength = 0.f; ///< damage per second to an `Obstacle` with health; it plays `arriveModel` meanwhile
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

/// A letter key was pressed ("key.n"). Created by the host; the module destroys it.
struct Command {
    std::string name;
};

/// Brightness of the outdoor sky, kept by the module: 1 = day, 0 = night.
struct Daylight {
    float level = 1.f;
    float rain = 0.f; ///< 0 = dry .. 1 = downpour: grey light and falling streaks
    // Sky of the picture "high"; "standard" shows only the brightness of the clouds and flashes.
    float hour = -1.f;   ///< 0..24: place of sun and moon; negative = from `level`
    float clouds = 0.25f;///< 0 = blue sky .. 1 = closed; rain brings its own
    float storm = 0.f;   ///< 0..1: lightning and thunder
};

/// A module's light at a placement: lantern, camp fire, burning gate. The Player shows the ones
/// nearest to the camera, at most about 40 with the torches along the roads.
struct Lamp {
    std::string at;                              ///< placement ID
    float height = 1.8f;                         ///< above the ground
    float color[3] = {1.f, 0.62f, 0.28f};
    float intensity = 9.f, radius = 14.f;
    bool nightOnly = true;                       ///< fades in with the dusk (Daylight)
    bool flicker = true;
};

/// A module's own model, see project::ModelMesh. Better return it from
/// NativeModule::models: then the editor can show and change it too. As a component
/// it is for models that only exist at run time. The Player uploads every frame
/// once with detail levels (LOD).
using Model = project::ModelMesh;

/// A module's own entity: draws a `Model` at a placement, turned like it. The module picks the
/// frame, e.g. to open a chest or to wave a flag, and may change `model`, e.g. to upgrade a wall;
/// an empty name draws nothing.
struct Prop {
    std::string at;    ///< placement of the level
    std::string model; ///< name of a `Model`
    std::size_t frame = 0;
};

/// Closes the way at a placement while the entity exists: NPCs walk around it (box of the given
/// half sizes in metres, turned like the placement). Not solid for the player's figure.
/// With `health` > 0 it can be broken: NPCs do so when the free way is longer by more than about
/// `detour` metres (20 health count as one more), so the weakest goes first. The host lowers `health`; at 0 it creates `Broken` and the way is free.
struct Obstacle {
    std::string at;
    float halfX = 1.f, halfZ = 0.5f;
    float health = 0.f;
    float detour = 10000.f; ///< default: only when no free way is left
    float gap = 0.f;        ///< half width of a free passage in its middle, e.g. an open gate
};

/// Created when an `Obstacle` lost its last health. The module destroys it and its obstacle.
struct Broken {
    std::string at;
};

/// Shows the way NPCs would take as arrows on the ground, also around obstacles.
struct RoutePreview {
    std::string from;               ///< placement
    std::vector<std::string> route; ///< as in SpawnRequest
};

/// Pay from a rule variable, all or nothing. The host answers with `Spent`.
struct SpendRequest {
    std::string id;       ///< returned in the answer
    std::string variable; ///< e.g. "game.gold"
    double cost = 0.0;    ///< >= 0
    std::vector<std::pair<std::string, double>> more; ///< further variables and costs of the same payment
};

struct Spent {
    std::string id;
    bool paid = false; ///< false: not enough or unknown variable, nothing changed
};

class GameLogic;
/// Takes all SpendRequest entities, pays what is covered and creates `Spent`.
void applySpending(entity::Registry& registry, GameLogic& logic);

/// Removes all request entities from `registry` and returns their contents.
void takeSpawnRequests(entity::Registry& registry, std::vector<SpawnRequest>& spawns,
                       std::vector<DespawnRequest>& despawns,
                       std::vector<VariableRequest>& variables);

} // namespace fuhgame::runtime

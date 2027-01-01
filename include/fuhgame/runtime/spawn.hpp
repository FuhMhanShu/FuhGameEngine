#pragma once

/// @file spawn.hpp
/// @brief TD-02 (first slice): a native module asks for NPCs at run time by
/// creating an own entity with one of these components. The host takes the
/// requests after the tick and destroys their entities: the Player, and the
/// editor's play run with `ModuleScene`.

#include <fuhgame/runtime/wear.hpp>
#include <fuhgame/runtime/leaving.hpp>
#include <fuhgame/runtime/npc_motion.hpp>
#include <fuhgame/entity/registry.hpp>
#include <fuhgame/project/model_mesh.hpp>

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace fuhgame::runtime {

/// An NPC that throws at obstacles marked with `Obstacle::target` (e.g. towers). It stands still while
/// one is in range and walks on when it is gone.
struct RangedAttack {
    float range = 0.f;    ///< metres on the ground; 0 = none
    float damage = 1.f, interval = 2.f; ///< health taken per throw, seconds between two
    float speed = 12.f, arc = 0.3f, muzzle = 1.8f; ///< as in `Attacker`; muzzle above its feet
    std::string projectile, impact; ///< `Model` names, as in `Attacker`
    bool walls = false;       ///< also at every other `Obstacle` with health, always the nearest
    int rounds = 0;           ///< throws until it gives up and walks on for good, 0 = no end
    // Siege engines: some throws carry something over the target instead of hitting it.
    int cargoEvery = 0;       ///< every n-th throw is one, 0 = none; needs free ground behind the target
    float cargoPast = 5.f;    ///< metres it flies beyond the middle of the target
    std::string cargo;        ///< `Model` in flight; where it comes down the host creates `Landed`
};

/// Cargo of a `RangedAttack` came down on walkable ground, e.g. to let an NPC appear there with
/// `SpawnRequest::point`. The module destroys it.
struct Landed {
    std::string by; ///< NPC that threw it; may be gone by now
    fuhgl::math::Vec3 at;
};

/// What happens where an NPC loses its last health, e.g. a swollen body.
struct Burst {
    float radius = 0.f;  ///< metres, 0 = none
    float damage = 0.f;  ///< to other NPCs and to each `Obstacle` with health in reach
    std::string impact;  ///< `Model` played once there
};

/// Lifts other NPCs around it while it stands, e.g. a drummer or a priest. Never itself; of several the best
/// value counts, they do not add up. Works from the next tick on and ends as soon as they part.
struct Aura {
    float radius = 0.f;   ///< metres, 0 = none
    float speed = 1.f;    ///< factor on their walking speed, at least 1
    float strength = 1.f; ///< factor on the damage they deal by hand, at least 1
    float armour = 0.f;   ///< 0..0.9: share of the damage they do not take
};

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
    RangedAttack ranged;  ///< plays `arriveModel` too, one round per throw, which starts with the release
    bool reportHurt = false; ///< the host creates `Hurt` whenever it loses health
    std::string near;     ///< name of a present NPC: appears next to it instead of at `at`, with its remaining route
    std::optional<fuhgl::math::Vec3> point; ///< appears there instead of at `at`, e.g. where something `Landed`
    float hunt = 0.f;     ///< metres; without a route: goes for a `Hero` this close, up to twice as far from its place, then returns
    Burst burst;          ///< goes off where it is defeated, and may set off others
    Aura aura;            ///< lifts the others around it
    float space = 0.f;    ///< metres around it that others with `space` keep free: crowds spread out and queue at walls; 0 = walks through others
    Leave leave;          ///< how the body vanishes after `deathModel`
    std::vector<Wear> wears; ///< on `model`, `arriveModel` and `deathModel`; each piece is drawn by itself, so give crowds little
    std::shared_ptr<const NpcMotionProfile> motion; ///< optional shared, pre-baked transition clips; visual only
};

/// Health an NPC with `reportHurt` has left. The module destroys it.
struct Hurt {
    std::string id;
    float health = 0.f;
};

/// Changes a present NPC, e.g. a boss in rage.
struct ChangeRequest {
    std::string id;
    float speed = 1.f;     ///< factor on the speed of its prefab
    float strength = -1.f; ///< new `SpawnRequest::strength`; negative = as before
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

/// Opt in to captured first-person primary-button commands. Module owns the request.
struct PointerCommands { bool enabled = true; };

/// Letter key ("key.n") or opt-in captured primary button ("pointer.primary").
/// Created by the host; the module destroys it.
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
    float fog = 0.f;     ///< 0..1: banks of fog that creep knee-deep over the land ("standard": thick low haze)
    float fogColor[3] = {0.66f, 0.72f, 0.76f}; ///< by day; at night it is as dark as the land around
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
/// an empty name draws nothing, and so does destroying the entity. One prop per `at`; for several models
/// at one placement add a suffix: "gate", "gate#light".
struct Prop {
    std::string at;    ///< placement of the level
    std::string model; ///< name of a `Model`
    std::size_t frame = 0;
};

/// The placement a `Prop::at` stands for, without its suffix.
inline std::string propPlace(const std::string& at) { return at.substr(0, at.find('#')); }

/// Closes the way at a placement while the entity exists: NPCs walk around it (box of the given
/// half sizes in metres, turned like the placement). Not solid for the player's figure.
/// With `health` > 0 it can be broken: NPCs do so when the free way is longer by more than about
/// `detour` metres (20 health count as one more), so the weakest goes first. The host lowers `health`; at 0 it creates `Broken` and the way is free.
struct Obstacle {
    std::string at;
    float halfX = 1.f, halfZ = 0.5f;
    float health = 0.f;
    float detour = 10000.f; ///< default: only when no free way is left
    bool target = false;    ///< NPCs with a `RangedAttack` throw at it while it has health
    bool shielded = false;  ///< projectiles and blasts do nothing to it, only walkers without another way break it, e.g. a ditch they fill up
    float gap = 0.f;        ///< half width of a free passage in its middle, e.g. an open gate
    float friendGap = 0.f;  ///< the same for a `Hero` only: he slips through a closed gate
    float top = 2.5f;       ///< metres above the placement where its damage is shown
};

/// Created by the host before the first tick (and before NativeState::load).
struct CurrentLevel {
    std::string id;
    bool dungeon = false;
    std::string at; ///< placement a level switch leads to; empty at the start of a game or after loading
    std::string mode; ///< of game.json "modes"; empty: the game itself
};

/// A module ends this run: again from the start of the same mode, or back to the start screen.
struct EndRunRequest {
    bool toTitle = false;
};

/// A module switches levels, like the rule action level_load: `level` is a level ID of the game,
/// `at` a placement there. Carried out on the next tick; the modules' NativeState goes along.
struct TravelRequest {
    std::string level, at;
    bool fresh = false; ///< game variables, timers and items start again, e.g. after a tutorial; NativeState still goes along
    /// Where the hero will stand, if the module puts him there itself: this part of the level is ready
    /// first, and the camera looks at him just as before. `at` stays empty then.
    std::optional<fuhgl::math::Vec3> near;
};

/// Created when an `Obstacle` lost its last health. The module destroys it and its obstacle.
struct Broken {
    std::string at;
};

/// The hero will soon go to `level`: the Player builds its world in the background, while the game goes on.
/// Ask again as often as you like; the last wish counts. Never needed, only faster.
struct PrepareLevel {
    std::string level;
    std::optional<fuhgl::math::Vec3> near; ///< where the hero will probably arrive: what stands there is made as well, not only the world
};

/// Shows the way NPCs would take as arrows on the ground, also around obstacles.
/// One entity per way: where they come from several sides, all of them show.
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

/// The first travel request; removes all.
std::optional<TravelRequest> takeTravel(entity::Registry& registry);
/// The last PrepareLevel; removes all.
std::optional<PrepareLevel> takePrepare(entity::Registry& registry);

} // namespace fuhgame::runtime

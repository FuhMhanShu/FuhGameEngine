#pragma once

/// @file combat.hpp
/// @brief TD-05 (first slice): fixed attackers that damage NPCs with health.
/// Projectiles with a flight time, area damage and slowing. GL-free; no teams yet.

#include <fuhgame/entity/registry.hpp>
#include <fuhgame/runtime/npc_agents.hpp>
#include <fuhgame/runtime/spawn.hpp>

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace fuhgame::runtime {

/// What fire does to an NPC that catches it. `seconds` 0 = no fire.
struct Flames {
    float seconds = 0.f; ///< how long it burns on after the last touch
    float damage = 2.f;  ///< health per second
    float spread = 0.f;  ///< metres at which a burning one sets another on fire, 0 = never
    int chain = 2;       ///< so many times in a row the flames pass on
    std::string model;   ///< `Model` or effect played again and again on everyone who burns
};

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
    float minRange = 0.f; ///< does not aim at anything closer
    float speed = 0.f;    ///< metres per second of its projectile; 0 = hits at once
    float arc = 0.f;      ///< height of the flight as a share of the distance
    float muzzle = 1.2f;  ///< metres above `turretHeight` where projectiles start
    float splash = 0.f;   ///< > 0: hits the ground and everyone within this radius; else follows its target
    float slow = 0.f;     ///< 0..1: share of the walking speed it takes away ...
    float slowSeconds = 0.f; ///< ... for so long; does not add up
    float push = 0.f;     ///< with `splash`: metres everyone hit is thrown away from the middle, less towards the rim
    bool strongest = false; ///< takes the one with the most health left, not the one furthest along
    std::string projectile; ///< `Model` in flight, pointing along -Z; its frames loop
    std::string impact;   ///< `Model` played once where it hits
    Flames flames;        ///< everyone hit burns on
    /// Several shooters on one tower: where each `turret` stands, relative to the middle of the platform. Everyone turns, aims
    /// and reloads alone, and they pick different targets as long as there are enough. Empty = one in the middle.
    std::vector<fuhgl::math::Vec3> crew;
    std::vector<float> crewWait; ///< their cooldowns, kept by the host
    int pierce = 0;       ///< without `splash`: flies on through so many more ...
    float pierceReach = 7.f; ///< ... within so many metres behind the target
    int pieces = 0;       ///< with `splash`: bursts into so many smaller ones around the middle
    float pieceReach = 3.f, pieceSplash = 1.2f, pieceShare = 0.4f; ///< metres they fly, their radius, share of the damage
    std::string piece, pieceImpact; ///< `Model` of one in flight and where it hits
    float fireSeconds = 0.f; ///< with `splash`: the ground burns on for so long and sets fire to everyone (`flames`)
    std::string fireModel;   ///< see Fire::model
};

/// Created when an NPC lost its last health. The module destroys it.
struct Defeated {
    std::string id;
    fuhgl::math::Vec3 at{}; ///< where it stood
};

/// A module's own entity: the host keeps the list of NPCs that can be fought, e.g. to aim something at a crowd.
struct Lookout {
    std::optional<fuhgl::math::Vec3> point; ///< with `radius`: only around it
    float radius = 0.f;                  ///< metres, 0 = everywhere
    std::string at;                      ///< placement: the host writes its position to `point`
    struct Seen { std::string id; fuhgl::math::Vec3 feet{}; float health = 0.f; };
    std::vector<Seen> seen;              ///< written by the host in every tick
};

/// A projectile on its way, created and removed by runAttacks(). Hosts draw it.
struct Projectile {
    Attacker by;          ///< values at the time of the shot
    std::string target;   ///< NPC it follows; empty with `splash`
    std::string obstacle; ///< placement of the `Obstacle` it hits instead of NPCs
    std::string carrier;  ///< carries cargo thrown by this NPC: hits nobody, becomes `Landed`
    fuhgl::math::Vec3 from, to;
    float time = 0.f, duration = 1.f;
    bool through = false; ///< it has hit its target and flies on, see Attacker::pierce
    std::vector<std::string> struck; ///< whom it has already hit then
    fuhgl::math::Vec3 position() const noexcept;
    float yaw() const noexcept, pitch() const noexcept; ///< radians, along the flight
};

/// One-off damage around a placement or a point. The host takes it and destroys the entity.
struct Blast {
    std::string at;
    float radius = 3.f, damage = 1.f;
    std::string impact;                  ///< `Model` played once there
    std::optional<fuhgl::math::Vec3> point; ///< used instead of `at`, e.g. where a figure stands
    float push = 0.f;                    ///< see Attacker
    Flames flames;                       ///< everyone hit burns on
    float slow = 0.f, slowSeconds = 0.f; ///< see Attacker, e.g. a cold snap without damage
    float cameraKick = 0.f;              ///< optional presentation request, 0..1, only on landed damage
    float hitstopSeconds = 0.f;          ///< optional pose hold on landed damage
};

/// Damage to one NPC by name, e.g. from a falling body. Taken like a `Blast`.
struct Strike {
    std::string id;
    float damage = 1.f;
    fuhgl::math::Vec3 push{};            ///< metres it is thrown
    bool critical = false;              ///< damage already includes the bonus; identifies the hit for feedback
    float cameraKick = 0.f;             ///< optional presentation request, 0..1, only on landed damage
    float hitstopSeconds = 0.f;          ///< optional pose hold on landed damage
    std::optional<entity::Entity> heroSource = {}; ///< also hold this hero’s attack pose, if alive
};

/// A burning place, e.g. spilt oil. Everyone it touches catches fire.
/// The host counts `seconds` down and destroys the entity at 0; the module may do so earlier, e.g. in the rain.
struct Fire {
    std::string at;
    std::optional<fuhgl::math::Vec3> point; ///< used instead of `at`
    float radius = 2.f;                  ///< metres
    float halfX = 0.f, halfZ = 0.f;      ///< instead of `radius`: a box turned like the placement, e.g. a gutter
    float seconds = 8.f;                 ///< how long the place burns
    Flames flames;
    std::string model;                   ///< an effect asset burns there all the time (make it last at least 20 s), a `Model` is played again and again
    float age = 0.f;                     ///< set by the host
    bool shown = false;                  ///< set by a host that keeps an effect burning there: no `Model` then
};
/// Where the flames of a place stand, about every three metres along a box.
std::vector<fuhgl::math::Vec3> fireSpots(const Fire& fire, fuhgl::math::Vec3 at, float turn);

struct Impact {
    fuhgl::math::Vec3 at;
    std::string model;    ///< see Attacker::impact
};

struct Shot {
    fuhgl::math::Vec3 from, to;
    std::string at; ///< placement of the attacker
    std::size_t who = 0; ///< which one of Attacker::crew
};

using LocatePlacement = std::function<bool(const std::string&, fuhgl::math::Vec3&)>;
/// Turn of a placement in radians around the up axis.
using TurnOfPlacement = std::function<float(const std::string&)>;
/// Optional host callback on actual damage. Hosts decide whether a hit is visible and how to present it.
using CameraKick = std::function<void(fuhgl::math::Vec3, float)>;

/// One fixed tick. Each ready attacker hits the NPC in range that is farthest
/// along its route; one that slows takes those first that are not slowed yet. `shots` is replaced with
/// the shots of this tick, `impacts` gets the places where one hit added.
void runAttacks(entity::Registry& registry, NpcAgents& npcs, const LocatePlacement& locate, float seconds,
                std::vector<Shot>& shots, std::vector<Impact>* impacts = nullptr, const TurnOfPlacement& turn = {},
                const CameraKick& cameraKick = {});

/// NPCs that burn at the moment.
std::size_t burningCount(const NpcAgents& npcs);

/// The NPCs with a `RangedAttack`, by name. Kept by the host next to the NpcAgents.
struct Thrower { RangedAttack attack; float cooldown = 0.f; bool throwing = false; int throws = 0; };
using Throwers = std::map<std::string, Thrower>;

/// The values of a spawn request that the NPC in `slot` needs for fighting, for every host the same.
void applyFightValues(const SpawnRequest& request, NpcAgents& npcs, std::size_t slot, Throwers& throwers);
/// `SpawnRequest::near`: a free place next to that NPC and the rest of its route. False when it is gone.
bool placeNear(const NpcAgents& npcs, const std::string& name, fuhgl::math::Vec3& position, std::vector<fuhgl::math::Vec3>& route);
/// Takes all ChangeRequest entities.
void applyChanges(entity::Registry& registry, NpcAgents& npcs);

/// One fixed tick of the throwers, before runAttacks(), which moves what they throw. Each stops at the
/// nearest target in range; see RangedAttack for what it aims at and carries. Forgets NPCs that are gone. `thrown` counts the throws of this tick.
void runThrowers(entity::Registry& registry, NpcAgents& npcs, Throwers& throwers, const LocatePlacement& locate,
                 float seconds, std::size_t* thrown = nullptr);

} // namespace fuhgame::runtime

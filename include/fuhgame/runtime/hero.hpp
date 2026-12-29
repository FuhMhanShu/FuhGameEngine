#pragma once

/// @file hero.hpp
/// @brief A figure the player commands from the strategy camera: it walks where it is sent, fights
/// and gets hurt. The module owns it and gives orders, the host moves and draws it. GL-free.

#include <fuhgame/runtime/wear.hpp>
#include <fuhgame/runtime/critical_hit.hpp>
#include <fuhgame/entity/registry.hpp>
#include <fuhgame/physics/collision_world.hpp>
#include <fuhgame/runtime/npc_agents.hpp>

#include <functional>
#include <string>
#include <vector>

namespace fuhgame::runtime {

#define FUHGAME_HERO_LOCOMOTION 1 // authored locomotion bridge support

/// Optional authored bridge clips for locomotion. Each clip starts in the idle
/// pose and ends at an evenly spaced phase of one walk cycle (0, 1/N, ...).
/// The same clip is played backwards when stopping. No mesh generation, extra
/// draw calls or change to the actual movement/combat of the figure.
struct HeroLocomotion {
    std::vector<std::string> bridges;
    float stride = 0.f; ///< must match the walk model's stride, in metres
    float seconds = 0.f; ///< playback duration of a complete bridge
    bool enabled() const noexcept;
};

/// Presentation state, owned by the host. A module only configures HeroLocomotion.
struct HeroLocomotionState {
    enum class Mode { Uninitialized, Idle, Walk, Bridge };
    Mode mode = Mode::Uninitialized;
    std::size_t anchor = 0;
    float progress = 0.f; ///< idle = 0, walk anchor = 1
    float walkOffset = 0.f; ///< distance origin for the displayed walk phase
    float idleOrigin = 0.f; ///< time origin for the displayed idle phase
};

/// A module's own entity. One per level.
struct Hero {
    std::string at;       ///< placement where he appears
    std::string model;    ///< `Model` while walking; its first frame stands when there is no `idleModel`
    std::string idleModel, attackModel; ///< one round of `attackModel` per blow
    std::string deathModel; ///< stays at its last frame while he lies on the ground
    float speed = 5.f;    ///< metres per second
    float health = 10.f;  ///< the host lowers it; at 0 he lies down until the module sets `placed` to false
    float damage = 1.f, interval = 1.f; ///< of one blow, seconds between two
    float reach = 1.6f;   ///< metres to an NPC he can hit
    float touch = 1.2f;   ///< NPCs this close strike at him: a blow that lands takes as much as their `strength` per second would, see NpcAgents::attack()
    float dodge = 0.7f;   ///< metres beyond `touch` a blow still reaches; who is farther away when it lands was missed
    std::string hurtImpact; ///< effect or `Model` on him when a blow lands, like Attacker::impact; at most four a second
    float armour = 0.f;   ///< share of that damage he does not feel, 0..1

    float guard = 0.f;    ///< without an order he goes for NPCs this close to where he was left, then returns

    float lantern = 0.f;  ///< strength of the light he carries, 0 = none; shown where there is no daylight
    float lanternReach = 12.f; ///< metres

    float notice = 0.f;   ///< metres for `nearby`
    float sight = 0.f;    ///< metres for `seen`, e.g. for abilities that choose their targets

    std::vector<Wear> wears; ///< what he wears and holds; change it at any time

    /// The order. Set `kind` together with its value and `done` to false.
    enum class Order { Stay, Ground, Place, Fight };
    Order order = Order::Stay;
    fuhgl::math::Vec3 point{}; ///< Ground
    std::string target;        ///< Place: placement; Fight: NPC
    float stop = 2.f;          ///< Place: metres from it that count as there
    bool done = true;          ///< set by the host: arrived, or nobody left to fight
    bool failed = false;       ///< with `done`: there is no way

    // Written by the host.
    std::vector<std::string> nearby; ///< PickTargets within `notice`; empty while he lies
    struct Seen { std::string id; fuhgl::math::Vec3 feet{}; float distance = 0.f, health = 0.f; };
    std::vector<Seen> seen;    ///< NPCs he can fight within `sight`, nearest first, at most 64; empty while he lies
    bool placed = false;       ///< false: appears at `at` in the next tick, with no order
    fuhgl::math::Vec3 feet{};
    float yaw = 0.f;
    fuhgl::math::Vec3 post{};  ///< where his last order ended
    bool walking = false;
    std::string striking;      ///< NPC he fights right now
    float cooldown = 0.f;      ///< seconds until the next blow
    float flinch = 0.f;        ///< 1 when a blow has just hit him, down to 0 within a quarter of a second
    int blows = 0;             ///< how many have hit him so far
    float walked = 0.f;        ///< metres, for the walk cycle
    float time = 0.f;          ///< seconds since he appeared or, lying, since he fell
    std::vector<fuhgl::math::Vec3> path;
    std::size_t next = 0;
    std::size_t revision = 0;  ///< of the grid, when the path was planned
    int replan = 0;

    HeroLocomotion locomotion; ///< optional; empty keeps the original playback
    HeroLocomotionState locomotionState; ///< reset automatically on placement or combat
    CriticalHits criticalHits; ///< optional; only ordinary melee strikes roll this chance
    float criticalCameraKick = 0.f, hurtCameraKick = 0.f; ///< opt-in visual feedback strength, 0..1
    float criticalHitstopSeconds = 0.f; ///< opt-in hold on actual critical melee damage
    Hitstop hitstop; ///< visual attack pose only
};

/// Advance the visual-only bridge state after the movement/combat tick.
/// Exposed separately for deterministic, graphics-free tests.
void advanceHeroLocomotion(Hero& hero, float seconds);

/// Sends him; the earlier order is dropped.
void sendTo(Hero& hero, fuhgl::math::Vec3 ground);
void sendTo(Hero& hero, const std::string& placement, float stop = 2.f);
void sendAgainst(Hero& hero, const std::string& npc);

/// One fixed tick for every Hero: walk, strike, get hurt. Call before runAttacks(), which carries out
/// his blows (`Strike`). When not walking on an order he strikes whoever comes within reach (see `guard`).
/// He uses the NPCs' grid but passes closed gates (`Obstacle::friendGap`).
using LocateHero = std::function<bool(const std::string&, fuhgl::math::Vec3& position, float& yaw)>;
void runHeroes(entity::Registry& registry, NpcAgents& npcs, const physics::CollisionWorld& collision,
               const LocateHero& locate, float seconds);

/// The present NPC whose body the ray passes closest; empty when none. For clicks.
std::string pickNpc(const NpcAgents& npcs, fuhgl::math::Vec3 origin, fuhgl::math::Vec3 direction);

} // namespace fuhgame::runtime

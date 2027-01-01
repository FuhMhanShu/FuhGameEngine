#pragma once

/// @file npc_agents.hpp
/// @brief M6 basis: a walkable navigation grid over the collision world and
/// the NPCs ("npc.agent") that walk on it. GL-free and deterministic: the
/// same level, input and tick length give the same paths.

#include <fuhgame/physics/collision_world.hpp>
#include <fuhgame/project/game_components.hpp>
#include <fuhgame/runtime/game_logic.hpp>
#include <fuhgame/runtime/hitstop.hpp>
#include <fuhgame/runtime/npc_spawn_identity.hpp>
#include <fuhgl/render/mesh.hpp>

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace fuhgame::runtime {

/// Square cells of `cell` metres on the ground, found by a flood fill from
/// seed points. A cell is walkable when a downward ray finds flat enough
/// ground (normal.y >= 0.7) with free head room; neighbours are linked when
/// the height step is at most `maxStep` and no wall (terrain or static layer)
/// stands between them. Ground under a river or lake is no way, a bridge over it is. Diagonals need both straight neighbours.
class NavGrid {
public:
    static constexpr float cell = 0.5f;
    static constexpr int maxSide = 384;     ///< at most 192 x 192 m for build()
    static constexpr int maxLandSide = 2048; ///< at most 1024 x 1024 m for buildLand()
    static constexpr float maxStep = 0.45f;
    static constexpr float wade = 0.1f;     ///< deeper water of rivers and lakes is not walkable

    /// Flood fill inside [minimum, maximum] (X/Z, metres) from `seeds` (feet
    /// positions) for a body of `radius` and `height`. Replaces the grid.
    bool build(const physics::CollisionWorld& collision, fuhgl::math::Vec2 minimum, fuhgl::math::Vec2 maximum,
               const std::vector<fuhgl::math::Vec3>& seeds, float radius, float height, std::string& error);
    /// The whole landscape in one go: ground, slopes, water, bridges, houses and rocks come from the
    /// generated world itself, only boxes and scenery from `collision`. No chunk has to be loaded, and
    /// 800 x 800 m take about as long as 100 x 100 m with build(). Nobody can walk through a building.
    bool buildLand(const physics::CollisionWorld& collision, float radius, float height, std::string& error);
    void clear();

    /// Body the grid was built for.
    float radius() const noexcept { return radius_; }
    float height() const noexcept { return height_; }
    int width() const noexcept { return width_; }
    int depth() const noexcept { return depth_; }
    std::size_t walkableCount() const noexcept { return walkable_; }
    /// True when build() had to cut the area down to maxSide: places near its edge may be missing.
    bool cut() const noexcept { return cut_; }
    /// With `friendly` the passages that obstacles keep for friends are open too.
    bool walkable(int x, int z, bool friendly = false) const noexcept;
    /// Ground height of a walkable cell.
    float ground(int x, int z) const noexcept;
    /// Cell under a position (false outside the grid).
    bool cellAt(fuhgl::math::Vec3 position, int& x, int& z) const noexcept;
    /// Nearest walkable cell within `rings` cells of a position.
    bool nearestWalkable(fuhgl::math::Vec3 position, int rings, int& x, int& z, bool friendly = false) const noexcept;
    fuhgl::math::Vec3 center(int x, int z) const noexcept;
    /// Linked to neighbour `direction` (0..7: +X, +X+Z, +Z, -X+Z, -X, -X-Z, -Z, +X-Z).
    bool linked(int x, int z, int direction, bool friendly = false) const noexcept;

    /// A* with diagonal steps, then straightened where the grid allows. The
    /// path runs from the cell of `from` to the cell of `to` (both snapped to
    /// the nearest walkable cell within 4 cells); false when there is none or
    /// more than `maxExpanded` cells would be searched. With `closest` it ends at the cell nearest to
    /// `to` that can be reached, e.g. in front of a house somebody clicked on.
    bool findPath(fuhgl::math::Vec3 from, fuhgl::math::Vec3 to, std::vector<fuhgl::math::Vec3>& path,
                  std::size_t maxExpanded = 12000, bool friendly = false, bool closest = false) const;

    /// A turned box on the ground (X/Z half sizes, `turn` in radians around Y as for scene nodes)
    /// that closes its cells, grown by the body radius of build(). Replaces the one with this name.
    /// `toll` > 0: walkers with a field may break through, which counts as that many metres of way.
    /// `gap` > 0 leaves a passage of that half width free in the middle: an open gate.
    /// `friendGap` is the same for friends only: a closed gate lets the hero through.
    void setObstacle(const std::string& name, fuhgl::math::Vec3 center, float halfX, float halfZ, float turn, float toll = 0.f,
                     float gap = 0.f, float friendGap = 0.f);
    /// The same for any outline: convex pieces in world X/Z (a wall seen from above may be a mere line).
    /// Nobody gets through, friend or foe, e.g. the walls of a tower.
    void setShape(const std::string& name, std::vector<std::vector<fuhgl::math::Vec2>> pieces);
    void removeObstacle(const std::string& name);
    /// Changes with every obstacle: earlier paths and fields are out of date.
    std::size_t revision() const noexcept { return revision_; }

    /// Walking distance of every cell to one goal, for any number of walkers (Dijkstra, once per
    /// goal and revision). Unreachable cells hold `unreachable`.
    struct Field {
        std::size_t goal = 0, revision = 0;
        std::vector<float> cost;
        std::vector<std::vector<std::uint32_t>> waiting; ///< cells still to be looked at, by distance
        std::size_t done = 0;                            ///< of these, how many are finished
    };
    static constexpr float unreachable = 1e30f;
    bool buildField(fuhgl::math::Vec3 to, Field& field) const;
    /// The same step by step, for large landscapes: startField() once per goal and revision, then reachField() for
    /// every walker. It only looks as far as it has to and goes on from there the next time. False: no way from there.
    bool startField(fuhgl::math::Vec3 to, Field& field) const;
    bool reachField(fuhgl::math::Vec3 from, Field& field) const;
    /// Path down the field, straightened like findPath(); false when the goal cannot be reached.
    /// With `block` the path ends in front of the first obstacle to break, whose name is returned there.
    bool followField(fuhgl::math::Vec3 from, const Field& field, std::vector<fuhgl::math::Vec3>& path,
                     std::string* block = nullptr) const;
    /// True in the water of a river or lake and inside an obstacle: no walker may ever get there.
    bool forbidden(fuhgl::math::Vec3 position, bool friendly = false) const noexcept;
    /// Height of the ground a walker at `feet` stands on: a short ray first, the grid cell otherwise.
    float follow(const physics::CollisionWorld& collision, fuhgl::math::Vec3 feet) const;
    /// True when a walker gets from one place to the other in a straight line.
    bool clearLine(fuhgl::math::Vec3 from, fuhgl::math::Vec3 to) const noexcept;
    /// Direction from `from` straight onto the long side of an obstacle.
    fuhgl::math::Vec3 facing(const std::string& name, fuhgl::math::Vec3 from) const;
    /// A place to stand at an obstacle, on the side of `from`; `share` 0..1 spreads a crowd over its length.
    fuhgl::math::Vec3 besidePoint(const std::string& name, fuhgl::math::Vec3 from, float share) const;

private:
    void growField(Field& field, std::size_t until) const;
    /// Surface of rivers, lakes and the sea per cell, -1e30 where there is none.
    std::vector<float> waterLevels(const physics::CollisionWorld& collision) const;
    void linkDiagonals();
    void straighten(const std::vector<std::uint32_t>& cells, std::vector<fuhgl::math::Vec3>& path, bool friendly = false) const;
    bool straight(int ax, int az, int bx, int bz, bool friendly = false) const noexcept;
    std::size_t index(int x, int z) const noexcept { return std::size_t(z) * std::size_t(width_) + std::size_t(x); }
    fuhgl::math::Vec2 origin_{};
    int width_ = 0, depth_ = 0;
    std::size_t walkable_ = 0;
    bool cut_ = false;
    std::vector<float> ground_;
    std::vector<std::uint8_t> links_; ///< bit d = linked to neighbour d; 0 = not walkable or isolated
    std::vector<std::uint8_t> open_;  ///< 1 = walkable
    struct Obstacle {
        fuhgl::math::Vec3 center{};
        float halfX = 0.f, halfZ = 0.f, turn = 0.f, toll = 0.f, gap = 0.f, friendGap = 0.f;
        std::vector<std::uint32_t> cells; ///< closed by it
        std::vector<std::uint32_t> passage; ///< of these, open for friends
        std::vector<std::vector<fuhgl::math::Vec2>> pieces; ///< of setShape(), else empty
    };
    void updateOwners();
    /// Like linked(), but through obstacles that can be broken; adds their toll when entering one.
    bool passable(int x, int z, int direction, float& toll) const noexcept;
    std::map<std::string, Obstacle> obstacles_;
    std::vector<const Obstacle*> owner_; ///< the toughest breakable obstacle of a cell; empty without any
    std::vector<std::uint8_t> solid_;    ///< 1 = an obstacle without toll
    std::vector<std::uint8_t> wet_;    ///< 1 = ground below the water of a river or lake
    std::vector<std::uint8_t> closed_; ///< number of obstacles on a cell
    std::vector<std::uint8_t> friends_; ///< of these, how many let friends through
    bool shut(std::size_t at, bool friendly) const noexcept { return closed_[at] > (friendly ? friends_[at] : 0); }
    float radius_ = 0.f, height_ = 0.f;
    std::size_t revision_ = 0;
};

/// What an NPC is doing.
enum class NpcMode : std::uint8_t { Idle, Patrol, Chase, Search, Return };
const char* npcModeName(NpcMode mode) noexcept;

/// Save games: the part of an NPC that is not rebuilt from the level.
struct NpcState {
    std::string placement;
    fuhgl::math::Vec3 feet{};
    float yaw = 0.f;
    NpcMode mode = NpcMode::Idle;
    int leg = 1;                        ///< patrol: 0 = walking home, 1 = to the patrol point
    fuhgl::math::Vec3 lastSeen{};
    bool touching = false;
};

/// The NPCs of a play run.
class NpcAgents {
public:
    struct Agent {
        std::string placement;
        project::GameNpc npc;
        fuhgl::math::Vec3 home{}, patrolPoint{}, feet{};
        float yaw = 0.f;
        NpcMode mode = NpcMode::Idle;
        int leg = 1;
        fuhgl::math::Vec3 lastSeen{};
        bool sees = false, touching = false;
        bool removed = false;               ///< free slot, neither moves nor touches
        std::vector<fuhgl::math::Vec3> route; ///< goals in order; ignores the player while set
        std::size_t routeLeg = 0;           ///< next goal; route.size() = arrived
        float arrive = 0.75f;               ///< distance to the last goal that counts as arrived
        float health = 0.f;                 ///< 0 or less: cannot be attacked
        bool defeated = false;              ///< lies still until removed
        float slowed = 0.f, slowLeft = 0.f; ///< share of the speed taken away, for so many seconds
        float pace = 1.f;                   ///< factor on the prefab's speed
        bool halted = false;                ///< stands still, e.g. to throw
        float strength = 0.f;               ///< damage per second to obstacles
        bool reportHurt = false;            ///< see SpawnRequest
        float burstRadius = 0.f, burstDamage = 0.f; ///< see Burst
        std::string burstImpact;
        float auraRadius = 0.f, auraSpeed = 1.f, auraStrength = 1.f, auraArmour = 0.f; ///< see Aura: what it gives
        float hurried = 1.f, spurred = 1.f, guarded = 0.f; ///< what it gets from others in this tick
        float burnLeft = 0.f, burnDamage = 0.f, burnSpread = 0.f, burnAge = 0.f; ///< see Fire: seconds left, damage per second, reach, seconds so far
        int burnFuel = 0;                   ///< to how many more in a row the flames pass on
        std::string burnModel;
        float hunt = 0.f;                   ///< see SpawnRequest
        float space = 0.f;                  ///< see SpawnRequest
        fuhgl::math::Vec3 fling{};          ///< still to be thrown, metres; a defeated one keeps it for its host
        fuhgl::math::Vec3 push{};           ///< crowd: metres to give way this tick
        float crowded = 0.f;                ///< crowd: 0 = alone, 1 = in the thick of it; changes slowly
        int queued = 0;                     ///< crowd: waits this many rows behind one that strikes the same obstacle
        std::string block;                  ///< obstacle in the way that has to be broken
        bool striking = false;              ///< stands at `block` and hits it, or strikes at a figure (`blow`)
        float blow = -1.f;                  ///< seconds into a blow at a figure such as the hero, negative = none
        float blowRest = 0.f;               ///< seconds until it may start the next one
        fuhgl::math::Vec3 blowAt{};         ///< where that figure stands
        bool attended = false;              ///< somebody called attack() in this tick
        std::vector<fuhgl::math::Vec3> path;
        std::size_t next = 0;               ///< next path point
        int replan = 0;                     ///< ticks until the path is planned again
        fuhgl::math::Vec3 plannedGoal{};
        std::size_t plannedRevision = 0;    ///< of the grid, for the path
        bool stepped = false;               ///< moved in this tick: its height follows once, at the end
        std::uint32_t criticalHits = 0; ///< landed critical blows; watched by the damage-number HUD
        Hitstop hitstop; ///< presentation only; never stops navigation or attacks
        std::uint64_t spawnSerial = 0; ///< nonzero only for a runtime incarnation
    };

    /// One grid around all NPCs (their place, patrol point and sight, plus a
    /// margin), sized for the widest of them. Needs the collision of the area.
    /// `reserved` positions join the grid, so NPCs can be added there later.
    /// `centred`: cells lie on multiples of their size. The doorways of dungeons do as well, and the
    /// narrow ones have room for one cell in the middle only.
    /// `land`: the grid covers the whole landscape (NavGrid::buildLand). `ready`: one built before on a worker
    /// for the same landscape, moved from when it fits the bodies.
    bool build(const std::vector<project::PlacedNpc>& npcs, const physics::CollisionWorld& collision, std::string& error,
               const std::vector<fuhgl::math::Vec3>& reserved = {}, bool centred = false, bool land = false, NavGrid* ready = nullptr, NpcSpawnEpochs* epochs = nullptr);
    void clear();
    /// Epoch source must be shared across level builds of one run. Without it
    /// a standalone NpcAgents owner keeps its own epochs across rebuilds.
    /// Discover a live incarnation by its reusable gameplay name.
    std::string spawnIdentity(const std::string& name) const;
    /// No live pointer for a retired ID; known is true only for an ID issued
    /// in this materialization. Never retain the pointer past a world update.
    const Agent* spawnedAgent(const std::string& identity, bool& known) const noexcept;
    static constexpr std::size_t maxAgents = 4096;
    /// Add an NPC at run time on walkable ground of the grid. A removed slot
    /// with the same settings is reused; `index` is the slot taken.
    bool add(const project::PlacedNpc& placed, std::size_t& index, std::string& error,
             std::vector<fuhgl::math::Vec3> route = {});
    void setHealth(std::size_t index, float health) { agents_.at(index).health = health; }
    void setStrength(std::size_t index, float perSecond) { agents_.at(index).strength = perSecond; }
    void setReportHurt(std::size_t index, bool report) { agents_.at(index).reportHurt = report; }
    void setBurst(std::size_t index, float radius, float damage, std::string impact) {
        auto& agent = agents_.at(index);
        agent.burstRadius = radius; agent.burstDamage = damage; agent.burstImpact = std::move(impact);
    }
    void setAura(std::size_t index, float radius, float speed, float strength, float armour);
    /// Hands out what the auras give, once per tick. Without any aura it costs nothing.
    void spreadAuras();
    /// Sets it on fire, or keeps it burning. False if it is gone or cannot be hurt.
    bool ignite(std::size_t index, float seconds, float damage, float spread, int fuel, const std::string& model);
    /// The flames of one tick go out by `seconds`; damage is up to the caller.
    void cool(std::size_t index, float seconds);
    void setHunt(std::size_t index, float metres) { agents_.at(index).hunt = metres; }
    /// Keeps others with a space at a distance. A new one starts beside its place if somebody stands there.
    void setSpace(std::size_t index, float metres);
    /// Where the hero is, or that there is none to hunt. Kept until the next call.
    void setPrey(bool present, fuhgl::math::Vec3 feet = {}) { hasPrey_ = present; prey_ = feet; }
    /// One tick of its blows against a figure at `at`. In a blow it stands still and looks there; the player shows its attack
    /// clip once. `close`: near enough to begin. True in the one tick in which the blow lands; whoever has stepped back by then
    /// is missed. `damage` is what it does then: `strength` stays the mean damage per second of one that keeps striking.
    static constexpr float blowSeconds = 0.95f, blowLands = 0.68f, blowPause = 0.8f, blowBreath = 0.45f;
    bool attack(std::size_t index, fuhgl::math::Vec3 at, bool close, float reach, float seconds, float& damage);
    /// Ends the blows of all for whom nobody called attack() since the last call.
    void endBlows();
    void setPace(std::size_t index, float factor) { agents_.at(index).pace = factor; }
    /// Stops a walker where it is, looking at `towards`, or lets it go on.
    void halt(std::size_t index, fuhgl::math::Vec3 towards);
    void resume(std::size_t index) { agents_.at(index).halted = false; }
    void setArriveDistance(std::size_t index, float metres) { agents_.at(index).arrive = metres; }
    /// Takes away `share` (0..1) of the walking speed for some seconds. The stronger one counts, they do not add up.
    void slow(const std::string& placement, float share, float seconds);
    /// Throws it that far, e.g. by an explosion. Big ones (`space` above 1) fly less. It slides until it stops at the first wall and walks on.
    void shove(const std::string& placement, fuhgl::math::Vec3 way);
    /// Where a thrown one comes down: `way` cut short before walls, water and the edge of the grid.
    fuhgl::math::Vec3 landing(fuhgl::math::Vec3 from, fuhgl::math::Vec3 way, const physics::CollisionWorld& collision) const;
    /// Where a walker will be in some seconds if it keeps to its path.
    fuhgl::math::Vec3 ahead(std::size_t index, float seconds) const;
    /// True only for the hit that defeats it.
    bool damage(const std::string& placement, float amount, bool critical = false, float hitstopSeconds = 0.f);
    /// Names of NPCs that reached the end of their route since the last call.
    std::vector<std::string> takeArrivals();
    /// Free the slot of a present NPC; false when there is none with this name.
    bool remove(const std::string& placement);
    std::size_t present() const noexcept;
    /// Move every visible NPC one tick and report "npc_touch" (npc = true) the
    /// tick an NPC starts touching the player. `hidden` placements stand still.
    void tick(const physics::CollisionWorld& collision, fuhgl::math::Vec3 playerFeet, float playerRadius,
              float playerHeight, float seconds, const std::function<bool(const std::string&)>& hidden,
              std::vector<LogicZoneEvent>& touches);

    /// How often a walker stepped into water or an obstacle (NavGrid::forbidden); stays 0 unless something is wrong.
    std::size_t trespasses() const noexcept { return trespasses_; }
    /// How many shared fields are kept at once on a grid of `cells`: 64, fewer on large landscapes (about 64 MB of
    /// costs), never below 16. With more goals in use at a time the fields push each other out and are calculated anew.
    static constexpr std::size_t fieldLimit(std::size_t cells) noexcept {
        constexpr std::size_t least = 16, most = 64, budget = std::size_t(64) << 20;
        const std::size_t fit = cells ? budget / (cells * sizeof(float)) : most;
        return fit < least ? least : fit > most ? most : fit;
    }
    /// How often a field was started for a goal that had none; keeps climbing when the fields push each other out.
    std::size_t fieldsStarted() const noexcept { return fieldsStarted_; }
    std::size_t count() const noexcept { return agents_.size(); }
    const Agent& agent(std::size_t index) const { return agents_[index]; }
    const NavGrid& grid() const noexcept { return grid_; }
    /// Obstacles that come and go while the game runs, see NavGrid. Walkers plan again at once.
    void setObstacle(const std::string& name, fuhgl::math::Vec3 center, float halfX, float halfZ, float turn, float toll = 0.f,
                     float gap = 0.f, float friendGap = 0.f);
    /// See NavGrid::setShape().
    void setShape(const std::string& name, std::vector<std::vector<fuhgl::math::Vec2>> pieces);
    void removeObstacle(const std::string& name);
    /// The way a walker would take along `route` from `from`; false when a goal cannot be reached.
    bool routePath(fuhgl::math::Vec3 from, const std::vector<fuhgl::math::Vec3>& route, std::vector<fuhgl::math::Vec3>& path);

    /// Look of an NPC for drawing: a capsule with its feet at the origin and a
    /// visor facing -Z; colour by behaviour (patrol blue, chase red, guard violet).
    static fuhgl::render::MeshData mesh(const project::GameNpc& npc);
    /// Colour of a behaviour: patrol blue, chase red, guard violet.
    static fuhgl::math::Vec3 color(const project::GameNpc& npc);
    /// Flat disc under an animated human in the behaviour colour (feet at y = 0).
    static fuhgl::render::MeshData marker(const project::GameNpc& npc);

    std::vector<NpcState> states() const; // of the placed NPCs; spawned ones belong to their module
    /// All or nothing: the placements must match the run's NPCs in order.
    bool canRestore(const std::vector<NpcState>& states, std::string& error) const;
    bool restore(const std::vector<NpcState>& states, std::string& error);

private:
    /// False when the goal cannot be reached (no path); true when walking or there.
    bool walk(Agent& agent, fuhgl::math::Vec3 goal, float stopDistance,
              float seconds);
    const NavGrid::Field* fieldTo(fuhgl::math::Vec3 goal, fuhgl::math::Vec3 from); ///< ready for a walker at `from`
    void crowd();                                                                  ///< who gives way to whom, who waits
    void giveWay(Agent& agent, float seconds);
    std::vector<std::pair<std::uint64_t, std::uint32_t>> cells_; ///< crowd: (square of the ground, agent), sorted
    std::vector<NavGrid::Field> fields_; ///< one per route goal in use, shared by all walkers
    NpcSpawnEpochs localSpawnEpochs_;
    NpcSpawnIdentity spawnIdentity_;
    std::vector<Agent> agents_;
    std::vector<std::string> arrivals_;
    std::size_t trespasses_ = 0;
    std::size_t fieldsStarted_ = 0;
    std::size_t placed_ = 0; ///< the first agents came with the level
    bool hasPrey_ = false;
    fuhgl::math::Vec3 prey_{};
    NavGrid grid_;
};

} // namespace fuhgame::runtime

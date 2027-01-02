#pragma once

#include <fuhgame/entity/scene_binding.hpp>
#include <fuhgame/physics/character_controller.hpp>
#include <fuhgame/project/mesh_library.hpp>
#include <fuhgame/project/level_scene.hpp>
#include <fuhgame/project/native_modules.hpp>
#include <fuhgame/project/level_world.hpp>
#include <fuhgame/project/period_prop.hpp>
#include <fuhgame/runtime/game_logic.hpp>
#include <fuhgame/runtime/quest_action_host.hpp>
#include <fuhgame/runtime/quest_host.hpp>
#include <fuhgame/runtime/effect_pool.hpp>
#include <fuhgame/runtime/effect_sounds.hpp>
#include <fuhgame/runtime/module_scene.hpp>
#include <fuhgame/runtime/npc_agents.hpp>
#include <fuhgame/runtime/play_audio.hpp>
#include <fuhgame/runtime/play_objects.hpp>
#include <fuhgame/runtime/model_marks.hpp>
#include <fuhgame/runtime/save_game.hpp>
#include <fuhgame/runtime/strategy_view.hpp>
#include <fuhglgraphics/procedural/worldgen.hpp>
#include <fuhglgraphics/scene/node.hpp>

#include <cstdint>
#include <functional>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>

namespace fuhgame::runtime {

/// One fixed tick of player input: world X/Z movement in [-1, 1] and a jump edge.
struct PlayInput {
    fuhgl::math::Vec2 move{0.f, 0.f};
    bool jump = false;
    bool interact = false; ///< edge (E): open/close the nearest door in reach, and "use" for the rules (zone_use)
    int itemKey = 0;       ///< edge: use key 1 .. 9 (the k-th usable item, item_use); 0 = none
    bool sprint = false;  ///< held input: sprint for this tick; otherwise normal walking
};

/// The doors of a dungeon at play time. Closed doors are static collision
/// boxes over their portal; interact toggles the nearest one within reach.
/// A door slides sideways into the wall over `slideSeconds` (advance()) and
/// stops colliding once fully open; closing collides at once and is refused
/// while a body stands in the doorway. GL-free.
class DungeonDoors {
public:
    static constexpr float reach = 2.2f;
    static constexpr float slideSeconds = 0.4f;
    /// Adds one closed box per door prop to `collision` (which must outlive this).
    bool build(const project::LevelDungeonContent& dungeon, physics::CollisionWorld& collision, std::string& error);
    std::size_t count() const noexcept { return doors_.size(); }
    std::size_t openCount() const noexcept;
    /// Target state: true from the moment the door was told to open.
    bool open(std::size_t door) const noexcept { return door < doors_.size() && doors_[door].open; }
    /// 0 = closed .. 1 = fully open (slid into the wall).
    float openness(std::size_t door) const noexcept { return door < doors_.size() ? doors_[door].openness : 0.f; }
    /// Move doors toward their target state; a door opening stops colliding
    /// when it reaches 1. Returns true while any door moved.
    bool advance(float seconds, physics::CollisionWorld& collision) noexcept;
    /// Index into LevelDungeonContent::props.
    std::size_t prop(std::size_t door) const noexcept { return door < doors_.size() ? doors_[door].prop : 0; }
    /// World pose of the door prop: its placement, slid into the wall when open.
    fuhgl::math::Mat4 model(std::size_t door) const noexcept;
    /// Translation part of model(): the placement, slid by openness.
    fuhgl::math::Vec3 position(std::size_t door) const noexcept;
    /// Nearest door whose leaf is within `reach` of the feet, or -1.
    int nearest(fuhgl::math::Vec3 feet) const noexcept;
    /// Save games: open (fully slid, not colliding) or close a door at once.
    bool setOpen(std::size_t door, bool open, physics::CollisionWorld& collision) noexcept;
    /// Toggle the nearest door; false when none is in reach or it would close
    /// on the body (feet, radius, height).
    bool toggleNear(fuhgl::math::Vec3 feet, float radius, float height, physics::CollisionWorld& collision) noexcept;
    /// As above; closing is also refused while `occupied` reports something in
    /// the door's box (e.g. PlayObjects::occupied: balls, crates, native capsule).
    using Occupancy = std::function<bool(const physics::Aabb&)>;
    bool toggleNear(fuhgl::math::Vec3 feet, float radius, float height, physics::CollisionWorld& collision,
                    const Occupancy& occupied);
private:
    struct Door {
        std::size_t prop = 0, box = 0;
        physics::Aabb bounds;
        fuhgl::math::Vec3 position{}, slide{};
        float yaw = 0.f, openness = 0.f;
        bool open = false;
    };
    std::vector<Door> doors_;
};

/// Stand on the nearest walkable street cell near (x, z) (streets are free of
/// buildings), facing the direction with the longest road ahead. Without roads
/// any walkable cell counts, and so it does when no street is in reach. Searches up to 80 world units. GL-free.
/// `accept` (optional) sees each legacy candidate before it is taken and may
/// refine it (e.g. onto native support); returning false skips the candidate and
/// the search continues outward. GL-free.
using SpawnAccept = std::function<bool(physics::CharacterState&)>;
bool findStreetSpawn(const fuhglgraphics::procedural::GeneratedWorld& world,
                     const physics::CollisionWorld& collision, const physics::CharacterController& controller,
                     float x, float z, physics::CharacterState& state, fuhgl::math::Vec3& direction,
                     const SpawnAccept& accept = {});
/// The free place nearest to (x, z), street or not: for somebody who walks on into the next level. GL-free.
bool findOpenSpawn(const physics::CollisionWorld& collision, const physics::CharacterController& controller,
                   float x, float z, physics::CharacterState& state, const SpawnAccept& accept = {});

/// Dungeon collision on `collision` (built over the play terrain): floors,
/// walls and trim as one resident triangle chunk, furniture footprints as
/// static boxes; doors are skipped so portals stay open. GL-free.
bool buildDungeonCollision(const project::LevelDungeonContent& dungeon, physics::CollisionWorld& collision,
                           std::string& error);
/// Free floor at (x, z) when `useOrigin`, else in the entrance room, searched
/// outward in half-unit rings past furniture; faces the entrance's first portal.
/// `accept` works as for findStreetSpawn.
bool findDungeonSpawn(const project::LevelDungeonContent& dungeon, const physics::CollisionWorld& collision,
                      const physics::CharacterController& controller, float x, float z, bool useOrigin,
                      physics::CharacterState& state, fuhgl::math::Vec3& direction,
                      const SpawnAccept& accept = {});
/// The terrain a level is played on: its geo world; for a dungeon world flat
/// ground at the floor height under the whole room grid; for a level without a
/// world flat ground that covers every resolved placement plus a 32-unit margin
/// (64 .. 4096 units). Shared by the editor's play session and the player.
bool buildPlayWorld(const std::filesystem::path& projectRoot, const project::Manifest& manifest,
                    const project::LevelDocument& level, const std::vector<project::LevelPlacement>& placements,
                    fuhglgraphics::procedural::GeneratedWorld& output, std::string& error);

/// An isolated, GL-free game run of one level: its own entity registry, scene
/// graph, materialized placements, collision and player. It copies the level
/// and manifest at start and never writes project files or touches the
/// editor's document, registry or scene. Collision chunks around the player
/// are prepared synchronously on the calling thread. Call on one thread.
class PlaySession {
public:
    PlaySession();
    /// A separately linked host supplies its trusted, immutable module catalog.
    explicit PlaySession(project::NativeModuleCatalog modules);
    ~PlaySession();
    PlaySession(const PlaySession&) = delete;
    PlaySession& operator=(const PlaySession&) = delete;

    /// `world` is the level's generated geo world (kept alive by the session);
    /// pass null for a level without one to play on flat ground. The player spawns at placement "spawn" (else
    /// the world center). Failure leaves the session stopped.
    bool start(const std::filesystem::path& projectRoot, const project::Manifest& manifest,
               const project::LevelDocument& level, const project::LevelGenerators& generators,
               std::shared_ptr<const fuhglgraphics::procedural::GeneratedWorld> world, std::string& error);
    /// Same for a level with a dungeon world: floors, walls and trim collide as
    /// triangles, furniture as boxes (doors stay open). The player spawns at
    /// placement "spawn", else in the entrance room facing its first portal.
    bool start(const std::filesystem::path& projectRoot, const project::Manifest& manifest,
               const project::LevelDocument& level, const project::LevelGenerators& generators,
               std::shared_ptr<const fuhglgraphics::procedural::GeneratedWorld> world,
               std::shared_ptr<const project::LevelDungeonContent> dungeon, std::string& error);
    /// Sounds of "audio.source" components play only while enabled (default off,
    /// so tests and tools stay silent). Set before start(). `device` null = the
    /// real output, else a silent one; a given device must outlive the run.
    /// The game the levels belong to (game.json; null: none). Set before the
    /// first start(): it starts a fresh game state, which then lasts across every
    /// later start() (level switches) until setGame() is called again.
    void setGame(std::shared_ptr<const project::GameDefinition> game);
    /// Validated project level IDs for world queries (legacy SDK callers may omit).
    void setKnownQueryLevels(std::set<std::string> levels) { queryLevels_ = std::move(levels); }
    const project::GameDefinition* game() const noexcept { return game_.get(); }
    /// Items, game variables and outcome of the whole game (all levels).
    const GameState& gameState() const noexcept { return gameState_; }
    /// Run-wide quests; null outside a running, quest-enabled project.
    const QuestRuntime* quests() const noexcept { return state_ && questHost_.enabled() ? &questHost_.runtime() : nullptr; }
    /// SDK watches share the native dependency set; only available while playing.
    bool setWorldFactDependencies(const std::vector<FactAddress>& addresses, std::string& error);
    /// Run-local narrative owner; no raw mutation or asset editing.
    const NarrativeFacts* narrativeFacts() const noexcept { return state_ ? &questHost_.narrativeFacts() : nullptr; }
    /// Trusted SDK operation between ticks, on declared facts only.
    bool applyNarrativeFacts(const std::vector<NarrativeFactWrite>& writes, std::string& error);
    std::uint64_t worldFactTick() const noexcept { return questHost_.worldTick(); }
    const std::vector<WorldFactChange>& worldFactChanges() const noexcept { return questHost_.factChanges(); }
    bool startQuest(const std::string& graphId, const QuestBindings& bindings, std::uint64_t& id, std::string& error);
    bool signalQuestObjective(const QuestObjectiveSignal& signal, std::string& error);
    bool cancelQuest(std::uint64_t id, std::string& error);
    /// Answer a line or choice of quests()->offers().
    bool decideQuest(const QuestDecision& decision, std::string& error);
    /// Report a registered event from the host or a test; quests react on the next tick.
    bool postQuestEvent(QuestEvent event, std::string& error);
    /// What the last load() could not carry over from an older project version.
    const std::vector<std::string>& questLoadReport() const noexcept { return questReport_; }
    /// The next start() puts the player on this placement instead of "spawn"
    /// (a level_load target); used once. Empty: the level's own start.
    void setStartPlacement(std::string placement) { startPlacement_ = std::move(placement); }
    /// A rule asked to switch levels (level_load). The run stands still from
    /// then on; the host loads that level and calls start() again.
    const std::optional<LevelLoadRequest>& levelLoad() const noexcept { return levelLoad_; }
    /// ID of the running level (empty when stopped).
    const std::string& levelId() const noexcept;
    void setAudio(bool enabled, audio::Device* device = nullptr) noexcept { audioEnabled_ = enabled; audioDevice_ = device; }
    /// Sources and occlusion of the running game; null when stopped or silent.
    const PlayAudio* audio() const noexcept;
    /// Where the player listens and looks, e.g. from a strategy camera; none = the figure.
    void setListener(std::optional<std::pair<fuhgl::math::Vec3, fuhgl::math::Vec3>> earAndDirection) { listener_ = earAndDirection; }
    /// Transient effects belong to a level and are never saved. A sink is
    /// optional; it must outlive the session and can only change when empty.
    bool setEffectSink(EffectEventSink* sink) noexcept {
        if (!effects_.setSink(&effectSounds_)) return false;
        effectSounds_.setNext(sink);
        return true;
    }
    const EffectSounds& effectSounds() const noexcept { return effectSounds_; }
    /// False: recipes without their pictures and models (comparison runs).
    void setEffectAssets(bool enabled) noexcept { effectAssets_ = enabled; }
    bool effectAssets() const noexcept { return effectAssets_; }
    /// Opt in to a previously imported project cache on subsequent launches.
    /// Normal play/export continues to load only authored source documents.
    void setUseImportedEffectCache(bool enabled) noexcept { useImportedEffectCache_ = enabled; }
    bool useImportedEffectCache() const noexcept { return useImportedEffectCache_; }
    const EffectPool* effects() const noexcept { return state_ ? &effects_ : nullptr; }
    bool startEffect(std::string_view assetId, EffectPosition position, EffectHandle& output, std::string& error);
    bool stopEffect(EffectHandle handle) noexcept { return effects_.stop(handle); }
    bool moveEffect(EffectHandle handle, EffectPosition position) noexcept { return effects_.move(handle, position); }
    /// Releases every runtime-owned entity, node, collider and effect.
    void stop();
    bool running() const noexcept { return static_cast<bool>(state_); }
    bool paused() const noexcept { return paused_; }
    void setPaused(bool paused) noexcept { paused_ = paused; }

    /// Advance one fixed tick (1/240 .. 1/10 s). Paused sessions ignore
    /// update() but step() still advances: it is the debugger's single step.
    bool step(double seconds, const PlayInput& input, std::string& error);
    /// Accumulates frame time into fixed 1/60 s ticks unless paused (max 8 per call).
    bool update(double seconds, const PlayInput& input, std::string& error);

    static constexpr double fixedStep = 1.0 / 60.0;
    std::uint64_t ticks() const noexcept;
    fuhgl::math::Vec3 playerFeet() const noexcept;
    fuhgl::math::Vec3 spawnFeet() const noexcept;
    fuhgl::math::Vec3 spawnDirection() const noexcept;
    bool grounded() const noexcept;
    std::size_t activeChunks() const noexcept;
    std::size_t placementCount() const noexcept;
    std::size_t entityCount() const noexcept;
    /// Runtime scene (placements + player node) for drawing; null when stopped.
    const fuhglgraphics::scene::Node* scene() const noexcept;
    const physics::CollisionWorld* collision() const noexcept;
    const physics::CharacterSettings& characterSettings() const noexcept { return controller_.settings(); }
    /// Doors of a dungeon run (empty otherwise).
    const DungeonDoors* doors() const noexcept;
    /// Baked period props of the run (also static collision boxes).
    const std::vector<project::PlacedPeriodProp>& props() const noexcept;
    /// Bodies and trigger zones of the run; null when stopped.
    const PlayObjects* objects() const noexcept;
    /// Change a motor during a running/paused session; never writes the level.
    bool setJointServo(const std::string& id, const std::optional<project::LevelServo>& servo, std::string& error);
    bool setJointSliderMotor(const std::string& id, const std::optional<project::LevelSliderMotor>& motor, std::string& error);
    bool setJointMotor(const std::string& id, const std::optional<project::LevelMotor>& motor, std::string& error);
    /// NPCs ("npc.agent") and their navigation grid; null when stopped.
    const NpcAgents* npcs() const noexcept;
    /// What the native modules show: props, spawned figures, towers. Null when stopped.
    const ModuleScene* moduleScene() const noexcept;
    /// The camera a module asked for (StrategyView), with the position of its focus.
    std::optional<StrategyView> strategyView(fuhgl::math::Vec3& focus) const;
    /// Places of the modules that can be clicked (PickTarget).
    std::vector<PickSphere> pickTargets() const;
    /// Tell the modules about a click on a PickTarget (empty = next to all of them) or a letter key
    /// ("key.n"), as the Player does. They see it in the next tick.
    bool pickTarget(const std::string& id, std::string& error);
    bool moduleCommand(const std::string& name, std::string& error);
    /// Snapshot of the native module HUD values (also exposed through MCP).
    const std::vector<std::string>& nativeHudLines() const noexcept;
    /// Rules of the level (variables, timers, outcome); null when stopped.
    const GameLogic* logic() const noexcept;
    /// Debug/MCP: set a logic variable of the running game (never the level).
    bool setLogicValue(const std::string& variable, double value, std::string& error);
    /// Debug/MCP: set how many of an item the player carries.
    bool setItemCount(const std::string& item, double count, std::string& error);
    /// "won" or "lost" stop the player's input; bodies keep moving.
    GameOutcome outcome() const noexcept;
    /// Save games (M9 basis): take the state of the running game, or put a save
    /// of the same level (same fingerprint) into it, with the game state (items,
    /// game variables) when there is a game. Never touches the level file. To load
    /// a save of another level, start that level (save.levelId) first.
    bool save(SaveGame& output, std::string& error) const;
    bool load(const SaveGame& save, std::string& error);
    /// Kick a dynamic body of the running or paused game (runtime only).
    bool pushBody(const std::string& placement, fuhgl::math::Vec3 delta, std::string& error);

private:
    struct State;
    bool launch(const std::filesystem::path& projectRoot, const project::Manifest& manifest,
                const project::LevelDocument& level, const project::LevelGenerators& generators,
                std::shared_ptr<const fuhglgraphics::procedural::GeneratedWorld> world,
                std::shared_ptr<const project::LevelDungeonContent> dungeon, std::string& error);
    void stopLevel(); ///< Release level resources without resetting run-wide quests.
    bool streamChunks(std::string& error);
    project::NativeModuleCatalog modules_;
    project::MeshLibrary meshes_; ///< for "mesh.model" placements
    physics::CharacterController controller_;
    std::unique_ptr<State> state_;
    EffectSounds effectSounds_; ///< outlives the pool that reports to it
    EffectPool effects_; ///< Persistent slot generations across level launches.
    ModelMarks modelMarks_;
    AnchoredEffects anchoredEffects_;
    bool useImportedEffectCache_ = false, effectAssets_ = true;
    std::shared_ptr<const project::GameDefinition> game_;
    std::set<std::string> queryLevels_;
    GameState gameState_;
    bool carryOut(const LogicRequests& requests, physics::CharacterState& character, std::string& error);
    QuestHost questHost_;
    QuestActionHost questActions_;
    std::vector<std::string> questReport_;
    std::function<bool(std::string&)> relaunch_; ///< the running level from its start, for save games with native modules
    NpcSpawnEpochs npcSpawnEpochs_; ///< incarnation IDs survive level replacement
    std::optional<std::pair<std::filesystem::path, std::string>> questProject_;
    std::string startPlacement_, arrivedAt_;
    std::optional<LevelLoadRequest> levelLoad_;
    bool paused_ = false;
    std::optional<std::pair<fuhgl::math::Vec3, fuhgl::math::Vec3>> listener_;
    bool audioEnabled_ = false;
    audio::Device* audioDevice_ = nullptr;
};

} // namespace fuhgame::runtime

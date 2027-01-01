#pragma once

/// @file game_logic.hpp
/// @brief Runs the rules of a level (project::LevelLogic) during play (M5).
/// Deterministic and GL-free: the same zone events and tick lengths always
/// give the same variables, timers, messages and outcome, in a headless test,
/// in the editor's play session and in the player.

#include <fuhgame/project/game_definition.hpp>
#include <fuhgame/project/level_logic.hpp>

#include <cstdint>
#include <map>
#include <fuhgl/math/vec.hpp>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace fuhgame::runtime {

enum class GameOutcome { Playing, Won, Lost };
const char* gameOutcomeName(GameOutcome outcome) noexcept;

/// A trigger zone of placement `placement` was entered or left this tick.
struct LogicZoneEvent {
    std::string placement;
    bool enter = true;
    bool npc = false; ///< the NPC of `placement` touched the player ("npc_touch")
};

/// A message of a "message", "win" or "lose" action.
struct LogicNotice {
    std::uint64_t tick = 0;
    double time = 0;   ///< play seconds when it was shown
    std::string text;
    std::string rule;
};

/// What the host reports for one tick besides zone events.
struct LogicInput {
    std::vector<LogicZoneEvent> zones;
    std::vector<std::string> inside;  ///< trigger zones (placements) the player is in now ("zone_stay", "zone_use")
    bool use = false;                 ///< the player pressed "use" (E) this tick
    std::vector<std::string> itemUse; ///< items the player used this tick
    std::vector<std::pair<std::string, std::string>> scenes; ///< "cinematic_event" or "cinematic_end" and its source
};

/// A level_load action: the host switches to `level` (a level ID) and puts the
/// player on placement `at` there (empty: the level's own start).
struct LevelLoadRequest {
    std::string level;
    std::string at;
    std::optional<fuhgl::math::Vec3> near; ///< see TravelRequest::near
};

/// An "effect"/"effect_stop" action: start or stop an effect asset, optionally
/// anchored to a placement (empty anchor: the event's source placement).
struct EffectRequest {
    std::string assetId;  ///< effect asset ID from the project manifest
    std::string anchor;   ///< placement ID for the effect position (empty = event source)
    bool stop = false;    ///< true: stop all instances of the asset, false: start one
};

/// A "sound" action: play a sound asset once, optionally at a placement position.
struct SoundRequest {
    std::string assetId;  ///< sound asset ID from the project manifest
    std::string anchor;   ///< placement ID for the 3D position (empty = player)
};

/// Requests of one tick that only the host can carry out.
struct LogicRequests {
    std::optional<std::string> teleport;                 ///< put the player on this placement
    std::vector<std::pair<std::string, double>> servos;  ///< joint ID, target
    bool hiddenChanged = false;                          ///< hide/show ran: refresh what is drawn
    std::optional<LevelLoadRequest> levelLoad;           ///< switch levels after this tick
    std::vector<EffectRequest> effects;                  ///< start/stop effects this tick
    std::vector<SoundRequest> sounds;                    ///< play sounds this tick
    std::vector<std::string> cinematics;                 ///< show scenes, see runtime/cinematic.hpp
};

struct LogicTimerState { bool running = false; double remaining = 0; };

/// A committed Action change awaiting the existing rule queue on next step.
/// Sequence is shared across game and current level changes, not a new bus.
struct LogicActionChange {
    std::uint64_t sequence = 0;
    std::string event, source;
};

/// What lasts across the levels of one game (game.json): game-wide variables
/// and timers, item counts, how often game rules ran and the outcome. The
/// host keeps one GameState for the whole game and hands it to the GameLogic
/// of each level it loads; save games store its snapshot.
struct GameState {
    std::map<std::string, double> values;          ///< game variable ID (without "game.") -> value
    std::map<std::string, LogicTimerState> timers;
    std::map<std::string, double> items;           ///< item ID -> count
    std::map<std::string, unsigned> runs;          ///< game rule ID -> runs
    std::map<std::string, double> lastRun;         ///< game rule ID -> game time of the last run (cooldown)
    double elapsed = 0;                            ///< play seconds of the whole game
    bool started = false;                          ///< the game's "start" event ran
    bool ready = false;                            ///< reset() ran (GameLogic::build resets a state that is not ready)
    GameOutcome outcome = GameOutcome::Playing;
    std::string outcomeText;
    /// Transient committed game-wide Action changes survive ordinary travel.
    /// Save/restore of pending consequences is deferred to QE-06/QE-10.
    std::vector<LogicActionChange> actionChanges{};
    std::uint64_t nextActionChange = 1;
    /// keepLevels: GameLogic::snapshot() of each level left so far, by level ID.
    std::map<std::string, fuhglgraphics::io::Json> levels;
    /// NativeState of the modules, by module ID; written when a level is left or saved.
    std::map<std::string, fuhglgraphics::io::Json> modules;
    /// Initial values of `game` (a fresh game).
    void reset(const project::GameDefinition& game);
    /// Initial variables, timers and items again; played time, levels and modules stay (TravelRequest::fresh).
    void refresh(const project::GameDefinition& game);
    fuhglgraphics::io::Json snapshot() const;
    bool restore(const fuhglgraphics::io::Json& snapshot, const project::GameDefinition& game, std::string& error);
    /// A snapshot of an older version of the game: take out variables, timers, items and rules the game no
    /// longer has. New ones keep their initial values in restore(). Returns how many entries went.
    static std::size_t fit(fuhglgraphics::io::Json& snapshot, const project::GameDefinition& game);
};

/// Runtime state of a level's rules. Order inside one tick: the "start" event
/// (first tick only), then zone events in the given order, then timers that
/// run out in declaration order. Every event runs its matching rules in
/// document order; a rule whose conditions hold runs all its actions. A
/// changed variable queues a "variable" event behind the current one. At most
/// `cascadeLimit` rule runs happen per tick, so rules that trigger each other
/// in a circle cannot hang the game. After "win" or "lose" no rule runs any more.
class GameLogic {
public:
    static constexpr unsigned cascadeLimit = 256;
    static constexpr std::size_t maxPendingActionChanges = 512;
    static constexpr double messageSeconds = 4.0;

    /// Takes a copy of `logic` (and of `game`), which must already be valid
    /// (validateLevelLogic / loadGameProject). `state` is the game's state that
    /// lasts across levels; null: a state of its own, fresh from `game`.
    void build(const project::LevelLogic& logic, const project::GameDefinition* game = nullptr, GameState* state = nullptr);
    bool empty() const noexcept { return logic_.empty() && game_.empty(); }
    const project::LevelLogic& document() const noexcept { return logic_; }
    const project::GameDefinition& game() const noexcept { return game_; }

    void tick(std::uint64_t tick, double seconds, const std::vector<LogicZoneEvent>& zones, LogicRequests& requests);
    /// The full tick: zone events plus where the player is, "use" and used items.
    void step(std::uint64_t tick, double seconds, const LogicInput& input, LogicRequests& requests);

    /// Won or lost ends the whole game, in every level.
    GameOutcome outcome() const noexcept { return state().outcome; }
    const std::string& outcomeText() const noexcept { return state().outcomeText; }
    double elapsed() const noexcept { return elapsed_; }
    /// Level variables by ID, game variables as "game.<id>".
    std::optional<double> value(const std::string& variable) const;
    /// Debug/MCP: set a variable (clamped). Queues no event until the next tick.
    bool setValue(const std::string& variable, double value);
    /// Add to a variable in the next step, with its "variable" event; false when unknown.
    bool addLater(const std::string& variable, double delta);
    bool timerRunning(const std::string& timer) const;
    double timerRemaining(const std::string& timer) const;
    /// How many of an item the player carries (0 for an unknown item).
    double itemCount(const std::string& item) const;
    /// Debug/MCP: set an item count (clamped to 0 .. max).
    bool setItemCount(const std::string& item, double count);
    /// Strict trusted Action boundary between ticks (QE-05B.2a). Supports
    /// set/add, item_give/item_take, timer_start/timer_stop only. Rejects
    /// unknown targets, nonfinite/out-of-range values and insufficient
    /// inventory instead of silently clamping. On false no mutation/event.
    /// Committed variable/item events enter the ordinary next step queue.
    bool applyStateAction(const project::LogicAction& action, std::string& error);
    /// The usable items in game.json order: use key k (1 .. 9) means entry k-1.
    std::vector<std::string> usableItems() const;
    const GameState& gameState() const noexcept { return state(); }
    bool hidden(const std::string& placement) const { return hidden_.count(placement) > 0; }
    const std::set<std::string>& hiddenPlacements() const noexcept { return hidden_; }
    const std::vector<LogicNotice>& notices() const noexcept { return notices_; }
    unsigned ruleRuns(const std::string& rule) const;
    /// True once a tick hit cascadeLimit (rules probably trigger each other).
    bool overflowed() const noexcept { return overflowed_; }
    /// Lines for the HUD: variables and running timers marked `hud` (level,
    /// then game), then the carried `hud` items ("Münzen: 3", "Zeit: 12",
    /// "[1] Trank: 2" for an item on use key 1).
    std::vector<std::string> hudLines() const;
    /// Messages younger than messageSeconds, oldest first (at most 4).
    std::vector<std::string> recentMessages() const;

    /// keepLevels (game.json): note this level's rule state in the game state
    /// as the player leaves level `levelId`, and put it back when the level is
    /// built again (resumeLevel: true when there was one). Without keepLevels
    /// both do nothing. The game's outcome is never taken from a kept level.
    void rememberLevel(const std::string& levelId);
    bool resumeLevel(const std::string& levelId, std::string& error);

    /// Runtime state of this level for save games; restore() needs the same
    /// document. The game state is saved separately (GameState::snapshot).
    fuhglgraphics::io::Json snapshot() const;
    bool restore(const fuhglgraphics::io::Json& snapshot, std::string& error);
    /// Like GameState::fit, for the rules of this level.
    std::size_t fit(fuhglgraphics::io::Json& snapshot) const;

private:
    struct Event { std::string event, source; };
    using Timer = LogicTimerState;
    GameState& state() noexcept { return external_ ? *external_ : own_; }
    const GameState& state() const noexcept { return external_ ? *external_ : own_; }
    void run(const Event& event, std::uint64_t tick, LogicRequests& requests, std::vector<Event>& queue, unsigned& runs);
    bool runRule(const project::LogicRule& rule, bool gameRule, std::uint64_t tick, LogicRequests& requests,
                 std::vector<Event>& queue, unsigned& runs, const std::string& eventSource = {});
    bool listens(const std::string& event, const std::string& source) const;
    bool holds(const project::LogicCondition& condition) const;
    std::vector<std::pair<std::string, double>> added_;
    double* slot(const std::string& variable);
    const double* slot(const std::string& variable) const;
    Timer* timerSlot(const std::string& timer);
    const Timer* timerSlot(const std::string& timer) const;
    const project::LogicTimer* timerSpec(const std::string& timer) const;
    void assign(const std::string& variable, double value, std::vector<Event>& queue);
    void changeItem(const std::string& item, double delta, std::vector<Event>& queue);
    double clamp(const std::string& variable, double value) const;
    bool queueActionChange(const std::string& event, const std::string& source, bool gameScoped, std::string& error);
    std::vector<LogicActionChange> actionChanges_;
    void finish(GameOutcome outcome, const std::string& text, const std::string& rule, std::uint64_t tick);
    project::LevelLogic logic_;
    project::GameDefinition game_;
    GameState own_;
    GameState* external_ = nullptr;
    std::map<std::string, double> values_;
    std::map<std::string, Timer> timers_;
    std::map<std::string, unsigned> runs_;
    std::map<std::string, double> lastRun_;
    std::set<std::string> hidden_;
    std::vector<LogicNotice> notices_;
    double elapsed_ = 0;
    bool started_ = false, overflowed_ = false;
};

} // namespace fuhgame::runtime


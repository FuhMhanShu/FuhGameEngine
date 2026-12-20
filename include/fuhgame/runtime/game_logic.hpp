#pragma once

/// @file game_logic.hpp
/// @brief Runs the rules of a level (project::LevelLogic) during play (M5).
/// Deterministic and GL-free: the same zone events and tick lengths always
/// give the same variables, timers, messages and outcome, in a headless test,
/// in the editor's play session and in the player.

#include <fuhgame/project/level_logic.hpp>

#include <cstdint>
#include <map>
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

/// Requests of one tick that only the host can carry out.
struct LogicRequests {
    std::optional<std::string> teleport;                 ///< put the player on this placement
    std::vector<std::pair<std::string, double>> servos;  ///< joint ID, target
    bool hiddenChanged = false;                          ///< hide/show ran: refresh what is drawn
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
    static constexpr double messageSeconds = 4.0;

    /// Takes a copy of `logic`, which must already be valid (validateLevelLogic).
    void build(const project::LevelLogic& logic);
    bool empty() const noexcept { return logic_.empty(); }
    const project::LevelLogic& document() const noexcept { return logic_; }

    void tick(std::uint64_t tick, double seconds, const std::vector<LogicZoneEvent>& zones, LogicRequests& requests);

    GameOutcome outcome() const noexcept { return outcome_; }
    const std::string& outcomeText() const noexcept { return outcomeText_; }
    double elapsed() const noexcept { return elapsed_; }
    std::optional<double> value(const std::string& variable) const;
    /// Debug/MCP: set a variable (clamped). Queues no event until the next tick.
    bool setValue(const std::string& variable, double value);
    bool timerRunning(const std::string& timer) const;
    double timerRemaining(const std::string& timer) const;
    bool hidden(const std::string& placement) const { return hidden_.count(placement) > 0; }
    const std::set<std::string>& hiddenPlacements() const noexcept { return hidden_; }
    const std::vector<LogicNotice>& notices() const noexcept { return notices_; }
    unsigned ruleRuns(const std::string& rule) const;
    /// True once a tick hit cascadeLimit (rules probably trigger each other).
    bool overflowed() const noexcept { return overflowed_; }
    /// Lines for the HUD: variables and running timers marked `hud`, in
    /// document order ("Münzen: 3", "Zeit: 12").
    std::vector<std::string> hudLines() const;
    /// Messages younger than messageSeconds, oldest first (at most 4).
    std::vector<std::string> recentMessages() const;

    /// Complete runtime state for save games; restore() needs the same document.
    fuhglgraphics::io::Json snapshot() const;
    bool restore(const fuhglgraphics::io::Json& snapshot, std::string& error);

private:
    struct Event { std::string event, source; };
    struct Timer { bool running = false; double remaining = 0; };
    void run(const Event& event, std::uint64_t tick, LogicRequests& requests, std::vector<Event>& queue, unsigned& runs);
    bool holds(const project::LogicCondition& condition) const;
    void assign(const std::string& variable, double value, std::vector<Event>& queue);
    double clamp(const std::string& variable, double value) const;
    project::LevelLogic logic_;
    std::map<std::string, double> values_;
    std::map<std::string, Timer> timers_;
    std::map<std::string, unsigned> runs_;
    std::set<std::string> hidden_;
    std::vector<LogicNotice> notices_;
    GameOutcome outcome_ = GameOutcome::Playing;
    std::string outcomeText_;
    double elapsed_ = 0;
    bool started_ = false, overflowed_ = false;
};

} // namespace fuhgame::runtime

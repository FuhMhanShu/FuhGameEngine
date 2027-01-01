#pragma once

/// @file quest_simulator.hpp
/// @brief Plays quests without a game (QE-13): a table of facts instead of the
/// world, recorded actions instead of effects, breakpoints, rewind and a
/// search for all ways through a quest. Never touches saves or project files.

#include <fuhgame/project/game_definition.hpp>
#include <fuhgame/runtime/quest_runtime.hpp>

namespace fuhgame::editor {

class QuestSimulator {
public:
    static constexpr std::size_t maxRewind = 600, maxPaths = 256, maxActions = 512;
    static constexpr int maxTicks = 36000;

    struct Action { std::uint64_t tick = 0; std::string text, outcome; };
    /// One way through a quest: the decisions in order and how it ended.
    struct Path { std::vector<std::string> steps; std::string end; };
    struct Exploration { std::vector<Path> paths; std::vector<std::string> unvisited; bool complete = true; };

    /// Take definitions, item and variable start values. Native strategies are
    /// played by "the first available option". Starts an empty run.
    bool configure(const project::QuestCatalog& catalog, const project::QuestNodeRegistry& registry, const runtime::ConditionRegistry& predicates,
                   const project::GameDefinition& game, const std::vector<project::NarrativeFactDefinition>& facts,
                   std::optional<std::set<std::string>> assets, std::string& error);
    bool active() const noexcept { return active_; }
    const runtime::QuestRuntime& run() const noexcept { return run_; }

    bool start(const std::string& quest, const runtime::QuestBindings& bindings, std::string& error);
    /// Advance; stops early at a breakpoint. Returns the ticks done, -1 on an error.
    int advance(int ticks, std::string& error);
    /// Answer the first line or choice; "" goes on after a line.
    bool decide(const std::string& option, std::string& error);
    /// Report success or failure to the objective that waits at this node.
    bool objective(const std::string& node, bool success, std::string& error);
    bool post(runtime::QuestEvent event, std::string& error);
    /// The event this node waits for, with a payload its filter accepts; nothing if it waits for something else.
    std::optional<runtime::QuestEvent> expected(std::uint64_t instance, const std::string& node) const;
    /// A null value makes the fact unreadable, as in a level that is not loaded.
    bool setFact(const runtime::FactAddress& address, const fuhglgraphics::io::Json& value, std::string& error);
    /// What this action (capability ID) answers from now on.
    void setOutcome(const std::string& action, runtime::ActionOutcome outcome) { outcomes_[action] = outcome; }
    void seed(std::uint64_t value) noexcept { run_.seed(value); }
    /// Node IDs as "quest/node".
    void setBreakpoints(std::set<std::string> nodes) { breakpoints_ = std::move(nodes); }
    const std::set<std::string>& breakpoints() const noexcept { return breakpoints_; }
    const std::string& stoppedAt() const noexcept { return stoppedAt_; }
    bool rewind(std::size_t ticks, std::string& error);
    void reset();

    const std::vector<Action>& actions() const noexcept { return actions_; }
    std::map<std::string, std::string> facts() const; ///< readable addresses and values
    /// Try every answer, objective result, event and timeout from the start of
    /// a quest. Bounded; `complete` is false if something was left out. The ways
    /// assume that every action succeeds; `unvisited` also tries that all are
    /// rejected and that all fail. Facts given with setFact() apply from the start.
    Exploration explore(const std::string& quest, const runtime::QuestBindings& bindings, std::string& error);

private:
    using Facts = std::map<runtime::FactAddress, fuhglgraphics::io::Json, project::FactAddressLess>;
    struct World { Facts facts; std::vector<Action> actions; };
    struct Checkpoint { fuhglgraphics::io::Json run; Facts facts; std::size_t actions = 0; };
    bool tick(std::string& error);
    runtime::ActionResult act(const std::string& id, const project::ActionArguments& arguments);
    runtime::FactResult read(const runtime::FactAddress& address) const;

    runtime::QuestRuntime run_;
    Facts facts_, initial_, given_;
    std::map<runtime::FactAddress, project::QuestValueKind, project::FactAddressLess> types_;
    std::map<std::string, std::pair<double, double>> limits_; ///< item -> 0 and its most
    std::vector<Action> actions_;
    std::map<std::string, runtime::ActionOutcome> outcomes_;
    std::optional<runtime::ActionOutcome> forced_; ///< explore(): what every action answers
    std::map<std::string, project::QuestEventDescriptor> events_;
    std::vector<runtime::QuestObjectiveSignal> signals_;
    std::set<std::string> breakpoints_;
    std::string stoppedAt_;
    std::deque<Checkpoint> history_;
    bool active_ = false;
};

} // namespace fuhgame::editor

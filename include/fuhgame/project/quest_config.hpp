#pragma once

/// @file quest_config.hpp
/// @brief Typed settings of the quest nodes added with QE-05C.2 to QE-09, and
/// of the start triggers of a graph. Data only; the graph codec stores the
/// validated JSON, loader, editor and runtime read it through these types.

#include <fuhgame/project/action_schema.hpp>
#include <fuhgame/project/quest_event.hpp>
#include <fuhgame/project/world_fact.hpp>

#include <cstdint>
#include <optional>

namespace fuhgame::project {

/// Where a value comes from when a node runs. No expressions and no silent
/// conversion: an unreadable fact takes the error port of its node.
/// JSON: {"literal":3} | {"parameter":"id"} | {"local":"id"} |
///       {"event":"field"} (start triggers only) | {"fact":{...}}
enum class QuestValueOrigin { Literal, Parameter, Local, Event, Fact };
struct QuestValueSource {
    QuestValueOrigin origin = QuestValueOrigin::Literal;
    fuhglgraphics::io::Json literal{};
    std::string name{}; ///< parameter, local or event field
    FactAddress fact{};
};
using QuestValueSources = std::map<std::string, QuestValueSource>;

struct QuestEventReference {
    std::string id;
    int version = 1;
};

/// assign: set a local, or add to a numeric one. Ports next / error.
struct QuestAssign {
    std::string local;
    QuestValueSource value;
    bool add = false;
};
/// wait-event: the next matching event continues, its fields go to locals.
struct QuestWaitEvent {
    QuestEventReference event;
    QuestValueSources where;                  ///< payload field -> required value
    std::map<std::string, std::string> store; ///< local -> payload field
    std::uint32_t timeoutTicks = 0;           ///< 0: no timeout port
};
/// emit-event: publish into the batch of the next tick, never recursively.
struct QuestEmit {
    QuestEventReference event;
    QuestValueSources payload;
};
/// schedule: one delayed action or event. It belongs to the run, not to the
/// quest, unless cancelWithQuest is set; arguments are resolved on entry.
struct QuestSchedule {
    std::string name;
    std::uint32_t ticks = 0;
    double seconds = 0; ///< play time; exactly one of ticks / seconds
    std::optional<ActionInvocation> action{};
    QuestValueSources bindings{};
    std::optional<QuestEmit> event{};
    std::optional<fuhglgraphics::io::Json> condition{}; ///< checked when due; false drops the job
    bool cancelWithQuest = false;
    std::uint32_t retryTicks = 0, retries = 0; ///< only after a side-effect-free rejection
};
/// line: one spoken or written line; presenters show it, headless hosts
/// advance it. Text is a key or plain text, {name} are placeholders.
struct QuestLine {
    std::string speaker, text, voice, animation;
    QuestValueSources arguments;
    std::uint32_t ticks = 0; ///< advance on its own after this time
};
struct QuestOption {
    std::string id, text;
    std::optional<fuhglgraphics::io::Json> condition{};
    double weight = 1;
    std::optional<QuestValueSource> utility{};
};
/// choice: one option is one output port. player and external wait for a
/// decision from the host; the others decide at the next fixed tick.
enum class QuestStrategy { Player, External, First, Weighted, Utility, Native };
struct QuestChoice {
    QuestStrategy strategy = QuestStrategy::Player;
    std::string native; ///< native.<module>.<strategy>
    std::string speaker, text;
    QuestValueSources arguments;
    std::vector<QuestOption> options;
    std::uint32_t timeoutTicks = 0;
    std::string fallback; ///< option taken on timeout; empty: port timeout
};
enum class QuestJournalState { Active, Done, Failed, Hidden };
struct QuestJournal {
    std::string entry, title, text;
    QuestJournalState state = QuestJournalState::Active;
    QuestValueSources arguments;
};
/// fork / join: structured parallel branches inside one instance.
struct QuestFork {
    std::vector<std::string> branches;
};
struct QuestJoin {
    std::string fork;
    std::uint32_t count = 0; ///< branches to wait for; 0: all
};
/// subquest: start another graph. Attached: wait for its end and share its
/// cancellation. Detached: continue at once, the child lives on its own.
struct QuestSubquest {
    std::string quest;
    QuestValueSources bindings;
    bool detached = false;
};
/// Starts a graph without host code: on an event or when a condition turns true.
struct QuestTrigger {
    std::string id;
    std::optional<QuestEventReference> event{};
    QuestValueSources where{};
    std::optional<fuhglgraphics::io::Json> condition{};
    QuestValueSources bindings{};
    bool once = true;
    std::uint32_t cooldownTicks = 0, maxActive = 1;
};

struct QuestConfigLimits {
    static constexpr std::size_t maxOptions = 16, maxBranches = 16, maxTriggers = 8, maxSources = 16;
    static constexpr double maxSeconds = 604800; ///< one week of play time
};

/// Strict: unknown members, wrong types and out-of-range values fail and
/// leave the output unchanged.
bool parseQuestSource(const fuhglgraphics::io::Json& value, QuestValueSource& output, std::string& error);
bool parseQuestSources(const fuhglgraphics::io::Json& value, QuestValueSources& output, std::string& error);
bool parseQuestConfig(const fuhglgraphics::io::Json& value, QuestAssign& output, std::string& error);
bool parseQuestConfig(const fuhglgraphics::io::Json& value, QuestWaitEvent& output, std::string& error);
bool parseQuestConfig(const fuhglgraphics::io::Json& value, QuestEmit& output, std::string& error);
bool parseQuestConfig(const fuhglgraphics::io::Json& value, QuestSchedule& output, std::string& error);
bool parseQuestConfig(const fuhglgraphics::io::Json& value, QuestLine& output, std::string& error);
bool parseQuestConfig(const fuhglgraphics::io::Json& value, QuestChoice& output, std::string& error);
bool parseQuestConfig(const fuhglgraphics::io::Json& value, QuestJournal& output, std::string& error);
bool parseQuestConfig(const fuhglgraphics::io::Json& value, QuestFork& output, std::string& error);
bool parseQuestConfig(const fuhglgraphics::io::Json& value, QuestJoin& output, std::string& error);
bool parseQuestConfig(const fuhglgraphics::io::Json& value, QuestSubquest& output, std::string& error);
bool parseQuestTrigger(const fuhglgraphics::io::Json& value, QuestTrigger& output, std::string& error);
/// wait-time {"seconds":n} and unschedule {"name":"id"}.
bool parseQuestSeconds(const fuhglgraphics::io::Json& value, double& output, std::string& error);
bool parseQuestJobName(const fuhglgraphics::io::Json& value, std::string& output, std::string& error);

const char* questJournalStateName(QuestJournalState state) noexcept;

} // namespace fuhgame::project

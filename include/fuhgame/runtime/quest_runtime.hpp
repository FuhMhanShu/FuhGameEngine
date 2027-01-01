#pragma once

/// @file quest_runtime.hpp
/// @brief GL-free deterministic quest interpreter (QE-02B to QE-10): control
/// flow, events, delayed consequences, dialogue, decisions, parallel branches
/// and subquests. A host owns one runtime per run and steps it on fixed ticks.

#include <fuhgame/project/quest_config.hpp>
#include <fuhgame/runtime/quest_instance.hpp>
#include <fuhgame/runtime/condition.hpp>
#include <fuhgame/runtime/action.hpp>

#include <deque>
#include <functional>
#include <optional>
#include <memory>
#include <variant>

namespace fuhgame::runtime {

/// Objective signals are addressed to the exact wait activation, not just
/// the quest or node. A stale signal from an earlier visit is rejected.
struct QuestObjectiveSignal {
    std::uint64_t instance = 0;
    std::string node;
    std::uint64_t activation = 0;
    bool success = true;
};

/// An answer to a QuestOffer: the option of a choice, or "" to go on after a line.
struct QuestDecision {
    std::uint64_t instance = 0;
    std::string node;
    std::uint64_t activation = 0;
    std::string option;
};

struct QuestTraceEntry {
    std::uint64_t tick = 0, instance = 0; ///< instance 0: run-wide (trigger or job)
    std::string node, event, port;
    std::uint32_t token = 0;
    std::uint64_t cause = 0; ///< sequence of the event or ID of the job behind this entry
};

/// A published gameplay event. Sequences are assigned by the runtime.
struct QuestEvent {
    std::string id;
    int version = 1;
    project::QuestEventPayload payload;
    std::uint64_t sequence = 0, tick = 0;
};

struct QuestOfferOption {
    std::string id, text;
    bool available = true; ///< as of this tick; checked again when decided
    bool settled = true;   ///< false: its facts cannot be read yet, e.g. in an unloaded level
};
/// What a waiting line or player/external choice shows. Data for any
/// presenter: HUD, subtitles, voice, tests or an external service.
struct QuestOffer {
    std::uint64_t instance = 0, activation = 0;
    std::string quest, node, audience; ///< audience: "line", "player" or "external"
    std::string speaker, text, voice, animation;
    QuestBindings arguments; ///< values of the {placeholders} in text
    std::vector<QuestOfferOption> options;
    std::uint64_t deadline = 0;
};

struct QuestJournalEntry {
    std::string entry, quest, title, text;
    project::QuestJournalState state = project::QuestJournalState::Active;
    QuestBindings arguments;
    std::uint64_t instance = 0, tick = 0;
};

/// Delayed consequence. It survives its quest and every level change.
struct QuestJob {
    std::uint64_t id = 0, instance = 0;
    std::string name, quest, node;
    std::uint64_t dueTick = 0, dueTime = 0; ///< one is nonzero
    std::optional<project::ActionInvocation> action{};
    std::optional<QuestEvent> event{};
    bool cancelWithQuest = false;
    std::uint32_t retryTicks = 0, retries = 0, attempt = 0;
};

/// What remains of finished quests, also readable as facts (namespace quest).
struct QuestHistory {
    std::uint64_t started = 0, completed = 0, failed = 0, cancelled = 0, lastTick = 0;
};

struct QuestDecisionContext {
    const QuestInstance& instance;
    const std::vector<QuestOfferOption>& options;
    const FactReader& facts;
    std::uint64_t tick = 0;
};
/// Trusted native strategy: an option ID, or nothing to think on. Read-only
/// and deterministic; an unavailable or unknown option is not taken.
using QuestStrategyFunction = std::function<std::optional<std::string>(const QuestDecisionContext&)>;
using QuestStrategies = std::map<std::string, QuestStrategyFunction>;

class QuestRuntime {
public:
    static constexpr std::size_t maxInstances = 128, stepsPerTick = 256, maxTrace = 4096;
    static constexpr std::size_t maxEvents = 1024, eventsPerTick = 256, maxJobs = 256, maxJournal = 512, maxTokens = 64;

    /// Validate and take a private copy of definitions. A successful call
    /// starts a fresh run; failure leaves the existing run unchanged.
    /// Optional trusted SDK bindings are copied, not their referenced owners.
    /// Owners must outlive the runtime; absent bindings disable Action quests.
    bool configure(const project::QuestCatalog& catalog, std::string& error,
                   std::optional<std::set<std::string>> assetIds = std::nullopt,
                   const project::QuestNodeRegistry& registry = {},
                   const ConditionRegistry& predicates = {}, const ActionRegistry* actions = nullptr,
                   const QuestStrategies& strategies = {});
    /// Allocate a new run-local ID; never reuse an ID even after discard.
    /// At the instance limit the oldest finished quest gives way.
    bool start(const std::string& graphId, const QuestBindings& bindings, std::uint64_t& id, std::string& error);
    bool cancel(std::uint64_t id, std::string& error);
    /// Clear run state but keep the validated definition catalog and asset IDs.
    void resetRun() noexcept;
    /// Seed of weighted decisions; part of the snapshot. Same seed, same run.
    void seed(std::uint64_t value) noexcept { random_ = value; }
    /// Check whether an objective signal addresses an unfulfilled current activation.
    bool accepts(const QuestObjectiveSignal& signal) const;
    /// Check the address and option of a decision. Availability is evaluated in step.
    bool accepts(const QuestDecision& decision) const;
    bool decide(const QuestDecision& decision, std::string& error);
    /// Queue an event for the next step. Events no quest listens to are
    /// validated and dropped. False: unknown, malformed or queue full.
    bool post(QuestEvent event, std::string& error);
    bool listens(const std::string& event) const noexcept { return subscriptions_.count(event) != 0; }
    /// Remove only terminal history to make room for more runs.
    bool discard(std::uint64_t id, std::string& error);

    /// Advance exactly one run tick. Validate all objective inputs before
    /// changing state. Order: signals, sealed events (waiting tokens, then
    /// triggers), condition triggers, due jobs, then round-robin execution
    /// with one shared budget. What exceeds it goes on in the next tick.
    /// Pause is implemented by the host simply not calling step.
    bool step(const std::vector<QuestObjectiveSignal>& signals, std::string& error,
              const FactReader& reader = {}, const ConditionTypeLookup& typeLookup = {}, double seconds = 1.0 / 60.0);
    /// Sorted, deduplicated union of all exact catalog fact dependencies.
    const std::vector<FactAddress>& guardDependencies() const noexcept { return guardDependencies_; }
    /// Adds the facts quest.active/started/completed/failed/cancelled
    /// (game scope, subject: quest ID) in front of another reader.
    FactReader questFacts(FactReader next) const;
    ConditionTypeLookup questFactTypes(ConditionTypeLookup next) const;

    const QuestInstance* find(std::uint64_t id) const noexcept;
    /// Immutable active node definition, including a registered specialization.
    /// Invalidated by configure/reset/restore; inspect only on the host thread.
    const project::QuestNode* activeNode(std::uint64_t id) const noexcept { return activeNode(id, 0); }
    const project::QuestNode* activeNode(std::uint64_t id, std::uint32_t token) const noexcept;
    const project::QuestCatalog& catalog() const noexcept { return catalog_; }
    const std::map<std::uint64_t, QuestInstance>& instances() const noexcept { return instances_; }
    /// Lines and choices waiting for an answer, as of the last step.
    const std::vector<QuestOffer>& offers() const noexcept { return offers_; }
    /// Entries by ID, oldest change first is up to the presenter (tick).
    const std::map<std::string, QuestJournalEntry>& journal() const noexcept { return journal_; }
    const std::map<std::uint64_t, QuestJob>& jobs() const noexcept { return jobs_; }
    const std::map<std::string, QuestHistory>& history() const noexcept { return history_; }
    std::uint64_t tick() const noexcept { return tick_; }
    double playSeconds() const noexcept { return double(time_) * 1e-6; }
    std::size_t lastSteps() const noexcept { return lastSteps_; }
    std::size_t pendingEvents() const noexcept { return events_.size(); }
    const std::deque<QuestTraceEntry>& trace() const noexcept { return trace_; }
    void clearTrace() { trace_.clear(); }

    /// JSON data-only core snapshot of the whole run between two ticks.
    /// Requires the same registered definition identity (revision + fingerprint).
    /// Restore validates all state before publishing; trace is diagnostic only
    /// and is cleared on success. IDs/ticks are exact decimal strings.
    fuhglgraphics::io::Json snapshot() const;
    /// Without a report a changed definition is refused. With one the run is
    /// carried over by ID: quests standing on a node that still exists go on,
    /// others are cancelled, and each such decision is listed in the report.
    bool restore(const fuhglgraphics::io::Json& value, std::string& error, std::vector<std::string>* report = nullptr);

private:
    using NodeConfig = std::variant<std::monostate, project::QuestValueSources, double, std::string, project::QuestAssign,
        project::QuestWaitEvent, project::QuestEmit, project::QuestSchedule, project::QuestLine, project::QuestChoice,
        project::QuestJournal, project::QuestFork, project::QuestJoin, project::QuestSubquest>;
    using NodeKey = std::pair<std::string, std::string>;
    struct TriggerState { std::uint64_t fired = 0, lastTick = 0; bool armed = true; };
    struct Tick { FactReader reader; ConditionTypeLookup types; }; ///< borrowed readers of one step

    bool restoreInstance(const fuhglgraphics::io::Json& saved, QuestRuntime& into, std::string& error,
                         std::vector<std::string>* report) const;
    bool restoreToken(const fuhglgraphics::io::Json& saved, const project::QuestGraph& graph, QuestToken& output) const;
    bool restoreRun(const fuhglgraphics::io::Json& value, QuestRuntime& into, std::string& error,
                    std::vector<std::string>* report) const;
    bool compile(const project::QuestGraph& graph, const project::QuestNodeRegistry& registry,
                 const ConditionRegistry& predicates, const QuestStrategies& strategies, std::string& error);
    bool plan(const NodeKey& key, const fuhglgraphics::io::Json& condition, const project::QuestNodeRegistry& registry,
              const ConditionRegistry& predicates, std::string& error);
    bool launch(const std::string& graphId, const QuestBindings& bindings, std::uint64_t parent, std::uint64_t cause,
                std::uint64_t& id, std::string& error);
    void finish(QuestInstance& instance, QuestStatus status);
    void release(QuestInstance& instance, std::uint32_t parent);
    const project::QuestNode& node(const QuestInstance& instance, const QuestToken& token) const;
    template<class T> const T& config(const QuestInstance& instance, const QuestToken& token) const;
    bool ready(const QuestToken& token) const noexcept;
    bool ready(const QuestInstance& instance) const noexcept;
    QuestToken* tokenAt(QuestInstance& instance, const std::string& node, std::uint64_t activation);
    void executeNext(QuestInstance& instance, const Tick& tick);
    void execute(QuestInstance& instance, QuestToken& token, const Tick& tick);
    void resume(QuestInstance& instance, QuestToken& token, const project::QuestNode& current, const Tick& tick);
    void arrive(QuestInstance& instance, QuestToken& token);
    void decideNow(QuestInstance& instance, QuestToken& token, const Tick& tick);
    void schedule(QuestInstance& instance, QuestToken& token, const Tick& tick);
    void move(QuestInstance& instance, QuestToken& token, const std::string& port);
    void deliver(const QuestEvent& event, const Tick& tick);
    void fireTriggers(const QuestEvent* event, const Tick& tick);
    void runJobs(const Tick& tick);
    void refreshOffers(const Tick& tick);
    bool publish(QuestEvent event);
    std::vector<QuestOfferOption> options(const QuestInstance& instance, const QuestToken& token,
                                          const project::QuestChoice& choice, const Tick& tick) const;
    std::optional<fuhglgraphics::io::Json> resolve(const project::QuestValueSource& source, const QuestInstance* instance,
                                                   const QuestEvent* event, const Tick& tick) const;
    std::optional<QuestBindings> resolveAll(const project::QuestValueSources& sources, const QuestInstance* instance,
                                            const QuestEvent* event, const Tick& tick) const;
    bool matches(const project::QuestValueSources& where, const QuestInstance* instance, const QuestEvent& event) const;
    void record(const QuestInstance& instance, const QuestToken& token, const std::string& event,
                const std::string& port = {}, std::uint64_t cause = 0);
    void record(const std::string& subject, const std::string& event, std::uint64_t cause);
    double draw() noexcept;

    project::QuestCatalog catalog_;
    std::set<std::string> actionGraphs_;
    std::optional<ActionRegistry> actionRegistry_;
    std::unique_ptr<ActionDispatcher> dispatcher_;
    bool stepping_ = false;
    std::map<NodeKey, ConditionPlan> plans_; ///< guards "node", options "node#option", jobs "node#", triggers "#id"
    std::map<NodeKey, NodeConfig> configs_;
    std::map<std::string, std::vector<project::QuestTrigger>> triggers_;
    std::map<std::string, QuestStrategyFunction> strategies_;
    project::QuestEventSchemas eventSchemas_;
    std::set<std::string> subscriptions_;
    std::vector<FactAddress> guardDependencies_;
    std::map<std::string, std::string> fingerprints_;
    std::optional<std::set<std::string>> assetIds_;
    std::map<std::uint64_t, QuestInstance> instances_;
    std::map<NodeKey, TriggerState> triggerStates_;
    std::deque<QuestEvent> events_;
    std::map<std::uint64_t, QuestJob> jobs_;
    std::map<std::string, QuestJournalEntry> journal_;
    std::map<std::string, QuestHistory> history_;
    std::vector<QuestOffer> offers_;
    std::uint64_t tick_ = 0, time_ = 0, nextId_ = 1, cursor_ = 0, nextEvent_ = 1, nextJob_ = 1, random_ = 1;
    std::size_t lastSteps_ = 0;
    std::deque<QuestTraceEntry> trace_;
};

} // namespace fuhgame::runtime

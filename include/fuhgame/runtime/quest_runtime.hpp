#pragma once

/// @file quest_runtime.hpp
/// @brief GL-free deterministic single-token quest interpreter (QE-02B).
/// A host owns one runtime per run and calls step only on a fixed tick.

#include <fuhgame/runtime/quest_instance.hpp>
#include <fuhgame/runtime/condition.hpp>
#include <fuhgame/runtime/action.hpp>

#include <deque>
#include <optional>
#include <memory>

namespace fuhgame::runtime {

/// Objective signals are addressed to the exact wait activation, not just
/// the quest or node. A stale signal from an earlier visit is rejected.
struct QuestObjectiveSignal {
    std::uint64_t instance = 0;
    std::string node;
    std::uint64_t activation = 0;
    bool success = true;
};

struct QuestTraceEntry {
    std::uint64_t tick = 0, instance = 0;
    std::string node, event, port;
};

class QuestRuntime {
public:
    static constexpr std::size_t maxInstances = 128, stepsPerTick = 256, maxTrace = 4096;

    /// Validate and take a private copy of definitions. A successful call
    /// starts a fresh run; failure leaves the existing run unchanged.
    /// Optional trusted SDK bindings are copied, not their referenced owners.
    /// Owners must outlive the runtime; absent bindings disable Action quests.
    bool configure(const project::QuestCatalog& catalog, std::string& error,
                   std::optional<std::set<std::string>> assetIds = std::nullopt,
                   const project::QuestNodeRegistry& registry = {},
                   const ConditionRegistry& predicates = {}, const ActionRegistry* actions = nullptr);
    /// Allocate a new run-local ID; never reuse an ID even after discard.
    bool start(const std::string& graphId, const QuestBindings& bindings, std::uint64_t& id, std::string& error);
    bool cancel(std::uint64_t id, std::string& error);
    /// Clear run state but keep the validated definition catalog and asset IDs.
    void resetRun() noexcept;
    /// Check whether an objective signal addresses an unfulfilled current activation.
    bool accepts(const QuestObjectiveSignal& signal) const;
    /// Remove only terminal history to make room for more runs.
    bool discard(std::uint64_t id, std::string& error);

    /// Advance exactly one run tick. Validate all objective inputs before
    /// changing state. On budget exhaustion keep the remaining work, with
    /// a round-robin cursor that persists through snapshots.
    /// Pause is implemented by the host simply not calling step.
    bool step(const std::vector<QuestObjectiveSignal>& signals, std::string& error,
              const FactReader& reader = {}, const ConditionTypeLookup& typeLookup = {});
    /// Sorted, deduplicated union of all exact catalog guard dependencies.
    const std::vector<FactAddress>& guardDependencies() const noexcept { return guardDependencies_; }
    const QuestInstance* find(std::uint64_t id) const noexcept;
    /// Immutable active node definition, including a registered specialization.
    /// Invalidated by configure/reset/restore; inspect only on the host thread.
    const project::QuestNode* activeNode(std::uint64_t id) const noexcept;
    const std::map<std::uint64_t, QuestInstance>& instances() const noexcept { return instances_; }
    std::uint64_t tick() const noexcept { return tick_; }
    std::size_t lastSteps() const noexcept { return lastSteps_; }
    const std::deque<QuestTraceEntry>& trace() const noexcept { return trace_; }
    void clearTrace() { trace_.clear(); }

    /// JSON data-only core snapshot, not a save-file format or file operation.
    /// Requires the same registered definition identity (revision + fingerprint).
    /// Restore validates all state before publishing; trace is diagnostic only
    /// and is cleared on success. IDs/ticks are exact decimal strings.
    fuhglgraphics::io::Json snapshot() const;
    /// Action catalogs cannot restore until the receipt ledger and world state
    /// share a persistence boundary (QE-10).
    bool restore(const fuhglgraphics::io::Json& value, std::string& error);

private:
    const project::QuestNode& node(const QuestInstance& instance) const;
    bool ready(const QuestInstance& instance) const noexcept;
    void execute(QuestInstance& instance, const FactReader& reader, const ConditionTypeLookup& typeLookup);
    void move(QuestInstance& instance, const std::string& port);
    void record(const QuestInstance& instance, const std::string& event, const std::string& port = {});

    project::QuestCatalog catalog_;
    std::set<std::string> actionGraphs_;
    std::optional<ActionRegistry> actionRegistry_;
    std::unique_ptr<ActionDispatcher> dispatcher_;
    bool stepping_ = false;
    std::map<std::pair<std::string, std::string>, ConditionPlan> guards_;
    std::vector<FactAddress> guardDependencies_;
    std::map<std::string, std::string> fingerprints_;
    std::optional<std::set<std::string>> assetIds_;
    std::map<std::uint64_t, QuestInstance> instances_;
    std::uint64_t tick_ = 0, nextId_ = 1, cursor_ = 0;
    std::size_t lastSteps_ = 0;
    std::deque<QuestTraceEntry> trace_;
};

} // namespace fuhgame::runtime

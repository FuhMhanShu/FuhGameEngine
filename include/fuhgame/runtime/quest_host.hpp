#pragma once

/// @file quest_host.hpp
/// @brief Shared, GL-free run adapter for Player and editor PlaySession.
#include <fuhgame/runtime/quest_runtime.hpp>
#include <fuhgame/runtime/narrative_facts.hpp>
#include <fuhgame/runtime/world_fact_observer.hpp>

#include <functional>

namespace fuhgame::runtime {

/// Owns the interpreter for the entire game run, not the current level.
/// Configure once per project; reset only on a fresh game. The host calls
/// fixedWorldTick after successful gameplay systems, with false during travel,
/// pause or game end. No asset is started implicitly by loading a catalog.
class QuestHost {
public:
    bool configure(const project::QuestCatalog& catalog, const project::Manifest& manifest, std::string& error,
                   const project::QuestNodeRegistry& registry = {},
                   const std::vector<project::NarrativeFactDefinition>& narrativeDefinitions = {},
                   const ConditionRegistry& predicates = {});
    bool enabled() const noexcept { return enabled_; }
    const QuestRuntime& runtime() const noexcept { return runtime_; }
    void resetRun() noexcept;
    const NarrativeFacts& narrativeFacts() const noexcept { return narrative_; }
    /// Trusted owner boundary between ticks; native objective readers remain read-only.
    bool applyNarrativeFacts(const std::vector<NarrativeFactWrite>& writes, std::string& error) {
        return narrative_.apply(writes, error);
    }
    /// Data-only restore for future save integration; a successful restore
    /// starts fresh observation baselines rather than emitting retroactive changes.
    bool restoreNarrativeFacts(const fuhglgraphics::io::Json& snapshot, std::string& error);
    bool start(const std::string& graphId, const QuestBindings& bindings, std::uint64_t& id, std::string& error);
    bool cancel(std::uint64_t id, std::string& error);
    /// Validate at submission; at most one signal per active instance.
    /// Accepted inputs survive a skipped tick/level change; cancel removes them.
    bool queueObjective(const QuestObjectiveSignal& signal, std::string& error);
    /// Optional read-only native objective probe, once per waiting extended
    /// objective per eligible tick in instance-ID order. Explicit queued
    /// signals take priority. Failed probes publish no results or quest tick.
    using ObjectiveProbe = std::function<bool(const QuestInstance&, const project::QuestNode&,
                                              std::optional<bool>&, std::string&)>;
    /// Legacy quest-only entry point; registered facts require fixedWorldTick.
    bool fixedTick(bool worldContinues, std::string& error, const ObjectiveProbe& probe = {});
    /// Replace one owner's dependency set, preserving other owners' watches.
    /// Empty removes that owner. Registration is transactional and bounded.
    bool setFactDependencies(const std::string& owner, const std::vector<FactAddress>& addresses, std::string& error);
    bool hasFactDependencies() const noexcept { return observer_.dependencyCount() != 0; }
    /// Last successful eligible world tick; unchanged on skipped/failed ticks.
    std::uint64_t worldTick() const noexcept { return worldTick_; }
    const std::vector<WorldFactChange>& factChanges() const noexcept { return factChanges_; }
    /// Clear transient changes and baselines without losing subscriptions.
    void resetFactObservations() noexcept;
    using ObservedObjectiveProbe = std::function<bool(const QuestInstance&, const project::QuestNode&,
        const std::vector<WorldFactChange>&, std::optional<bool>&, std::string&)>;
    /// Observe after world systems, then resolve quests. Publish the new batch
    /// only on success, including in projects with an empty quest catalog.
    bool fixedWorldTick(bool worldContinues, std::string& error, const FactReader& reader,
                        const ObservedObjectiveProbe& probe = {}, const ConditionTypeLookup& typeLookup = {});
private:
    QuestRuntime runtime_;
    NarrativeFacts narrative_;
    WorldFactObserver observer_;
    std::map<std::string, std::vector<FactAddress>> dependencies_;
    std::vector<WorldFactChange> factChanges_;
    std::uint64_t worldTick_ = 0;
    std::vector<QuestObjectiveSignal> pending_;
    bool enabled_ = false;
};

} // namespace fuhgame::runtime


#pragma once

/// @file quest_host.hpp
/// @brief Shared, GL-free run adapter for Player and editor PlaySession.
#include <fuhgame/runtime/quest_runtime.hpp>
#include <fuhgame/runtime/narrative_facts.hpp>
#include <fuhgame/runtime/world_fact_observer.hpp>

#include <functional>
#include <memory>

namespace fuhgame::runtime {

/// Builds the action bindings for one run around its narrative facts.
using QuestActionBinder = std::function<bool(NarrativeFacts&, ActionRegistry&, std::string&)>;

/// Owns the interpreter for the entire game run, not the current level.
/// Configure once per project; reset only on a fresh game. The host calls
/// fixedWorldTick after successful gameplay systems, with false during travel,
/// pause or game end. No asset is started implicitly by loading a catalog.
class QuestHost {
public:
    bool configure(const project::QuestCatalog& catalog, const project::Manifest& manifest, std::string& error,
                   const project::QuestNodeRegistry& registry = {},
                   const std::vector<project::NarrativeFactDefinition>& narrativeDefinitions = {},
                   const ConditionRegistry& predicates = {}, const QuestActionBinder& actions = {},
                   const QuestStrategies& strategies = {});
    bool enabled() const noexcept { return enabled_; }
    const QuestRuntime& runtime() const noexcept { return runtime_; }
    void resetRun() noexcept;
    void seed(std::uint64_t value) noexcept { runtime_.seed(value); }
    const NarrativeFacts& narrativeFacts() const noexcept { return *narrative_; }
    /// Trusted owner boundary between ticks; native objective readers remain read-only.
    bool applyNarrativeFacts(const std::vector<NarrativeFactWrite>& writes, std::string& error) {
        return narrative_->apply(writes, error);
    }
    /// Data-only restore for future save integration; a successful restore
    /// starts fresh observation baselines rather than emitting retroactive changes.
    /// The narrative part of a save game: quests and narrative facts. Null if
    /// the project has neither. Only between two ticks.
    fuhglgraphics::io::Json snapshot() const;
    /// Null (a save from before quests existed) starts without running quests.
    /// Fitted to a changed project; what could not go on is listed in report.
    bool restore(const fuhglgraphics::io::Json& saved, std::string& error, std::vector<std::string>& report);
    bool restoreNarrativeFacts(const fuhglgraphics::io::Json& snapshot, std::string& error);
    bool start(const std::string& graphId, const QuestBindings& bindings, std::uint64_t& id, std::string& error);
    bool cancel(std::uint64_t id, std::string& error);
    /// Validate at submission; at most one signal per active instance.
    /// Accepted inputs survive a skipped tick/level change; cancel removes them.
    bool queueObjective(const QuestObjectiveSignal& signal, std::string& error);
    /// See QuestRuntime::post and decide. Both survive a skipped tick.
    bool post(QuestEvent event, std::string& error) { return runtime_.post(std::move(event), error); }
    bool decide(const QuestDecision& decision, std::string& error) { return runtime_.decide(decision, error); }
    /// Reports engine.level.entered once per change of the active level.
    bool enterLevel(const std::string& level, std::string& error);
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
                        const ObservedObjectiveProbe& probe = {}, const ConditionTypeLookup& typeLookup = {},
                        double seconds = 1.0 / 60.0);
private:
    QuestRuntime runtime_;
    std::unique_ptr<NarrativeFacts> narrative_ = std::make_unique<NarrativeFacts>(); ///< stable address for bound actions
    WorldFactObserver observer_;
    std::map<std::string, std::vector<FactAddress>> dependencies_;
    std::vector<WorldFactChange> factChanges_;
    std::uint64_t worldTick_ = 0;
    std::vector<QuestObjectiveSignal> pending_;
    std::string level_;
    bool enabled_ = false;
};

} // namespace fuhgame::runtime


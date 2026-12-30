#pragma once

/// @file quest_host.hpp
/// @brief Shared, GL-free run adapter for Player and editor PlaySession.
#include <fuhgame/runtime/quest_runtime.hpp>

#include <functional>

namespace fuhgame::runtime {

/// Owns the interpreter for the entire game run, not the current level.
/// Configure once per project; reset only on a fresh game. The host calls
/// fixedTick after successful gameplay systems, with false during travel,
/// pause or game end. No asset is started implicitly by loading a catalog.
class QuestHost {
public:
    bool configure(const project::QuestCatalog& catalog, const project::Manifest& manifest, std::string& error,
                   const project::QuestNodeRegistry& registry = {});
    bool enabled() const noexcept { return enabled_; }
    const QuestRuntime& runtime() const noexcept { return runtime_; }
    void resetRun() noexcept;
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
    bool fixedTick(bool worldContinues, std::string& error, const ObjectiveProbe& probe = {});
private:
    QuestRuntime runtime_;
    std::vector<QuestObjectiveSignal> pending_;
    bool enabled_ = false;
};

} // namespace fuhgame::runtime

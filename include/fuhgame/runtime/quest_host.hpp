#pragma once

/// @file quest_host.hpp
/// @brief Shared, GL-free run adapter for Player and editor PlaySession.
#include <fuhgame/runtime/quest_runtime.hpp>

namespace fuhgame::runtime {

/// Owns the interpreter for the entire game run, not the current level.
/// Configure once per project; reset only on a fresh game. The host calls
/// fixedTick after successful gameplay systems, with false during travel,
/// pause or game end. No asset is started implicitly by loading a catalog.
class QuestHost {
public:
    bool configure(const project::QuestCatalog& catalog, const project::Manifest& manifest, std::string& error);
    bool enabled() const noexcept { return enabled_; }
    const QuestRuntime& runtime() const noexcept { return runtime_; }
    void resetRun() noexcept;
    bool start(const std::string& graphId, const QuestBindings& bindings, std::uint64_t& id, std::string& error);
    bool cancel(std::uint64_t id, std::string& error);
    /// Validate at submission; at most one signal per active instance.
    /// Accepted inputs survive a skipped tick/level change; cancel removes them.
    bool queueObjective(const QuestObjectiveSignal& signal, std::string& error);
    bool fixedTick(bool worldContinues, std::string& error);
private:
    QuestRuntime runtime_;
    std::vector<QuestObjectiveSignal> pending_;
    bool enabled_ = false;
};

} // namespace fuhgame::runtime

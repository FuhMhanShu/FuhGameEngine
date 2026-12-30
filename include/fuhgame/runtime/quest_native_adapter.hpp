#pragma once

/// @file quest_native_adapter.hpp
/// @brief Shared read-only bridge from existing gameplay owners to native quest objectives.

#include <fuhgame/project/native_modules.hpp>
#include <fuhgame/runtime/game_logic.hpp>
#include <fuhgame/runtime/quest_host.hpp>

namespace fuhgame::runtime {

/// Build a transient probe for a single host tick. The active native module
/// run, level registry and logic must outlive the call to fixedTick; never
/// retain this probe across a level change. Reads the existing owners, does
/// not copy world facts or offer any mutation method.
inline QuestHost::ObjectiveProbe nativeQuestObjectiveProbe(const project::NativeModuleRun& modules,
                                                           const entity::Registry& registry,
                                                           const GameLogic& logic) {
    if (!modules.hasQuestObjectiveReaders()) return {};
    return [&modules, &registry, &logic](const QuestInstance& instance, const project::QuestNode& node,
                                         std::optional<bool>& result, std::string& error) {
        return modules.questObjective({registry, node, instance.id, instance.activation,
            instance.parameters, instance.locals,
            [&logic](const std::string& name) { return logic.value(name); },
            [&logic](const std::string& item) { return logic.itemCount(item); }}, result, error);
    };
}

} // namespace fuhgame::runtime

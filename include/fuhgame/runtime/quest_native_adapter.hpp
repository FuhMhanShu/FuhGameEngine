#pragma once

/// @file quest_native_adapter.hpp
/// @brief Shared read-only bridge from existing gameplay owners to native quest objectives.

#include <fuhgame/project/native_modules.hpp>
#include <fuhgame/runtime/game_logic.hpp>
#include <fuhgame/runtime/quest_host.hpp>
#include <fuhgame/runtime/native_world_query.hpp>
#include <fuhgame/runtime/level_entity_query.hpp>

namespace fuhgame::runtime {

/// Lazily compose a view only if an objective actually requests a fact.
/// Both desktop Player and PlaySession use this adapter at the end of a
/// consistent fixed tick. Never retain the returned reader across ticks.
inline FactReader nativeWorldFactReader(const project::NativeModuleRun& modules,
    const entity::Registry& registry, const GameLogic& logic, const project::LevelInstance& level,
    const std::string& activeLevel, const std::set<std::string>& knownLevels, const project::Manifest& manifest, const NpcAgents* npcs = nullptr,
    const NarrativeFacts* narrative = nullptr) {
    return [&modules, &registry, &logic, &level, &manifest, activeLevel, knownLevels, npcs, narrative,
            cache = std::optional<WorldQueries>{}, attempted = false](const FactAddress& address) mutable {
        if (!attempted) {
            attempted = true;
            auto levels = knownLevels;
            levels.insert(activeLevel); // legacy SDK callers may only know the active ID
            std::string error;
            const auto resolver = levelEntityResolver(registry, level, activeLevel, levels, error);
            WorldQueries candidate;
            if (resolver && buildWorldQueries(modules, registry, logic, *resolver, activeLevel, levels, manifest, candidate, error, npcs, narrative))
                cache = std::move(candidate);
        }
        return cache ? cache->read(address) : FactResult::missing(FactStatus::ProviderError);
    };
}

/// Build a transient probe for a single host tick. The active native module
/// run, level registry and logic must outlive the call to fixedTick; never
/// retain this probe across a level change. Reads the existing owners, does
/// not copy world facts or offer any mutation method.
inline QuestHost::ObjectiveProbe nativeQuestObjectiveProbe(const project::NativeModuleRun& modules,
                                                           const entity::Registry& registry,
                                                           const GameLogic& logic, FactReader facts = {}) {
    if (!modules.hasQuestObjectiveReaders()) return {};
    return [&modules, &registry, &logic, facts = std::move(facts)](const QuestInstance& instance, const project::QuestNode& node,
                                         std::optional<bool>& result, std::string& error) {
        return modules.questObjective({registry, node, instance.id, instance.activation,
            instance.parameters, instance.locals,
            [&logic](const std::string& name) { return logic.value(name); },
            [&logic](const std::string& item) { return logic.itemCount(item); },
            [&facts](const FactAddress& address) { return facts ? facts(address) : FactResult::missing(FactStatus::Unavailable); }}, result, error);
    };
}

/// Shared end-of-tick adapter for both hosts. One transient provider view is
/// reused by the observer and objective readers, without retaining world owners.
inline bool nativeQuestFixedTick(QuestHost& host, bool worldContinues,
    const project::NativeModuleRun& modules, const entity::Registry& registry, const GameLogic& logic,
    const project::LevelInstance& level, const std::string& activeLevel,
    const std::set<std::string>& knownLevels, const project::Manifest& manifest,
    const NpcAgents* npcs, std::string& error) {
    if (!worldContinues) return host.fixedWorldTick(false, error, {});
    FactReader facts;
    if (host.hasFactDependencies() || (host.enabled() && modules.hasQuestObjectiveReaders()))
        facts = nativeWorldFactReader(modules, registry, logic, level, activeLevel, knownLevels, manifest, npcs, &host.narrativeFacts());
    QuestHost::ObservedObjectiveProbe probe;
    if (host.enabled() && modules.hasQuestObjectiveReaders()) {
        probe = [&](const QuestInstance& instance, const project::QuestNode& node,
                    const std::vector<WorldFactChange>& changes, std::optional<bool>& result, std::string& reason) {
            return modules.questObjective({registry, node, instance.id, instance.activation,
                instance.parameters, instance.locals,
                [&logic](const std::string& name) { return logic.value(name); },
                [&logic](const std::string& item) { return logic.itemCount(item); },
                [&facts](const FactAddress& address) { return facts ? facts(address) : FactResult::missing(FactStatus::Unavailable); },
                &changes}, result, reason);
        };
    }
    return host.fixedWorldTick(true, error, facts, probe);
}

} // namespace fuhgame::runtime

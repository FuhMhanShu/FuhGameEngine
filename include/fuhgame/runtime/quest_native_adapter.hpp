#pragma once

/// @file quest_native_adapter.hpp
/// @brief Shared read-only bridge from existing gameplay owners to native quest objectives.

#include <fuhgame/project/native_modules.hpp>
#include <fuhgame/runtime/game_logic.hpp>
#include <fuhgame/runtime/quest_action_host.hpp>
#include <fuhgame/runtime/quest_host.hpp>
#include <fuhgame/runtime/native_world_query.hpp>
#include <fuhgame/runtime/level_entity_query.hpp>

#include <memory>

namespace fuhgame::runtime {

/// Lazily compose a view only if an objective actually requests a fact.
/// Both desktop Player and PlaySession use this adapter at the end of a
/// consistent fixed tick. Never retain the returned reader across ticks.
inline FactReader nativeWorldFactReader(const project::NativeModuleRun& modules,
    const entity::Registry& registry, const GameLogic& logic, const project::LevelInstance& level,
    const std::string& activeLevel, const std::set<std::string>& knownLevels, const project::Manifest& manifest, const NpcAgents* npcs = nullptr,
    const NarrativeFacts* narrative = nullptr, ConditionTypeLookup* typeLookup = nullptr) {
    // All copies of the reader and schema lookup share one lazy, tick-local view.
    struct QueryCache { std::optional<WorldQueries> view; bool attempted = false; };
    const auto cache = std::make_shared<QueryCache>();
    const auto resolve = [&modules, &registry, &logic, &level, &manifest, activeLevel, knownLevels, npcs, narrative,
                          cache]() -> const WorldQueries* {
        if (!cache->attempted) {
            cache->attempted = true;
            auto levels = knownLevels;
            levels.insert(activeLevel);
            std::string error;
            const auto resolver = levelEntityResolver(registry, level, activeLevel, levels, error);
            WorldQueries candidate;
            if (resolver && buildWorldQueries(modules, registry, logic, *resolver, activeLevel, levels, manifest, candidate, error, npcs, narrative))
                cache->view = std::move(candidate);
        }
        return cache->view ? &*cache->view : nullptr;
    };
    if (typeLookup) *typeLookup = [resolve](const FactAddress& address) -> std::optional<project::QuestValueKind> {
        const auto* view = resolve();
        const auto* descriptor = view ? view->describe(address) : nullptr;
        return descriptor ? std::optional<project::QuestValueKind>{descriptor->type} : std::nullopt;
    };
    return [resolve](const FactAddress& address) {
        const auto* view = resolve();
        return view ? view->read(address) : FactResult::missing(FactStatus::ProviderError);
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
    const NpcAgents* npcs, std::string& error, const QuestTickLink& link = {}) {
    if (!collectQuestEvents(host, link.registry, link.input, activeLevel, error)) return false;
    if (worldContinues && !host.enterLevel(activeLevel, error)) return false;
    if (!worldContinues) return host.fixedWorldTick(false, error, {});
    FactReader facts;
    ConditionTypeLookup types;
    if (host.hasFactDependencies() || (host.enabled() && modules.hasQuestObjectiveReaders()))
        facts = nativeWorldFactReader(modules, registry, logic, level, activeLevel, knownLevels, manifest, npcs, &host.narrativeFacts(), &types);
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
    if (link.actions) link.actions->begin({link.registry, link.logic, activeLevel, link.objects, link.anchor});
    const bool stepped = host.fixedWorldTick(true, error, facts, probe, types, link.seconds);
    if (link.actions) {
        auto requests = link.actions->end();
        if (stepped && link.requests) *link.requests = std::move(requests);
    }
    if (stepped && link.registry && host.enabled() && modules.active()) { // for screens of the modules
        bool shown = false;
        link.registry->each<QuestView>([&](entity::Entity, QuestView&) { shown = true; });
        if (!shown) link.registry->emplace<QuestView>(link.registry->create(), QuestView{&host.runtime()});
    }
    return stepped;
}

} // namespace fuhgame::runtime

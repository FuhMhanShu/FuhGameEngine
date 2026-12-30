#pragma once

/// @file native_world_query.hpp
/// @brief Compose typed, read-only providers for one activated host level.

#include <fuhgame/project/native_modules.hpp>
#include <fuhgame/runtime/entity_world_query.hpp>
#include <fuhgame/runtime/legacy_world_query.hpp>

namespace fuhgame::runtime {

class NpcAgents;
class NarrativeFacts;

/// Atomic, level-local composition of legacy, ECS and manifest-selected
/// native providers. No reads at registration. The resolver, registry and
/// logic must represent the same materialization. Views borrow modules, registry and
/// logic and optional NPC owner; dispose them before owner teardown. Output unchanged on failure.
bool buildWorldQueries(const project::NativeModuleRun& modules, const entity::Registry& registry,
    const GameLogic& logic, const EntityFactResolver& resolver, const std::string& activeLevel,
    const std::set<std::string>& knownLevels, const project::Manifest& manifest,
    WorldQueries& output, std::string& error, const NpcAgents* npcs = nullptr, const NarrativeFacts* narrative = nullptr);

} // namespace fuhgame::runtime

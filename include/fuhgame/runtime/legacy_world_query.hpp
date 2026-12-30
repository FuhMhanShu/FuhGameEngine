#pragma once

/// @file legacy_world_query.hpp
/// @brief Query adapter for existing GameLogic/GameState owners (QE-03A).

#include <fuhgame/runtime/game_logic.hpp>
#include <fuhgame/runtime/world_query.hpp>

namespace fuhgame::runtime {

/// Register legacy.variable, legacy.item, legacy.timer-running and
/// legacy.timer-remaining. Variables/timers have Game and Level scopes;
/// inventory is Game only. The caller supplies authoritative project level
/// IDs and the active level, and must rebuild/destroy the registry before
/// the referenced logic is destroyed or a level is replaced. No state copies,
/// no changes to legacy rule semantics. Registration is atomic on failure.
bool addLegacyWorldQueries(WorldQueries& queries, const GameLogic& logic,
                           const std::string& activeLevel, const std::set<std::string>& knownLevels,
                           std::string& error);

} // namespace fuhgame::runtime

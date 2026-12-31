#pragma once

/// @file action_legacy_adapter.hpp
/// @brief Strict generic actions over the existing GameLogic state owner.
#include <fuhgame/runtime/action.hpp>
#include <fuhgame/runtime/game_logic.hpp>

namespace fuhgame::runtime {

/// Borrow current materialized logic and exact level ID for one dispatch.
/// Return an empty context during travel. No old level pointer is retained.
struct ActiveLegacyLogicContext {
    GameLogic* logic = nullptr;
    std::string levelId;
};
using ActiveLegacyLogic = std::function<ActiveLegacyLogicContext()>;

/// Add state actions using the same schema metadata as the module catalog.
/// A missing resolver/context rejects rather than mutating stale state.
/// Transactional registration, no resolver invocation or writes.
bool addLegacyStateActions(ActionRegistry& registry, const ActiveLegacyLogic& active, std::string& error);

} // namespace fuhgame::runtime

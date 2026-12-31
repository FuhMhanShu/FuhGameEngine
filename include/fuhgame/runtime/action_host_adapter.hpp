#pragma once

/// @file action_host_adapter.hpp
/// @brief Validated commands into the existing, host-owned LogicRequests batch.
#include <fuhgame/runtime/action.hpp>
#include <fuhgame/runtime/game_logic.hpp>

namespace fuhgame::runtime {

/// Finite inclusive bounds of a currently usable servo, supplied by the host.
struct HostServoBounds {
    double minimum = 0, maximum = 0;
};

/// Borrowed only for one synchronous invocation. The host exposes this context
/// after GameLogic::step and before consuming requests, never while paused,
/// travelling or unloading. Anchors and servos describe the materialized level.
struct HostActionContext {
    LogicRequests* requests = nullptr;
    const GameLogic* logic = nullptr;
    const project::GameProject* project = nullptr;
    std::string levelId;
    const std::set<std::string>* anchors = nullptr;
    const std::map<std::string, HostServoBounds>* servos = nullptr;
};
using ActiveHostRequests = std::function<HostActionContext()>;
inline constexpr std::size_t maxHostRequestsPerTick = 256;

/// Register built-in host request actions transactionally. Applied means the
/// request was accepted into the existing tick batch, not that I/O completed.
/// No additional queue, filesystem access or gameplay mutation is introduced.
bool addHostRequestActions(ActionRegistry& registry, const project::Manifest& manifest,
                           const ActiveHostRequests& active, std::string& error);

} // namespace fuhgame::runtime

#include <fuhgame/runtime/action_legacy_adapter.hpp>

namespace fuhgame::runtime {
namespace {
ActionResult applyLegacy(const ActiveLegacyLogic& active, const project::LegacyStateActionDescriptor& descriptor,
                         const project::ActionArguments& arguments) {
    if (!active) return {ActionOutcome::Rejected, "No legacy logic resolver"};
    const auto context = active();
    if (!context.logic) return {ActionOutcome::Rejected, "No materialized active legacy logic"};
    project::LogicAction command;
    command.kind = descriptor.kind;
    command.target = arguments.at("id").str;
    if (const auto value = arguments.find("value"); value != arguments.end()) command.value = value->second.number;
    if (command.kind != "item_give" && command.kind != "item_take") {
        // A local ID cannot masquerade as a game-wide prefixed name.
        if (project::isGameScoped(command.target))
            return {ActionOutcome::Rejected, "Use an unprefixed declaration ID"};
        const auto& scope = arguments.at("scope").str;
        const auto& level = arguments.at("level").str;
        if (scope == "game" && level.empty()) command.target = project::gameScopePrefix + command.target;
        else if (scope != "level" || level.empty() || level != context.levelId)
            return {ActionOutcome::Rejected, "Legacy action scope does not match the active level"};
    }
    std::string error;
    if (!context.logic->applyStateAction(command, error)) return {ActionOutcome::Rejected, std::move(error)};
    return {ActionOutcome::Applied, {}};
}
} // namespace

bool addLegacyStateActions(ActionRegistry& registry, const ActiveLegacyLogic& active, std::string& error) {
    auto candidate = registry;
    for (const auto& descriptor : project::legacyStateActionDescriptors()) {
        if (!candidate.add(descriptor.action, [active, descriptor](const project::ActionArguments& arguments) {
            return applyLegacy(active, descriptor, arguments);
        }, error)) return false;
    }
    registry = std::move(candidate);
    error.clear();
    return true;
}
} // namespace fuhgame::runtime

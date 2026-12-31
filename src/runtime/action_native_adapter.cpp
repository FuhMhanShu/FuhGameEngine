#include <fuhgame/runtime/action_native_adapter.hpp>

namespace fuhgame::runtime {
namespace {
std::optional<FactScopeKind> stableScope(const std::string& token) {
    constexpr std::pair<const char*, FactScopeKind> scopes[] = {
        {"game", FactScopeKind::Game}, {"level", FactScopeKind::Level},
        {"region", FactScopeKind::Region}, {"faction", FactScopeKind::Faction},
        {"quest", FactScopeKind::Quest}, {"instance", FactScopeKind::Instance},
        {"entity", FactScopeKind::Entity}
    };
    for (const auto& [name, scope] : scopes)
        if (token == name) return scope;
    return std::nullopt;
}

ActionResult writeNarrative(NarrativeFacts& owner, const project::NarrativeActionDescriptor& descriptor,
                            const project::ActionArguments& arguments) {
    const auto scope = stableScope(arguments.at("scope").str);
    if (!scope) return {ActionOutcome::Rejected, "Unknown or unsupported narrative scope"};
    FactAddress address{"narrative", descriptor.query,
        {*scope, arguments.at("id").str, arguments.at("level").str, arguments.at("placement").str},
        arguments.at("subject").str};
    if (!project::narrativeFactKind(address))
        return {ActionOutcome::Rejected, "Invalid narrative action address"};
    std::optional<fuhglgraphics::io::Json> value;
    if (descriptor.writesValue) value = arguments.at("value");
    std::string error;
    if (!owner.apply({{std::move(address), std::move(value)}}, error))
        return {ActionOutcome::Rejected, std::move(error)};
    return {ActionOutcome::Applied, {}};
}
} // namespace

bool addNarrativeActions(ActionRegistry& registry, NarrativeFacts& owner, std::string& error) {
    auto candidate = registry;
    for (const auto& descriptor : project::narrativeActionDescriptors()) {
        if (!candidate.add(descriptor.action, [&owner, descriptor](const project::ActionArguments& arguments) {
            return writeNarrative(owner, descriptor, arguments);
        }, error)) return false;
    }
    registry = std::move(candidate);
    error.clear();
    return true;
}

bool buildActionRegistry(const project::NativeModuleCatalog& modules, const project::Manifest& manifest,
                         NarrativeFacts& owner, const ActiveActionRegistry& activeRegistry,
                         ActionRegistry& output, std::string& error, const ActiveLegacyLogic& activeLogic,
                         const ActiveHostRequests& activeHost) {
    std::vector<project::NativeAction> selected;
    if (!modules.actions(manifest, selected, error)) return false;
    if (!selected.empty() && !activeRegistry) {
        error = "Selected native actions require an active registry resolver";
        return false;
    }
    ActionRegistry candidate;
    if (!addNarrativeActions(candidate, owner, error) || !addLegacyStateActions(candidate, activeLogic, error) ||
        !addHostRequestActions(candidate, manifest, activeHost, error)) return false;
    for (auto& action : selected) {
        if (!candidate.add(std::move(action.descriptor),
            [resolve = activeRegistry, callback = std::move(action.callback)](const project::ActionArguments& arguments) {
                auto* registry = resolve();
                if (!registry) return ActionResult{ActionOutcome::Rejected, "No materialized active registry"};
                return callback(*registry, arguments);
            }, error)) return false;
    }
    output = std::move(candidate);
    error.clear();
    return true;
}
} // namespace fuhgame::runtime

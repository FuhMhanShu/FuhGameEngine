#include <fuhgame/project/world_fact.hpp>
#include "document_validation.hpp"
#include <tuple>

namespace fuhgame::project {
namespace {
bool validScopeKind(FactScopeKind kind) noexcept {
    switch (kind) {
    case FactScopeKind::Game: case FactScopeKind::Level: case FactScopeKind::Region:
    case FactScopeKind::Faction: case FactScopeKind::Quest: case FactScopeKind::Instance:
    case FactScopeKind::Entity: case FactScopeKind::DynamicEntity: case FactScopeKind::SpawnedNpc: return true;
    }
    return false;
}
bool validValueKind(project::QuestValueKind kind) noexcept {
    switch (kind) {
    case project::QuestValueKind::Boolean: case project::QuestValueKind::Integer:
    case project::QuestValueKind::Number: case project::QuestValueKind::String:
    case project::QuestValueKind::AssetId: return true;
    }
    return false;
}
} // namespace

bool FactAddressLess::operator()(const FactAddress& left, const FactAddress& right) const noexcept {
    return std::tie(left.nameSpace, left.query, left.scope.kind, left.scope.id,
                    left.scope.level, left.scope.placement, left.scope.owner, left.subject) <
           std::tie(right.nameSpace, right.query, right.scope.kind, right.scope.id,
                    right.scope.level, right.scope.placement, right.scope.owner, right.subject);
}

bool validFactAddress(const FactAddress& address) noexcept {
    const auto& scope = address.scope;
    if (!detail::validId(address.nameSpace) || !detail::validId(address.query) || !detail::validId(address.subject) ||
        !validScopeKind(scope.kind)) return false;
    if (scope.kind == FactScopeKind::DynamicEntity)
        return detail::validId(scope.id) && detail::validId(scope.level) && scope.placement.empty() &&
               detail::validId(scope.owner) && scope.owner.size() > 7 && scope.owner.compare(0, 7, "native.") == 0;
    if (!scope.owner.empty()) return false;
    if (scope.kind == FactScopeKind::Game)
        return scope.id.empty() && scope.level.empty() && scope.placement.empty();
    if (!detail::validId(scope.id)) return false;
    if (scope.kind == FactScopeKind::SpawnedNpc)
        return detail::validId(scope.level) && scope.placement.empty();
    if (scope.kind == FactScopeKind::Entity)
        return detail::validId(scope.level) && detail::validId(scope.placement);
    return scope.level.empty() && scope.placement.empty();
}

std::optional<QuestValueKind> narrativeFactKind(const FactAddress& address) noexcept {
    if (address.nameSpace != "narrative" || !validFactAddress(address) ||
        address.scope.kind == FactScopeKind::DynamicEntity || address.scope.kind == FactScopeKind::SpawnedNpc)
        return std::nullopt;
    if (address.query == "boolean") return QuestValueKind::Boolean;
    if (address.query == "integer") return QuestValueKind::Integer;
    if (address.query == "number") return QuestValueKind::Number;
    if (address.query == "string") return QuestValueKind::String;
    if (address.query == "asset") return QuestValueKind::AssetId;
    return std::nullopt;
}

bool validNarrativeFactDefinition(const NarrativeFactDefinition& definition, const std::set<std::string>* assetIds) {
    const auto kind = narrativeFactKind(definition.address);
    if (!kind || (definition.initial && !validQuestValue(*definition.initial, *kind, assetIds))) return false;
    // Reject inactive heap-backed fields in hand-built schema Json values.
    // The catalog retains declarations, so scalar metadata must stay bounded.
    return !definition.initial || (definition.initial->arr.empty() && definition.initial->obj.empty() &&
           (definition.initial->isString() || definition.initial->str.empty()));
}

bool validFactDescriptor(const FactDescriptor& descriptor) noexcept {
    return detail::validId(descriptor.nameSpace) && detail::validId(descriptor.query) &&
           validScopeKind(descriptor.scope) && validValueKind(descriptor.type);
}
} // namespace fuhgame::project

#include <fuhgame/project/world_fact.hpp>
#include "document_validation.hpp"

namespace fuhgame::project {
namespace {
bool validScopeKind(FactScopeKind kind) noexcept {
    switch (kind) {
    case FactScopeKind::Game: case FactScopeKind::Level: case FactScopeKind::Region:
    case FactScopeKind::Faction: case FactScopeKind::Quest: case FactScopeKind::Instance:
    case FactScopeKind::Entity: return true;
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

bool validFactAddress(const FactAddress& address) noexcept {
    const auto& scope = address.scope;
    if (!detail::validId(address.nameSpace) || !detail::validId(address.query) || !detail::validId(address.subject) ||
        !validScopeKind(scope.kind)) return false;
    if (scope.kind == FactScopeKind::Game)
        return scope.id.empty() && scope.level.empty() && scope.placement.empty();
    if (!detail::validId(scope.id)) return false;
    if (scope.kind == FactScopeKind::Entity)
        return detail::validId(scope.level) && detail::validId(scope.placement);
    return scope.level.empty() && scope.placement.empty();
}

bool validFactDescriptor(const FactDescriptor& descriptor) noexcept {
    return detail::validId(descriptor.nameSpace) && detail::validId(descriptor.query) &&
           validScopeKind(descriptor.scope) && validValueKind(descriptor.type);
}
} // namespace fuhgame::project

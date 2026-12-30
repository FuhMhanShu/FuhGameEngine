#include <fuhgame/runtime/entity_world_query.hpp>
#include "../project/document_validation.hpp"

#include <algorithm>

namespace fuhgame::runtime {

std::optional<EntityFactResolver> EntityFactResolver::create(const entity::Registry& registry, entity::Entity root,
    std::string activeLevel, std::set<std::string> knownLevels, PlacedEntityLookup lookup, std::string& error) {
    using project::detail::validId;
    if (!registry.alive(root) || !lookup || !validId(activeLevel) || !knownLevels.count(activeLevel) ||
        std::any_of(knownLevels.begin(), knownLevels.end(), [](const auto& id) { return !validId(id); })) {
        error = "Invalid entity query materialization or level catalog";
        return std::nullopt;
    }
    error.clear();
    return EntityFactResolver(registry, root, std::move(activeLevel), std::move(knownLevels), std::move(lookup));
}

EntityResolution EntityFactResolver::resolve(const FactScope& scope) const {
    if (scope.kind != FactScopeKind::Entity || !validFactAddress({"ecs", "exists", scope, "self"}))
        return {FactStatus::InvalidAddress, std::nullopt};
    if (!knownLevels_.count(scope.level)) return {FactStatus::Unknown, std::nullopt};
    if (scope.level != activeLevel_ || !registry_->alive(root_)) return {FactStatus::Unloaded, std::nullopt};
    try {
        const auto handle = lookup_(scope.placement, scope.id);
        if (!handle) return {FactStatus::Unknown, std::nullopt};
        // An invalid sentinel is a broken lookup, not proof of destruction.
        if (handle->index == entity::Entity::invalidIndex || handle->generation == 0)
            return {FactStatus::ProviderError, std::nullopt};
        if (!registry_->alive(*handle)) return {FactStatus::Destroyed, std::nullopt};
        return {FactStatus::Value, handle};
    } catch (...) {
        return {FactStatus::ProviderError, std::nullopt};
    }
}

bool EntityFactResolver::add(WorldQueries& queries, FactDescriptor descriptor, EntityFactReader reader,
                             std::string& error) const {
    if (descriptor.scope != FactScopeKind::Entity || !reader)
        return project::detail::fail(error, "Entity query requires an Entity descriptor and reader");
    return queries.add(std::move(descriptor), [resolver = *this, reader = std::move(reader)](const FactAddress& address) {
        const auto target = resolver.resolve(address.scope);
        if (!target.handle) return FactResult::missing(target.status);
        return reader(*resolver.registry_, *target.handle, address);
    }, error);
}

bool EntityFactResolver::addPresence(WorldQueries& queries, std::string& error) const {
    return add(queries, {"ecs", "exists", FactScopeKind::Entity, project::QuestValueKind::Boolean},
        [](const entity::Registry&, entity::Entity, const FactAddress& address) {
            if (address.subject != "self") return FactResult::missing();
            fuhglgraphics::io::Json result;
            result.type = fuhglgraphics::io::Json::Type::Bool;
            result.boolean = true;
            return FactResult::known(std::move(result));
        }, error);
}

} // namespace fuhgame::runtime

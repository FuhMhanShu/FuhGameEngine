#include <fuhgame/runtime/native_world_query.hpp>

#include <memory>

namespace fuhgame::runtime {

bool buildWorldQueries(const project::NativeModuleRun& modules, const entity::Registry& registry,
    const GameLogic& logic, const EntityFactResolver& resolver, const std::string& activeLevel,
    const std::set<std::string>& knownLevels, const project::Manifest& manifest,
    WorldQueries& output, std::string& error) {
    if (!resolver.matches(registry, activeLevel, knownLevels)) {
        error = "Entity resolver does not match the query materialization";
        return false;
    }
    std::set<std::string> assetIds;
    for (const auto& asset : manifest.assets) assetIds.insert(asset.id);
    WorldQueries candidate(std::move(assetIds));
    if (!addLegacyWorldQueries(candidate, logic, activeLevel, knownLevels, error) ||
        !resolver.addPresence(candidate, error)) return false;
    const auto levels = std::make_shared<const std::set<std::string>>(knownLevels);
    // The existing authored resolver also guards the materialization generation.
    // In particular a retired view must not resolve IDs in a replacement level.
    const auto resolveDynamic = [&modules, &registry, resolver, activeLevel, levels](const FactScope& scope) {
        using Resolution = project::NativeDynamicEntityResolution;
        if (!levels->count(scope.level)) return Resolution{FactStatus::Unknown, std::nullopt};
        if (scope.level != activeLevel || !resolver.matches(registry, activeLevel, *levels))
            return Resolution{FactStatus::Unloaded, std::nullopt};
        return modules.resolveDynamicEntity(registry, scope);
    };
    if (!candidate.add({"ecs", "exists", FactScopeKind::DynamicEntity, project::QuestValueKind::Boolean},
        [resolveDynamic](const FactAddress& address) {
            if (address.subject != "self") return FactResult::missing();
            const auto target = resolveDynamic(address.scope);
            if (!target.handle) return FactResult::missing(target.status);
            fuhglgraphics::io::Json value;
            value.type = fuhglgraphics::io::Json::Type::Bool;
            value.boolean = true;
            return FactResult::known(std::move(value));
        }, error)) return false;
    for (const auto& query : modules.worldQueries()) {
        if (query.descriptor.scope == FactScopeKind::Entity) {
            if (!resolver.add(candidate, query.descriptor,
                [reader = query.reader](const entity::Registry& source, entity::Entity target, const FactAddress& address) {
                    return reader({source, address, target});
                }, error)) return false;
        } else if (query.descriptor.scope == FactScopeKind::DynamicEntity) {
            if (!candidate.add(query.descriptor,
                [reader = query.reader, owner = query.descriptor.nameSpace, &registry, resolveDynamic](const FactAddress& address) {
                    if (address.scope.owner != owner) return FactResult::missing();
                    const auto target = resolveDynamic(address.scope);
                    if (!target.handle) return FactResult::missing(target.status);
                    return reader({registry, address, target.handle});
                }, error)) return false;
        } else {
            if (!candidate.add(query.descriptor,
                [reader = query.reader, &registry, activeLevel, levels](const FactAddress& address) {
                    if (address.scope.kind == FactScopeKind::Level && address.scope.id != activeLevel)
                        return FactResult::missing(levels->count(address.scope.id) ? FactStatus::Unloaded : FactStatus::Unknown);
                    // Non-entity, non-level scopes belong to the module;
                    // no assumption about region/faction/quest identity.
                    return reader({registry, address, std::nullopt});
                }, error)) return false;
        }
    }
    output = std::move(candidate);
    return true;
}

} // namespace fuhgame::runtime

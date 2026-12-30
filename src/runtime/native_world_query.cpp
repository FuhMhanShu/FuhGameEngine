#include <fuhgame/runtime/native_world_query.hpp>
#include <fuhgame/runtime/npc_agents.hpp>
#include <fuhgame/runtime/narrative_facts.hpp>

#include <memory>

namespace fuhgame::runtime {

bool buildWorldQueries(const project::NativeModuleRun& modules, const entity::Registry& registry,
    const GameLogic& logic, const EntityFactResolver& resolver, const std::string& activeLevel,
    const std::set<std::string>& knownLevels, const project::Manifest& manifest,
    WorldQueries& output, std::string& error, const NpcAgents* npcs, const NarrativeFacts* narrative) {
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
    // NPC agents are host-owned navigation objects, not ECS entities.
    // The discover-by-name query is only for obtaining an incarnation ID.
    // Every subsequent query addresses that exact incarnation.
    const auto levelStatus = [&registry, resolver, activeLevel, levels](const std::string& level) {
        if (!levels->count(level)) return FactStatus::Unknown;
        if (level != activeLevel || !resolver.matches(registry, activeLevel, *levels)) return FactStatus::Unloaded;
        return FactStatus::Value;
    };
    if (!candidate.add({"npc", "incarnation", FactScopeKind::Level, project::QuestValueKind::String},
        [npcs, levelStatus](const FactAddress& address) {
            const auto status = levelStatus(address.scope.id);
            if (status != FactStatus::Value) return FactResult::missing(status);
            if (!npcs) return FactResult::missing(FactStatus::Unavailable);
            auto identity = npcs->spawnIdentity(address.subject);
            if (identity.empty()) return FactResult::missing();
            fuhglgraphics::io::Json value;
            value.type = fuhglgraphics::io::Json::Type::String;
            value.str = std::move(identity);
            return FactResult::known(std::move(value));
        }, error)) return false;
    const auto addNpc = [&](const std::string& query, project::QuestValueKind type) {
        return candidate.add({"npc", query, FactScopeKind::SpawnedNpc, type},
            [npcs, levelStatus, query](const FactAddress& address) {
                if (address.subject != "self") return FactResult::missing();
                const auto status = levelStatus(address.scope.level);
                if (status != FactStatus::Value) return FactResult::missing(status);
                if (!npcs) return FactResult::missing(FactStatus::Unavailable);
                bool known = false;
                const auto* agent = npcs->spawnedAgent(address.scope.id, known);
                if (!agent) return FactResult::missing(known ? FactStatus::Destroyed : FactStatus::Unknown);
                fuhglgraphics::io::Json value;
                if (query == "health") {
                    value.type = fuhglgraphics::io::Json::Type::Number;
                    value.number = agent->health;
                } else {
                    value.type = fuhglgraphics::io::Json::Type::Bool;
                    value.boolean = query == "exists" || agent->defeated;
                }
                return FactResult::known(std::move(value));
            }, error);
    };
    if (!addNpc("exists", project::QuestValueKind::Boolean) ||
        !addNpc("defeated", project::QuestValueKind::Boolean) ||
        !addNpc("health", project::QuestValueKind::Number)) return false;
    if (narrative && !addNarrativeWorldQueries(candidate, *narrative, error)) return false;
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

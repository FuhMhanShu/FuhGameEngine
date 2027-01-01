#pragma once

// Read-only authoring discovery. No runtime owner or callback is invoked.
// Choices are typed provider templates or exact manifest-selected narrative
// addresses. They are hints, not proof that a subject exists in a live world.
#include <fuhgame/project/native_modules.hpp>

namespace fuhgame::editor::quest_authoring {
using fuhglgraphics::io::Json;
using namespace fuhgame::project;

inline Json text(const std::string& value) { Json out; out.type=Json::Type::String; out.str=value; return out; }
inline Json object() { Json out; out.type=Json::Type::Object; return out; }
inline const char* scopeToken(FactScopeKind scope) {
    switch (scope) {
    case FactScopeKind::Game: return "game";
    case FactScopeKind::Level: return "level";
    case FactScopeKind::Region: return "region";
    case FactScopeKind::Faction: return "faction";
    case FactScopeKind::Quest: return "quest";
    case FactScopeKind::Instance: return "instance";
    case FactScopeKind::Entity: return "entity";
    case FactScopeKind::DynamicEntity: return "dynamic-entity";
    case FactScopeKind::SpawnedNpc: return "spawned-npc";
    }
    return "";
}
inline const char* typeToken(QuestValueKind type) {
    switch (type) {
    case QuestValueKind::Boolean: return "boolean";
    case QuestValueKind::Integer: return "integer";
    case QuestValueKind::Number: return "number";
    case QuestValueKind::String: return "string";
    case QuestValueKind::AssetId: return "asset-id";
    }
    return "";
}
inline Json choice(const FactAddress& address, QuestValueKind type) {
    auto scope=object(); scope.obj={{"kind",text(scopeToken(address.scope.kind))},{"id",text(address.scope.id)},
        {"level",text(address.scope.level)},{"placement",text(address.scope.placement)},{"owner",text(address.scope.owner)}};
    auto fact=object(); fact.obj={{"namespace",text(address.nameSpace)},{"query",text(address.query)},
        {"scope",std::move(scope)},{"subject",text(address.subject)}};
    auto out=object();
    auto label=address.nameSpace+"."+address.query+" / "+scopeToken(address.scope.kind);
    for (const auto* part:{&address.scope.id,&address.scope.level,&address.scope.placement,&address.scope.owner,&address.subject})
        if (!part->empty()) label+=" / "+*part;
    out.obj={{"label",text(label)},{"type",text(typeToken(type))},{"address",std::move(fact)}};
    return out;
}

/// Compose a bounded choice list. Native metadata selection is transactional;
/// the static provider presets match the built-in read-only query contracts.
inline bool factChoices(const NativeModuleCatalog& modules,const Manifest& manifest,Json& output,std::string& error) {
    std::vector<FactDescriptor> descriptors;
    std::vector<NarrativeFactDefinition> narrative;
    if (!modules.worldQueryDescriptors(manifest,descriptors,error) ||
        !modules.narrativeFacts(manifest,narrative,error)) return false;
    Json candidate; candidate.type=Json::Type::Array;
    const auto preset=[&](const std::string& nameSpace,const std::string& query,FactScopeKind kind,QuestValueKind type,
                          const std::string& subject=std::string{},const std::string& owner=std::string{}) {
        candidate.arr.push_back(choice({nameSpace,query,{kind,{},{},{},owner},subject},type));
    };
    using S=FactScopeKind; using K=QuestValueKind;
    for (auto scope:{S::Game,S::Level}) {
        preset("legacy","variable",scope,K::Number);
        preset("legacy","timer-running",scope,K::Boolean);
        preset("legacy","timer-remaining",scope,K::Number);
    }
    preset("legacy","item",S::Game,K::Integer);
    preset("quest","active",S::Game,K::Boolean);
    for (const auto* query:{"started","completed","failed","cancelled"}) preset("quest",query,S::Game,K::Integer);
    preset("ecs","exists",S::Entity,K::Boolean,"self");
    preset("ecs","exists",S::DynamicEntity,K::Boolean,"self");
    preset("npc","incarnation",S::Level,K::String);
    preset("npc","exists",S::SpawnedNpc,K::Boolean,"self");
    preset("npc","defeated",S::SpawnedNpc,K::Boolean,"self");
    preset("npc","health",S::SpawnedNpc,K::Number,"self");
    for (const auto& descriptor:descriptors)
        preset(descriptor.nameSpace,descriptor.query,descriptor.scope,descriptor.type,{},
               descriptor.scope==S::DynamicEntity?descriptor.nameSpace:std::string{});
    for (const auto& definition:narrative) {
        const auto kind=narrativeFactKind(definition.address);
        if (!kind) {error="Invalid narrative fact metadata";return false;}
        candidate.arr.push_back(choice(definition.address,*kind));
    }
    output=std::move(candidate); error.clear(); return true;
}
} // namespace fuhgame::editor::quest_authoring

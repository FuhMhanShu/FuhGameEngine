#include <fuhgame/runtime/entity_world_query.hpp>

#include <iostream>
#include <stdexcept>

using namespace fuhgame;
using namespace fuhgame::runtime;
using fuhglgraphics::io::Json;

namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << #condition << '\n'; ++failures; } } while (false)
struct Health { int value = 0; };
using Placements = std::map<std::string, std::map<std::string, entity::Entity>>;
FactAddress address(const std::string& level, const std::string& placement, const std::string& member) {
    return {"ecs", "exists", {FactScopeKind::Entity, member, level, placement}, "self"};
}
}

int main() {
    entity::Registry registry;
    const auto root = registry.create(), gate = registry.create(), otherGate = registry.create();
    CHECK(registry.emplace<Health>(gate, Health{30}));
    CHECK(registry.emplace<Health>(otherGate, Health{12}));
    Placements placements{{"gate-a", {{"root", gate}}}, {"gate-b", {{"root", otherGate}}}};
    unsigned lookups = 0, reads = 0;
    const auto lookup = [&](const std::string& placementId, const std::string& entityId) -> std::optional<entity::Entity> {
        ++lookups;
        const auto placement = placements.find(placementId);
        if (placement == placements.end()) return std::nullopt;
        const auto member = placement->second.find(entityId);
        if (member == placement->second.end()) return std::nullopt;
        return member->second;
    };
    const std::set<std::string> levels{"town", "forest"};
    std::string error;
    CHECK(!EntityFactResolver::create(registry, {}, "town", levels, lookup, error));
    CHECK(!EntityFactResolver::create(registry, root, "unknown", levels, lookup, error));
    CHECK(!EntityFactResolver::create(registry, root, "town", levels, {}, error));
    const auto resolver = EntityFactResolver::create(registry, root, "town", levels, lookup, error);
    if (!resolver) return 1;
    WorldQueries queries;
    CHECK(resolver->addPresence(queries, error));
    CHECK(!resolver->addPresence(queries, error)); // no replacement
    const auto readHealth = [&](const entity::Registry& source, entity::Entity target, const FactAddress&) {
        ++reads;
        const auto* health = source.get<Health>(target);
        if (!health) return FactResult::missing();
        Json value; value.type = Json::Type::Number; value.number = health->value;
        return FactResult::known(value);
    };
    CHECK(resolver->add(queries, {"sample", "health", FactScopeKind::Entity, project::QuestValueKind::Integer},
                        readHealth, error));
    CHECK(!resolver->add(queries, {"sample", "bad", FactScopeKind::Game, project::QuestValueKind::Integer},
                        readHealth, error));
    const auto gateAddress = address("town", "gate-a", "root");
    CHECK(queries.read(gateAddress).status == FactStatus::Value && queries.read(gateAddress).value.boolean);
    auto healthAddress = gateAddress; healthAddress.nameSpace = "sample"; healthAddress.query = "health";
    CHECK(queries.read(healthAddress).value.number == 30);
    registry.get<Health>(gate)->value = 7;
    CHECK(queries.read(healthAddress).value.number == 7); // live owner, not a copy
    auto another = healthAddress; another.scope.placement = "gate-b";
    CHECK(queries.read(another).value.number == 12);
    auto invalid = healthAddress; invalid.scope.id.clear();
    const auto before = lookups;
    CHECK(queries.read(invalid).status == FactStatus::InvalidAddress && lookups == before);
    CHECK(queries.read(address("forest", "gate-a", "root")).status == FactStatus::Unloaded);
    CHECK(queries.read(address("unknown", "gate-a", "root")).status == FactStatus::Unknown && lookups == before);
    CHECK(queries.read(address("town", "gate-a", "missing")).status == FactStatus::Unknown);
    CHECK(registry.remove<Health>(otherGate));
    CHECK(queries.read(another).status == FactStatus::Unknown);
    CHECK(queries.read(address("town", "gate-b", "root")).status == FactStatus::Value);

    // Registry reuses the sparse index, but old generation cannot resolve.
    CHECK(registry.destroy(gate));
    const auto replacement = registry.create();
    CHECK(replacement.index == gate.index && replacement != gate);
    CHECK(registry.emplace<Health>(replacement, Health{99}));
    const auto oldReads = reads;
    CHECK(queries.read(healthAddress).status == FactStatus::Destroyed && reads == oldReads);
    const auto destroyed = resolver->resolve(gateAddress.scope);
    CHECK(destroyed.status == FactStatus::Destroyed && !destroyed.handle);
    placements["gate-a"]["invalid"] = {};
    CHECK(queries.read(address("town", "gate-a", "invalid")).status == FactStatus::ProviderError);

    // Unloading the root retires the entire view, before the lookup can
    // touch stale map data. Reuse that root index in a new level.
    CHECK(registry.destroy(root));
    const auto nextRoot = registry.create();
    CHECK(nextRoot.index == root.index && nextRoot != root);
    placements["gate-a"]["root"] = replacement;
    const auto oldLookups = lookups;
    CHECK(queries.read(healthAddress).status == FactStatus::Unloaded && lookups == oldLookups);
    const auto next = EntityFactResolver::create(registry, nextRoot, "forest", levels, lookup, error);
    if (!next) return 1;
    WorldQueries nextQueries;
    CHECK(next->addPresence(nextQueries, error));
    CHECK(next->add(nextQueries, {"sample", "health", FactScopeKind::Entity, project::QuestValueKind::Integer}, readHealth, error));
    CHECK(nextQueries.read(healthAddress).status == FactStatus::Unloaded);
    healthAddress.scope.level = "forest";
    CHECK(nextQueries.read(healthAddress).value.number == 99);
    CHECK(queries.read(healthAddress).status == FactStatus::Unloaded);
    // Lookup exceptions are failures, never Unknown or a false value.
    const auto broken = EntityFactResolver::create(registry, nextRoot, "forest", levels,
        [](const std::string&, const std::string&) -> std::optional<entity::Entity> { throw std::runtime_error("lookup"); }, error);
    if (!broken) return 1;
    WorldQueries brokenQueries;
    CHECK(broken->addPresence(brokenQueries, error));
    CHECK(brokenQueries.read(address("forest", "gate-a", "root")).status == FactStatus::ProviderError);
    return failures ? 1 : 0;
}

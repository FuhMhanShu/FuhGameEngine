#include <fuhgame/runtime/narrative_facts.hpp>
#include <fuhgame/runtime/world_fact_observer.hpp>
#include <fuhgame/runtime/quest_host.hpp>

#include <cmath>
#include <algorithm>
#include <stdexcept>
#include <iostream>
#include <limits>

using namespace fuhgame;
using namespace fuhgame::runtime;
using fuhglgraphics::io::Json;

namespace {
Json json(const char* source) {
    Json value;
    if (!fuhglgraphics::io::parseJson(source, value)) throw std::runtime_error("Invalid test JSON");
    return value;
}
}

int main() {
    std::string error;
#define CHECK(condition) do { if (!(condition)) { std::cerr << "FAIL " << __LINE__ << ": " << #condition << " (" << error << ")\n"; return 1; } } while (false)
    const FactAddress decision{"narrative", "boolean", {}, "agreement"};
    const FactAddress region{"narrative", "integer", {FactScopeKind::Region, "north", {}, {}}, "reputation"};
    const FactAddress faction{"narrative", "integer", {FactScopeKind::Faction, "north", {}, {}}, "reputation"};
    const FactAddress level{"narrative", "string", {FactScopeKind::Level, "town", {}, {}}, "outcome"};
    const FactAddress entity{"narrative", "number", {FactScopeKind::Entity, "person", "town", "gate"}, "trust"};
    const FactAddress asset{"narrative", "asset", {}, "memento"};
    const FactAddress instance{"narrative", "string", {FactScopeKind::Instance, "1", {}, {}}, "note"};
    const std::vector<project::NarrativeFactDefinition> schema{
        {decision, json("false")}, {region, json("0")}, {faction, json("2")}, {level, std::nullopt},
        {entity, json("1.5")}, {asset, json("\"letter\"")}, {instance, json("\"\"")}
    };
    NarrativeFacts owner;
    CHECK(owner.configure(schema, {"letter"}, error) && owner.size() == 7);
    CHECK(owner.read(decision).status == FactStatus::Value && !owner.read(decision).value.boolean);
    CHECK(owner.read(level).status == FactStatus::Unavailable);
    CHECK(owner.read(instance).status == FactStatus::Value && owner.read(instance).value.str.empty());
    auto unknown = decision; unknown.subject = "absent";
    CHECK(owner.read(unknown).status == FactStatus::Unknown);
    auto invalid = decision; invalid.scope.id = "wrong";
    CHECK(owner.read(invalid).status == FactStatus::InvalidAddress);
    auto wrongOwner = decision; wrongOwner.nameSpace = "legacy";
    CHECK(owner.read(wrongOwner).status == FactStatus::Unknown);
    auto malformedSchema = schema; malformedSchema.push_back(schema.front());
    CHECK(!owner.configure(malformedSchema, {"letter"}, error) && owner.size() == 7);
    CHECK(!owner.configure(schema, {}, error) && owner.read(asset).value.str == "letter");
    auto ephemeral = entity; ephemeral.scope = {FactScopeKind::SpawnedNpc, "spawn-1", "town", {}};
    CHECK(!owner.configure({{ephemeral, json("1")}}, {}, error));

    WorldQueries queries(std::set<std::string>{"letter"});
    CHECK(addNarrativeWorldQueries(queries, owner, error) && queries.descriptors().size() == 7);
    CHECK(queries.describe(region)->type == project::QuestValueKind::Integer);
    CHECK(queries.read(level).status == FactStatus::Unavailable && queries.read(unknown).status == FactStatus::Unknown);
    CHECK(!addNarrativeWorldQueries(queries, owner, error) && queries.descriptors().size() == 7);
    const auto checkpoint = fuhglgraphics::io::writeJson(owner.snapshot());
    CHECK(!owner.apply({{decision, json("true")}, {region, json("0.5")}}, error));
    CHECK(!owner.apply({{region, json("1")}, {region, json("2")}}, error));
    CHECK(!owner.apply({{asset, json("\"missing\"")}}, error));
    CHECK(!owner.apply({{unknown, json("true")}}, error));
    CHECK(!owner.apply({{decision, json("0")}}, error));
    auto infinity = json("0"); infinity.number = std::numeric_limits<double>::infinity();
    CHECK(!owner.apply({{entity, infinity}}, error));
    CHECK(!owner.apply({{region, json("9007199254740992")}}, error));
    CHECK(fuhglgraphics::io::writeJson(owner.snapshot()) == checkpoint);

    WorldFactObserver observer;
    CHECK(observer.setDependencies({decision, region, level}, error));
    std::vector<WorldFactChange> changes;
    const FactReader reader = [&](const auto& address) { return queries.read(address); };
    CHECK(observer.sample(1, reader, changes, error) && changes.empty());
    auto poisoned = json("true"); poisoned.arr.push_back(json("123"));
    CHECK(owner.apply({{decision, poisoned}, {region, json("5")}, {level, json("\"allied\"")}}, error));
    CHECK(queries.read(decision).value.arr.empty() && queries.read(faction).value.number == 2);
    CHECK(observer.sample(2, reader, changes, error) && changes.size() == 3);
    CHECK(changes.front().address.subject == "agreement" && changes.front().previous.value.boolean == false);
    CHECK(owner.apply({{level, std::nullopt}}, error));
    CHECK(observer.sample(3, reader, changes, error) && changes.size() == 1 &&
          changes.front().current.status == FactStatus::Unavailable);

    const auto snapshot = owner.snapshot();
    NarrativeFacts restored;
    auto reverse = schema; std::reverse(reverse.begin(), reverse.end());
    CHECK(restored.configure(reverse, {"letter"}, error) && restored.restore(snapshot, error));
    CHECK(fuhglgraphics::io::writeJson(restored.snapshot()) == fuhglgraphics::io::writeJson(snapshot));
    auto bad = snapshot; bad.obj["formatVersion"] = json("2");
    CHECK(!restored.restore(bad, error));
    bad = snapshot; bad.obj["facts"].arr.pop_back();
    CHECK(!restored.restore(bad, error));
    bad = snapshot; bad.obj["facts"].arr.back() = bad.obj["facts"].arr.front();
    CHECK(!restored.restore(bad, error));
    bad = snapshot; bad.obj["facts"].arr.front().obj["value"] = json("[]");
    CHECK(!restored.restore(bad, error));
    CHECK(fuhglgraphics::io::writeJson(restored.snapshot()) == fuhglgraphics::io::writeJson(snapshot));
    restored.resetRun();
    CHECK(fuhglgraphics::io::writeJson(restored.snapshot()) == checkpoint);

    // Independent runs and an atomic host schema configuration.
    QuestHost host;
    project::Manifest manifest;
    project::AssetReference letter; letter.id = "letter"; manifest.assets.push_back(letter);
    CHECK(host.configure({}, manifest, error, {}, schema));
    CHECK(host.applyNarrativeFacts({{decision, json("true")}}, error));
    CHECK(!host.configure({}, manifest, error, {}, malformedSchema) &&
          host.narrativeFacts().read(decision).value.boolean);
    CHECK(host.setFactDependencies("sdk", {decision}, error));
    const FactReader hostReader = [&](const auto& address) { return host.narrativeFacts().read(address); };
    CHECK(host.fixedWorldTick(true, error, hostReader) && host.worldTick() == 1);
    CHECK(host.restoreNarrativeFacts(snapshot, error) && host.worldTick() == 0 && host.factChanges().empty());
    CHECK(host.fixedWorldTick(true, error, hostReader) && host.factChanges().empty());
    host.resetRun();
    CHECK(!host.narrativeFacts().read(decision).value.boolean && owner.read(decision).value.boolean);

    // All supported lanes and scopes fit the reservation without consuming
    // any of the pre-existing native or legacy provider budget.
    std::vector<project::NarrativeFactDefinition> allLanes;
    for (const auto* query : {"boolean", "integer", "number", "string", "asset"}) {
        for (const auto& scope : {FactScope{FactScopeKind::Game, {}, {}, {}},
            FactScope{FactScopeKind::Level, "town", {}, {}}, FactScope{FactScopeKind::Region, "north", {}, {}},
            FactScope{FactScopeKind::Faction, "north", {}, {}}, FactScope{FactScopeKind::Quest, "story", {}, {}},
            FactScope{FactScopeKind::Instance, "1", {}, {}}, FactScope{FactScopeKind::Entity, "person", "town", "gate"}})
            allLanes.push_back({{"narrative", query, scope, "fact"}, std::nullopt});
    }
    NarrativeFacts lanes;
    CHECK(lanes.configure(allLanes, {}, error) && lanes.descriptors().size() == project::maxNarrativeWorldQueries);
    WorldQueries full;
    for (std::size_t n = 0; n < WorldQueries::maxProviders - project::maxNarrativeWorldQueries; ++n)
        CHECK(full.add({"test", "q-" + std::to_string(n), FactScopeKind::Game, project::QuestValueKind::Boolean},
            [](const auto&) { return FactResult::missing(); }, error));
    CHECK(addNarrativeWorldQueries(full, lanes, error) && full.descriptors().size() == WorldQueries::maxProviders);

    // Capacity boundary: no silent partial schema or write publication.
    std::vector<project::NarrativeFactDefinition> many;
    for (std::size_t i = 0; i < project::maxNarrativeFacts; ++i) {
        auto address = decision; address.subject = "fact-" + std::to_string(i);
        many.push_back({address, std::nullopt});
    }
    NarrativeFacts bounded;
    CHECK(bounded.configure(many, {}, error) && bounded.size() == project::maxNarrativeFacts);
    many.push_back({decision, json("false")});
    CHECK(!bounded.configure(many, {}, error) && bounded.size() == project::maxNarrativeFacts);
    std::vector<NarrativeFactWrite> writes;
    for (std::size_t i = 0; i <= NarrativeFacts::maxWrites; ++i) writes.push_back({many[i].address, json("true")});
    CHECK(!bounded.apply(writes, error) && bounded.read(many.front().address).status == FactStatus::Unavailable);
    std::cout << "Narrative fact store: schema, scope, atomic writes, snapshots, observation and run lifetime OK\n";
    return 0;
}

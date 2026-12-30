#include <fuhgame/runtime/legacy_world_query.hpp>

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace fuhgame;
using namespace fuhgame::runtime;
using fuhglgraphics::io::Json;
using project::QuestValueKind;

namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << #condition << '\n'; ++failures; } } while (false)
Json number(double n) { Json out; out.type = Json::Type::Number; out.number = n; return out; }
Json boolean(bool b) { Json out; out.type = Json::Type::Bool; out.boolean = b; return out; }
Json string(const std::string& value) { Json out; out.type = Json::Type::String; out.str = value; return out; }
FactAddress game(const std::string& ns, const std::string& query, const std::string& subject) {
    return {ns, query, {}, subject};
}
FactAddress level(const std::string& query, const std::string& id, const std::string& subject) {
    return {"legacy", query, {FactScopeKind::Level, id, {}, {}}, subject};
}

void providerContract() {
    std::string error;
    WorldQueries first, second;
    const FactDescriptor descriptor{"sample", "flag", FactScopeKind::Game, QuestValueKind::Boolean};
    const auto address = game("sample", "flag", "door");
    unsigned firstCalls = 0;
    CHECK(first.add(descriptor, [&](const auto&) { ++firstCalls; return FactResult::known(boolean(false)); }, error));
    CHECK(second.add(descriptor, [](const auto&) { return FactResult::known(boolean(true)); }, error));
    CHECK(first.read(address).status == FactStatus::Value);
    CHECK(!first.read(address).value.boolean && second.read(address).value.boolean);
    CHECK(!first.add(descriptor, [](const auto&) { return FactResult::known(boolean(true)); }, error));
    CHECK(first.descriptors().size() == 1 && first.describe(address)->type == QuestValueKind::Boolean);
    const auto before = firstCalls;
    auto invalid = address; invalid.scope.id = "wrong";
    CHECK(first.read(invalid).status == FactStatus::InvalidAddress && firstCalls == before);
    invalid = address; invalid.subject = "../escaped";
    CHECK(first.read(invalid).status == FactStatus::InvalidAddress);
    CHECK(first.read(game("sample", "unknown", "door")).status == FactStatus::Unknown);
    CHECK(first.add({"sample", "flag", FactScopeKind::Instance, QuestValueKind::Boolean},
        [](const FactAddress& request) { return FactResult::known(boolean(request.scope.id == "9007199254740993")); }, error));
    const FactAddress instance{"sample", "flag", {FactScopeKind::Instance, "9007199254740993", {}, {}}, "door"};
    CHECK(first.read(instance).status == FactStatus::Value && first.read(instance).value.boolean);
    CHECK(first.read(address).status == FactStatus::Value && !first.read(address).value.boolean);
    CHECK(!first.add({"sample", "bad", FactScopeKind::Game, static_cast<QuestValueKind>(99)},
                     [](const auto&) { return FactResult::missing(); }, error));
    CHECK(!first.add({"sample", "empty", FactScopeKind::Game, QuestValueKind::String}, {}, error));

    // The full stable entity tuple is visible to the owner; absence states
    // survive unchanged and a reused entity name on another level is distinct.
    CHECK(first.add({"sample", "health", FactScopeKind::Entity, QuestValueKind::Integer},
        [](const FactAddress& request) {
            if (request.scope.level == "unloaded") return FactResult::missing(FactStatus::Unloaded);
            if (request.scope.placement == "destroyed") return FactResult::missing(FactStatus::Destroyed);
            if (request.scope.id == "missing") return FactResult::missing();
            return FactResult::known(number(0));
        }, error));
    FactAddress entity{"sample", "health", {FactScopeKind::Entity, "guard", "town", "gate"}, "current"};
    CHECK(first.read(entity).status == FactStatus::Value && first.read(entity).value.number == 0);
    entity.scope.level = "unloaded"; CHECK(first.read(entity).status == FactStatus::Unloaded);
    entity.scope.level = "town"; entity.scope.placement = "destroyed";
    CHECK(first.read(entity).status == FactStatus::Destroyed);
    entity.scope.placement = "gate"; entity.scope.id = "missing";
    CHECK(first.read(entity).status == FactStatus::Unknown);
    entity.scope.placement.clear(); CHECK(first.read(entity).status == FactStatus::InvalidAddress);
    CHECK(first.add({"sample", "invalid-type", FactScopeKind::Game, QuestValueKind::Integer},
        [](const auto&) { return FactResult::known(number(1.5)); }, error));
    CHECK(first.read(game("sample", "invalid-type", "x")).status == FactStatus::ProviderError);
    CHECK(first.add({"sample", "nan", FactScopeKind::Game, QuestValueKind::Number},
        [](const auto&) { return FactResult::known(number(std::numeric_limits<double>::quiet_NaN())); }, error));
    CHECK(first.read(game("sample", "nan", "x")).status == FactStatus::ProviderError);
    CHECK(first.add({"sample", "exception", FactScopeKind::Game, QuestValueKind::String},
        [](const auto&) -> FactResult { throw std::runtime_error("provider failed"); }, error));
    CHECK(first.read(game("sample", "exception", "x")).status == FactStatus::ProviderError);
    CHECK(first.add({"sample", "stale", FactScopeKind::Game, QuestValueKind::Boolean},
        [](const auto&) { return FactResult{FactStatus::Unavailable, boolean(true)}; }, error));
    const auto stale = first.read(game("sample", "stale", "x"));
    CHECK(stale.status == FactStatus::ProviderError && stale.value.isNull());
    CHECK(first.add({"sample", "unavailable", FactScopeKind::Game, QuestValueKind::Boolean},
        [](const auto&) { return FactResult::missing(FactStatus::Unavailable); }, error));
    CHECK(first.read(game("sample", "unavailable", "x")).status == FactStatus::Unavailable);

    WorldQueries assets(std::set<std::string>{"prefab-1"});
    const FactDescriptor assetDescriptor{"sample", "asset", FactScopeKind::Game, QuestValueKind::AssetId};
    const auto assetReader = [](const FactAddress& request) { return FactResult::known(string(request.subject)); };
    CHECK(assets.add(assetDescriptor, assetReader, error));
    CHECK(first.add(assetDescriptor, assetReader, error));
    CHECK(assets.read(game("sample", "asset", "prefab-1")).status == FactStatus::Value);
    CHECK(assets.read(game("sample", "asset", "missing")).status == FactStatus::ProviderError);
    CHECK(first.read(game("sample", "asset", "prefab-1")).status == FactStatus::ProviderError);
    WorldQueries bounded;
    for (std::size_t n = 0; n < WorldQueries::maxProviders; ++n)
        CHECK(bounded.add({"sample", "query-"+std::to_string(n), FactScopeKind::Game, QuestValueKind::String},
            [](const auto&) { return FactResult::missing(); }, error));
    CHECK(!bounded.add({"sample", "overflow", FactScopeKind::Game, QuestValueKind::String},
        [](const auto&) { return FactResult::missing(); }, error));
    CHECK(bounded.descriptors().size() == WorldQueries::maxProviders);
}

void legacyContract() {
    project::GameDefinition definition;
    project::LogicVariable gameVariable; gameVariable.id = "health"; gameVariable.initial = 50;
    definition.logic.variables.push_back(gameVariable);
    project::GameItem item; item.id = "key"; item.initial = 0; definition.items.push_back(item);
    project::LogicTimer timer; timer.id = "clock"; timer.seconds = 5; timer.autostart = true;
    definition.logic.timers.push_back(timer);
    project::LevelLogic local;
    project::LogicVariable localVariable; localVariable.id = "health"; localVariable.initial = 10;
    local.variables.push_back(localVariable);
    project::LogicTimer stopped; stopped.id = "clock"; stopped.seconds = 2;
    local.timers.push_back(stopped);
    GameState state;
    GameLogic logic;
    logic.build(local, &definition, &state);
    std::string error;
    const std::set<std::string> levels{"town", "forest"};
    const auto health = game("legacy", "variable", "health"), key = game("legacy", "item", "key");
    {
        WorldQueries queries;
        CHECK(addLegacyWorldQueries(queries, logic, "town", levels, error));
        CHECK(queries.descriptors().size() == 7);
        CHECK(!addLegacyWorldQueries(queries, logic, "town", levels, error));
        CHECK(queries.descriptors().size() == 7);
        CHECK(queries.read(health).value.number == 50);
        CHECK(queries.read(level("variable", "town", "health")).value.number == 10);
        CHECK(queries.read(level("variable", "forest", "health")).status == FactStatus::Unloaded);
        CHECK(queries.read(level("variable", "unknown", "health")).status == FactStatus::Unknown);
        CHECK(queries.read(level("variable", "town", "game.health")).status == FactStatus::Unknown);
        CHECK(queries.read(key).status == FactStatus::Value && queries.read(key).value.number == 0);
        CHECK(queries.read(game("legacy", "item", "missing")).status == FactStatus::Unknown);
        CHECK(queries.read(level("item", "town", "key")).status == FactStatus::Unknown);
        CHECK(queries.read(game("legacy", "timer-running", "clock")).value.boolean);
        CHECK(queries.read(game("legacy", "timer-remaining", "clock")).value.number == 5);
        LogicRequests requests;
        logic.step(1, 1.0, {}, requests);
        CHECK(queries.read(game("legacy", "timer-remaining", "clock")).value.number == 4);
        const auto localTimer = queries.read(level("timer-running", "town", "clock"));
        CHECK(localTimer.status == FactStatus::Value && !localTimer.value.boolean);
        CHECK(queries.read(level("timer-remaining", "town", "missing")).status == FactStatus::Unknown);
        CHECK(logic.setValue("game.health", 70) && logic.setItemCount("key", 2));
        CHECK(queries.read(health).value.number == 70 && queries.read(key).value.number == 2);
        // Missing state in an otherwise declared fact is not silently zero.
        state.items.erase("key");
        CHECK(queries.read(key).status == FactStatus::Unavailable);
        CHECK(logic.setItemCount("key", 2));
        // Read operations never mutate the owner's snapshot.
        const auto before = fuhglgraphics::io::writeJson(state.snapshot(), 0);
        for (int n=0; n<4; ++n) (void)queries.read(key);
        CHECK(fuhglgraphics::io::writeJson(state.snapshot(), 0) == before);
    }
    // A real level rebuild is done after the previous view is retired.
    local.variables.front().initial = 25;
    logic.build(local, &definition, &state);
    WorldQueries next;
    CHECK(addLegacyWorldQueries(next, logic, "forest", levels, error));
    CHECK(next.read(health).value.number == 70 && next.read(key).value.number == 2);
    CHECK(next.read(level("variable", "forest", "health")).value.number == 25);
    CHECK(next.read(level("variable", "town", "health")).status == FactStatus::Unloaded);
    // Failed multi-descriptor registration leaves even earlier entries out.
    WorldQueries conflict;
    CHECK(conflict.add({"legacy", "item", FactScopeKind::Game, QuestValueKind::Integer},
        [](const auto&) { return FactResult::known(number(42)); }, error));
    CHECK(!addLegacyWorldQueries(conflict, logic, "forest", levels, error));
    CHECK(conflict.descriptors().size() == 1 && conflict.read(key).value.number == 42);
    CHECK(!addLegacyWorldQueries(conflict, logic, "missing", levels, error));
}
} // namespace

int main() {
    providerContract();
    legacyContract();
    return failures ? 1 : 0;
}

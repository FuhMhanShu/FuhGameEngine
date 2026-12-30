#include <fuhgame/runtime/legacy_world_query.hpp>
#include <fuhgame/runtime/world_fact_observer.hpp>

#include <iostream>
#include <limits>
#include <stdexcept>

using namespace fuhgame;
using namespace fuhgame::runtime;
using fuhglgraphics::io::Json;

namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << #condition << '\n'; ++failures; } } while (false)

Json number(double n) { Json value; value.type = Json::Type::Number; value.number = n; return value; }
Json boolean(bool b) { Json value; value.type = Json::Type::Bool; value.boolean = b; return value; }
Json string(const std::string& s) { Json value; value.type = Json::Type::String; value.str = s; return value; }
bool sameAddress(const FactAddress& a, const FactAddress& b) {
    return !FactAddressLess{}(a, b) && !FactAddressLess{}(b, a);
}

void dependencyAndOrderingContract() {
    std::string error;
    WorldFactObserver observer, independent;
    const FactAddress first{"sample", "flag", {}, "door"};
    const FactAddress second{"sample", "flag", {}, "gate"};
    auto level = first; level.scope = {FactScopeKind::Level, "town", {}, {}};
    auto entity = first; entity.scope = {FactScopeKind::Entity, "guard", "town", "gate"};
    auto otherPlacement = entity; otherPlacement.scope.placement = "market";
    auto dynamic = first; dynamic.scope = {FactScopeKind::DynamicEntity, "inc-1", "town", {}, "native.alpha"};
    auto otherOwner = dynamic; otherOwner.scope.owner = "native.beta";
    auto npc = first; npc.scope = {FactScopeKind::SpawnedNpc, "1-1", "town", {}};
    const std::vector<FactAddress> ordered{first, second, level, entity, otherPlacement, dynamic, otherOwner, npc};
    std::vector<FactAddress> requested(ordered.rbegin(), ordered.rend());
    requested.push_back(first); // repeated dependency from another consumer
    CHECK(observer.setDependencies(requested, error) && observer.dependencyCount() == ordered.size());
    CHECK(independent.setDependencies({first}, error));
    std::vector<FactAddress> reads;
    FactResult value = FactResult::known(boolean(false));
    const FactReader reader = [&](const FactAddress& address) {
        reads.push_back(address);
        return value;
    };
    std::vector<WorldFactChange> changes;
    CHECK(observer.sample(1, reader, changes, error) && changes.empty());
    CHECK(reads.size() == ordered.size());
    for (std::size_t n = 0; n < reads.size() && n < ordered.size(); ++n)
        CHECK(sameAddress(reads[n], ordered[n]));
    CHECK(independent.lastTick() == 0);
    CHECK(independent.sample(1, reader, changes, error) && changes.empty());
    value = FactResult::known(boolean(true));
    reads.clear();
    CHECK(observer.sample(4, reader, changes, error) && changes.size() == ordered.size());
    CHECK(reads.size() == ordered.size());
    for (std::size_t n = 0; n < changes.size() && n < ordered.size(); ++n) {
        CHECK(changes[n].tick == 4 && sameAddress(changes[n].address, ordered[n]));
        CHECK(changes[n].previous.status == FactStatus::Value && !changes[n].previous.value.boolean);
        CHECK(changes[n].current.status == FactStatus::Value && changes[n].current.value.boolean);
    }
    const auto previousSize = changes.size(), beforeCalls = reads.size();
    CHECK(!observer.sample(4, reader, changes, error));
    CHECK(!observer.sample(0, reader, changes, error));
    CHECK(!observer.sample(5, {}, changes, error));
    CHECK(changes.size() == previousSize && reads.size() == beforeCalls && observer.lastTick() == 4);
    auto invalid = first; invalid.scope.id = "invalid";
    CHECK(!observer.setDependencies({first, invalid}, error) && observer.dependencyCount() == ordered.size());
    CHECK(!observer.setDependencies(std::vector<FactAddress>(WorldFactObserver::maxDependencies + 1, first), error));
    CHECK(observer.dependencyCount() == ordered.size());
    CHECK(observer.sample(5, reader, changes, error) && changes.empty());
    CHECK(independent.sample(2, reader, changes, error) && changes.size() == 1);

    // Updating subscriptions retains only unchanged baselines, does not sample
    // newly added addresses until the next eligible tick, and emits no removal.
    const FactAddress newcomer{"sample", "flag", {}, "newcomer"};
    CHECK(observer.setDependencies({first, newcomer}, error));
    value = FactResult::known(boolean(false));
    reads.clear();
    CHECK(observer.sample(6, reader, changes, error) && changes.size() == 1);
    CHECK(reads.size() == 2 && changes.size() == 1 && sameAddress(changes.front().address, first));
    CHECK(observer.setDependencies({}, error) && observer.sample(7, {}, changes, error) && changes.empty());
    CHECK(observer.setDependencies({first}, error) && observer.sample(8, reader, changes, error) && changes.empty());
    observer.reset();
    CHECK(observer.lastTick() == 0 && observer.dependencyCount() == 0);
    CHECK(observer.setDependencies({first}, error) && observer.sample(1, reader, changes, error) && changes.empty());
}

void statusAndValueContract() {
    std::string error;
    WorldFactObserver observer;
    const FactAddress address{"npc", "exists", {FactScopeKind::SpawnedNpc, "1-1", "town", {}}, "self"};
    CHECK(observer.setDependencies({address}, error));
    FactResult observed = FactResult::missing();
    bool throws = false;
    const FactReader reader = [&](const FactAddress&) {
        if (throws) throw std::runtime_error("provider");
        return observed;
    };
    std::vector<WorldFactChange> changes;
    std::uint64_t tick = 1;
    CHECK(observer.sample(tick, reader, changes, error) && changes.empty());
    const auto transition = [&](FactResult next, FactStatus previous, FactStatus current) {
        observed = std::move(next);
        CHECK(observer.sample(++tick, reader, changes, error) && changes.size() == 1);
        if (changes.size() == 1) {
            CHECK(changes[0].previous.status == previous && changes[0].current.status == current);
            if (previous != FactStatus::Value) CHECK(changes[0].previous.value.isNull());
            if (current != FactStatus::Value) CHECK(changes[0].current.value.isNull());
        }
    };
    transition(FactResult::known(boolean(false)), FactStatus::Unknown, FactStatus::Value);
    transition(FactResult::known(boolean(true)), FactStatus::Value, FactStatus::Value);
    transition(FactResult::missing(FactStatus::Unloaded), FactStatus::Value, FactStatus::Unloaded);
    transition(FactResult::missing(FactStatus::Destroyed), FactStatus::Unloaded, FactStatus::Destroyed);
    transition(FactResult::missing(FactStatus::Unavailable), FactStatus::Destroyed, FactStatus::Unavailable);
    transition(FactResult::known(number(std::numeric_limits<double>::quiet_NaN())), FactStatus::Unavailable, FactStatus::ProviderError);
    CHECK(observer.sample(++tick, reader, changes, error) && changes.empty());
    transition(FactResult::known(number(-0.0)), FactStatus::ProviderError, FactStatus::Value);
    observed = FactResult::known(number(0.0));
    CHECK(observer.sample(++tick, reader, changes, error) && changes.empty());
    transition(FactResult::known(number(1.0)), FactStatus::Value, FactStatus::Value);
    transition(FactResult::known(string("1")), FactStatus::Value, FactStatus::Value);
    CHECK(observer.sample(++tick, reader, changes, error) && changes.empty());
    transition(FactResult::known(string("changed")), FactStatus::Value, FactStatus::Value);
    throws = true;
    CHECK(observer.sample(++tick, reader, changes, error) && changes.size() == 1 &&
          changes.front().current.status == FactStatus::ProviderError);
    CHECK(observer.sample(++tick, reader, changes, error) && changes.empty());
    throws = false;
    transition(FactResult::known(boolean(false)), FactStatus::ProviderError, FactStatus::Value);
    transition({FactStatus::Unknown, number(3)}, FactStatus::Value, FactStatus::ProviderError);
    transition(FactResult::known(boolean(false)), FactStatus::ProviderError, FactStatus::Value);
    Json object; object.type = Json::Type::Object;
    transition(FactResult::known(object), FactStatus::Value, FactStatus::ProviderError);
    transition(FactResult::missing(FactStatus::Unknown), FactStatus::ProviderError, FactStatus::Unknown);
    // The sample is scalar-only, even for an adapter with inactive JSON payloads.
    auto noisy = boolean(true); noisy.obj["inactive"] = number(42);
    transition(FactResult::known(noisy), FactStatus::Unknown, FactStatus::Value);
    CHECK(changes.size() == 1 && changes.front().current.value.obj.empty());
}

void liveOwnerContract() {
    // Real GameLogic/GameState owners, plus an independent module-like query.
    project::GameDefinition definition;
    project::LogicVariable gold; gold.id = "gold"; gold.initial = 5;
    definition.logic.variables.push_back(gold);
    project::LevelLogic local;
    project::LogicVariable health; health.id = "health"; health.initial = 10;
    local.variables.push_back(health);
    GameState state;
    GameLogic logic;
    logic.build(local, &definition, &state);
    std::string error;
    const std::set<std::string> levels{"town", "forest"};
    const FactAddress money{"legacy", "variable", {}, "gold"};
    const FactAddress townHealth{"legacy", "variable", {FactScopeKind::Level, "town", {}, {}}, "health"};
    const FactAddress forestHealth{"legacy", "variable", {FactScopeKind::Level, "forest", {}, {}}, "health"};
    const FactAddress gate{"native.test", "open", {}, "gate"};
    bool gateOpen = false;
    unsigned gateReads = 0;
    const auto view = [&](const std::string& active) {
        WorldQueries queries;
        CHECK(addLegacyWorldQueries(queries, logic, active, levels, error));
        CHECK(queries.add({"native.test", "open", FactScopeKind::Game, project::QuestValueKind::Boolean},
            [&](const FactAddress&) { ++gateReads; return FactResult::known(boolean(gateOpen)); }, error));
        return queries;
    };
    WorldFactObserver observer;
    CHECK(observer.setDependencies({gate, forestHealth, townHealth, money, gate}, error));
    std::vector<WorldFactChange> changes;
    {
        const auto town = view("town");
        const FactReader reader = [&](const auto& address) { return town.read(address); };
        CHECK(observer.sample(1, reader, changes, error) && changes.empty() && gateReads == 1);
        CHECK(logic.setValue("game.gold", 9));
        CHECK(logic.setValue("game.gold", 12)); // two writes, one change at boundary
        gateOpen = true;
        const auto ownerSnapshot = fuhglgraphics::io::writeJson(state.snapshot(), 0);
        CHECK(observer.sample(2, reader, changes, error) && changes.size() == 2 && gateReads == 2);
        if (changes.size() == 2) {
            CHECK(sameAddress(changes[0].address, money) && changes[0].previous.value.number == 5 && changes[0].current.value.number == 12);
            CHECK(sameAddress(changes[1].address, gate) && changes[1].current.value.boolean);
        }
        CHECK(fuhglgraphics::io::writeJson(state.snapshot(), 0) == ownerSnapshot);
    } // retire old view before rematerialization
    local.variables.front().initial = 25;
    logic.build(local, &definition, &state);
    const auto forest = view("forest");
    CHECK(observer.sample(5, [&](const auto& address){ return forest.read(address); }, changes, error));
    CHECK(changes.size() == 2);
    if (changes.size() == 2) {
        CHECK(sameAddress(changes[0].address, forestHealth) && changes[0].previous.status == FactStatus::Unloaded &&
              changes[0].current.status == FactStatus::Value && changes[0].current.value.number == 25);
        CHECK(sameAddress(changes[1].address, townHealth) && changes[1].previous.status == FactStatus::Value &&
              changes[1].current.status == FactStatus::Unloaded);
    }
}
} // namespace

int main() {
    dependencyAndOrderingContract();
    statusAndValueContract();
    liveOwnerContract();
    if (!failures) std::cout << "World fact observer: bounded dependency and ordered change contracts OK\n";
    return failures ? 1 : 0;
}

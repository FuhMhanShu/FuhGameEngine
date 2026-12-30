#include <fuhgame/runtime/condition.hpp>
#include <fuhgame/runtime/legacy_world_query.hpp>
#include <fuhgame/runtime/world_fact_observer.hpp>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace fuhgame;
using namespace fuhgame::project;
using namespace fuhgame::runtime;
using fuhglgraphics::io::Json;

namespace {
Json number(double n) { Json value; value.type = Json::Type::Number; value.number = n; return value; }
Json boolean(bool b) { Json value; value.type = Json::Type::Bool; value.boolean = b; return value; }
Json string(const char* text) { Json value; value.type = Json::Type::String; value.str = text; return value; }
Condition compare(QuestValueKind type, ComparisonOperator op, ConditionOperand lhs, ConditionOperand rhs) {
    Condition node; node.kind = ConditionKind::Compare;
    node.comparison = ConditionComparison{type, op, std::move(lhs), std::move(rhs)};
    return node;
}
Condition combine(ConditionKind kind, std::vector<Condition> children) {
    Condition node; node.kind = kind; node.children = std::move(children); return node;
}
Condition status(FactAddress address, FactStatus expected) {
    Condition node; node.kind = ConditionKind::Status; node.status = ConditionStatusCheck{std::move(address), expected}; return node;
}
}

int main() {
    std::string error;
#define CHECK(condition) do { if (!(condition)) { std::cerr << "FAIL " << __LINE__ << ": " << #condition << " (" << error << ")\n"; return 1; } } while (false)
    using K = QuestValueKind; using O = ComparisonOperator; using C = ConditionKind; using T = ConditionTruth;
    const FactAddress reputation{"narrative", "integer", {FactScopeKind::Faction, "north", {}, {}}, "reputation"};
    const FactAddress gate{"native.example", "open", {}, "gate"};
    const FactAddress otherGate{"native.example", "open", {FactScopeKind::Level, "town", {}, {}}, "gate"};
    const FactAddress missing{"native.example", "open", {}, "missing"};
    const auto yes = compare(K::Boolean, O::Equal, boolean(true), boolean(true));
    const auto no = compare(K::Boolean, O::Equal, boolean(true), boolean(false));
    const auto open = compare(K::Boolean, O::Equal, gate, boolean(true));
    const auto unknown = compare(K::Boolean, O::Equal, missing, boolean(false));
    const auto respected = compare(K::Integer, O::GreaterEqual, reputation, number(10));
    auto tree = combine(C::All, {respected, combine(C::Any, {open, combine(C::Not, {unknown})}), open});
    ConditionPlan plan;
    FactReader noReader;
    CHECK(plan.evaluate(noReader).truth == T::Error);
    CHECK(plan.configure(tree, error) && plan.dependencies().size() == 3);
    WorldQueries view;
    unsigned reads = 0, missingReads = 0;
    bool gateOpen = true;
    double reputationValue = 15;
    CHECK(view.add({"narrative", "integer", FactScopeKind::Faction, K::Integer},
        [&](const auto&) { ++reads; return FactResult::known(number(reputationValue)); }, error));
    CHECK(view.add({"native.example", "open", FactScopeKind::Game, K::Boolean},
        [&](const FactAddress& address) {
            ++reads;
            if (address.subject == "missing") { ++missingReads; return FactResult::missing(FactStatus::Unavailable); }
            return FactResult::known(boolean(gateOpen));
        }, error));
    CHECK(plan.evaluate(view).truth == T::True && reads == 2 && missingReads == 0);
    reputationValue = 5;
    CHECK(plan.evaluate(view).truth == T::False && reads == 3); // fresh read, short circuit
    reputationValue = 15; gateOpen = false;
    CHECK(plan.evaluate(view).truth == T::False && missingReads == 1); // unknown AND false -> false
    CHECK(plan.configure(combine(C::Not, {unknown}), error));
    auto result = plan.evaluate(view);
    CHECK(result.truth == T::Indeterminate && result.status == FactStatus::Unavailable && result.address->subject == "missing");
    CHECK(plan.configure(combine(C::Any, {unknown, yes}), error) && plan.evaluate(view).truth == T::True);
    CHECK(plan.configure(combine(C::All, {unknown, no}), error) && plan.evaluate(view).truth == T::False);
    CHECK(plan.configure(combine(C::Any, {unknown, no}), error) && plan.evaluate(view).truth == T::Indeterminate);
    CHECK(plan.configure(status(missing, FactStatus::Unavailable), error) && plan.evaluate(view).truth == T::True);
    for (const auto state : {FactStatus::Unknown, FactStatus::Unloaded, FactStatus::Destroyed, FactStatus::Unavailable}) {
        CHECK(plan.configure(status(missing, state), error));
        CHECK(plan.evaluate([&](const auto&) { return FactResult::missing(state); }).truth == T::True);
        CHECK(plan.configure(unknown, error));
        CHECK(plan.evaluate([&](const auto&) { return FactResult::missing(state); }).truth == T::Indeterminate);
    }
    const FactReader broken = [](const auto&) -> FactResult { throw std::runtime_error("provider"); };
    CHECK(plan.configure(combine(C::Any, {yes, unknown}), error) && plan.evaluate(broken).truth == T::True);
    CHECK(plan.configure(combine(C::Any, {unknown, yes}), error) && plan.evaluate(broken).truth == T::Error);
    CHECK(plan.configure(status(missing, FactStatus::Unknown), error) &&
          plan.evaluate([](const auto&) { return FactResult{FactStatus::Unknown, boolean(false)}; }).truth == T::Error);
    CHECK(plan.configure(status(missing, FactStatus::Value), error) &&
          plan.evaluate([](const auto&) { return FactResult::known(number(std::numeric_limits<double>::quiet_NaN())); }).truth == T::Error);
    CHECK(plan.configure(compare(K::Number, O::Equal, reputation, number(15)), error) &&
          plan.evaluate(view).truth == T::Error); // Integer descriptor is not Number
    CHECK(plan.configure(open, error) && plan.evaluate([](const auto&) { return FactResult::known(number(1)); }).truth == T::Error);
    CHECK(plan.evaluate(noReader).truth == T::Error);
    CHECK(plan.configure(compare(K::Integer, O::Equal, reputation, reputation), error));
    const auto before = reads;
    CHECK(plan.evaluate(view).truth == T::True && reads == before + 1);
    for (const auto op : {O::Less, O::LessEqual, O::NotEqual})
        CHECK(plan.configure(compare(K::Integer, op, number(1), number(2)), error) && plan.evaluate(noReader).truth == T::True);
    for (const auto op : {O::Greater, O::GreaterEqual, O::Equal})
        CHECK(plan.configure(compare(K::Number, op, number(1), number(2)), error) && plan.evaluate(noReader).truth == T::False);
    CHECK(plan.configure(compare(K::String, O::NotEqual, string("alpha"), string("beta")), error) &&
          plan.evaluate(noReader).truth == T::True);
    CHECK(plan.configure(compare(K::AssetId, O::Equal, string("letter"), string("letter")), error, std::set<std::string>{"letter"}) &&
          plan.evaluate(noReader).truth == T::True);
    CHECK(!plan.configure(compare(K::AssetId, O::Equal, string("letter"), string("missing")), error, std::set<std::string>{"letter"}));
    CHECK(plan.evaluate(noReader).truth == T::True); // failed configure leaves existing plan
    CHECK(!plan.configure(compare(K::Integer, O::Equal, number(0.5), number(1)), error));
    CHECK(!plan.configure(compare(K::Boolean, O::Less, boolean(false), boolean(true)), error));
    CHECK(!plan.configure(compare(K::Number, O::Equal, number(std::numeric_limits<double>::infinity()), number(1)), error));
    CHECK(!plan.configure(combine(C::Not, {yes, no}), error));
    CHECK(!plan.configure(combine(C::Any, {}), error));
    CHECK(!plan.configure(status(gate, FactStatus::ProviderError), error));
    auto invalid = gate; invalid.scope.id = "invalid";
    CHECK(!plan.configure(status(invalid, FactStatus::Unknown), error));
    CHECK(!plan.configure(combine(C::All, {open, compare(K::String, O::Equal, gate, string("yes"))}), error));
    auto deep = yes;
    for (std::size_t n = 0; n < Condition::maxDepth; ++n) deep = combine(C::Not, {deep});
    CHECK(!plan.configure(deep, error));
    CHECK(!plan.configure(combine(C::All, std::vector<Condition>(Condition::maxNodes, yes)), error));
    CHECK(plan.configure(combine(C::All, std::vector<Condition>(Condition::maxNodes - 1, yes)), error));
    std::vector<Condition> many;
    for (std::size_t n = 0; n < 129; ++n) {
        auto lhs = reputation, rhs = reputation;
        lhs.subject = "left-" + std::to_string(n); rhs.subject = "right-" + std::to_string(n);
        many.push_back(compare(K::Integer, O::Equal, lhs, rhs));
    }
    CHECK(!plan.configure(combine(C::All, many), error)); // 258 dependencies
    CHECK(plan.configure(combine(C::All, {open, status(otherGate, FactStatus::Unknown), open}), error));
    CHECK(plan.dependencies().size() == 2); // exact scope identity
    WorldFactObserver observer;
    CHECK(observer.setDependencies(plan.dependencies(), error) && observer.dependencyCount() == 2);

    // Actual legacy game owner, item count and level scope; no mutation.
    GameDefinition game;
    GameItem key; key.id = "key"; key.initial = 0; game.items.push_back(key);
    LevelLogic local;
    LogicVariable health; health.id = "health"; health.initial = 10; local.variables.push_back(health);
    GameState state; GameLogic logic;
    logic.build(local, &game, &state);
    FactAddress item{"legacy", "item", {}, "key"};
    FactAddress townHealth{"legacy", "variable", {FactScopeKind::Level, "town", {}, {}}, "health"};
    CHECK(plan.configure(combine(C::All, {
        compare(K::Integer, O::Greater, item, number(0)),
        compare(K::Number, O::GreaterEqual, townHealth, number(10))}), error));
    {
        WorldQueries queries;
        CHECK(addLegacyWorldQueries(queries, logic, "town", {"town", "forest"}, error));
        CHECK(plan.evaluate(queries).truth == T::False);
        CHECK(logic.setItemCount("key", 2));
        const auto snapshot = fuhglgraphics::io::writeJson(state.snapshot());
        CHECK(plan.evaluate(queries).truth == T::True && fuhglgraphics::io::writeJson(state.snapshot()) == snapshot);
    }
    logic.build(local, &game, &state);
    WorldQueries forest;
    CHECK(addLegacyWorldQueries(forest, logic, "forest", {"town", "forest"}, error));
    CHECK(plan.evaluate(forest).truth == T::Indeterminate);
    std::cout << "Conditions: typed Composite, exact dependencies, short circuit, provider diagnostics and legacy owner OK\n";
    return 0;
}

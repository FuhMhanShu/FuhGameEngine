#include <fuhgame/runtime/action_native_adapter.hpp>
#include <fuhgame/runtime/world_fact_observer.hpp>
#include <fuhgame/runtime/condition.hpp>

#include <iostream>

using namespace fuhgame;
using namespace fuhgame::project;
using fuhglgraphics::io::Json;

namespace {
struct Counter { int value; };
Json text(const std::string& value) {
    Json result; result.type = Json::Type::String; result.str = value; return result;
}
Json integer(int value) {
    Json result; result.type = Json::Type::Number; result.number = value; return result;
}
Json boolean(bool value) {
    Json result; result.type = Json::Type::Bool; result.boolean = value; return result;
}
ActionInvocation narrative(const std::string& operation, const std::string& query, const std::string& subject,
                           const std::string& scope = "game", const std::string& id = {},
                           const std::string& level = {}, const std::string& placement = {}) {
    return {"engine.narrative." + operation + "." + query, 1, {
        {"scope", text(scope)}, {"id", text(id)}, {"level", text(level)},
        {"placement", text(placement)}, {"subject", text(subject)}}};
}
}

int main() {
    std::string error;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << #condition << " (" << error << ")\n"; return 1; } } while (false)
    NativeModuleCatalog catalog;
    NativeModule module;
    module.id = "native.counter";
    unsigned calls = 0, lookups = 0;
    module.actions.push_back({{module.id + ".add", 2, {{"amount", QuestValueKind::Integer}}},
        [&](entity::Registry& registry, const ActionArguments& arguments) -> ActionResult {
            ++calls;
            const auto amount = arguments.at("amount").number;
            if (amount < 1 || amount > 100) return {ActionOutcome::Rejected, "Invalid increment"};
            registry.each<Counter>([&](entity::Entity, Counter& counter) { counter.value += static_cast<int>(amount); });
            return {ActionOutcome::Applied, {}};
        }});
    const FactAddress game{"narrative", "boolean", {}, "access"};
    const FactAddress level{"narrative", "boolean", {FactScopeKind::Level, "town", {}, {}}, "access"};
    const FactAddress entityFact{"narrative", "integer", {FactScopeKind::Entity, "door", "town", "gate"}, "trust"};
    const FactAddress reward{"narrative", "asset", {}, "reward"};
    const FactAddress reputation{"narrative", "number", {}, "reputation"};
    const FactAddress note{"narrative", "string", {}, "note"};
    module.narrativeFacts = {{game, boolean(false)}, {level, boolean(false)}, {entityFact, integer(0)},
                             {reward, std::nullopt}, {reputation, integer(0)}, {note, text("")}};
    CHECK(catalog.add(module, error));
    auto invalid = module;
    invalid.id = "native.invalid";
    CHECK(!catalog.add(invalid, error)); // foreign
    invalid.actions.front().descriptor.id = "native.invalid.nested.add";
    CHECK(!catalog.add(invalid, error)); // cannot claim a nested owner's ID
    invalid.actions.front().descriptor.id = "native.invalid.add";
    invalid.actions.front().callback = {};
    CHECK(!catalog.add(invalid, error));
    invalid.actions = {module.actions.front(), module.actions.front()};
    for (auto& action : invalid.actions) action.descriptor.id = "native.invalid.add";
    CHECK(!catalog.add(invalid, error));

    Manifest manifest;
    manifest.assets.push_back({"reward", "reward.json", "data", {}, {}});
    ActionSchemas schemas;
    CHECK(catalog.actionSchemas(manifest, schemas, error));
    CHECK(schemas.descriptors().size() == narrativeActionCount && !schemas.find("native.counter.add"));
    manifest.modules = {module.id};
    CHECK(catalog.actionSchemas(manifest, schemas, error));
    CHECK(schemas.descriptors().size() == narrativeActionCount + 1 && schemas.find("native.counter.add")->version == 2);
    std::vector<NativeAction> bindings;
    CHECK(catalog.actions(manifest, bindings, error) && bindings.size() == 1 && calls == 0);
    auto badSelection = manifest;
    badSelection.modules = {module.id, module.id};
    CHECK(!catalog.actionSchemas(badSelection, schemas, error) && schemas.find("native.counter.add"));
    badSelection.modules = {"native.missing"};
    CHECK(!catalog.actions(badSelection, bindings, error) && bindings.size() == 1);

    // Combined selection reserves the built-in budget, and activation must
    // fail transactionally before publishing a schedule.
    NativeModuleCatalog fullCatalog;
    for (int m = 0; m < 2; ++m) {
        NativeModule many; many.id = "native.many" + std::to_string(m);
        for (int n = 0; n < 60; ++n)
            many.actions.push_back({{many.id + ".a" + std::to_string(n), 1, {}},
                [](auto&, const auto&) { return ActionResult{ActionOutcome::Applied, {}}; }});
        CHECK(fullCatalog.add(std::move(many), error));
    }
    badSelection.modules = {"native.many0", "native.many1"};
    CHECK(!fullCatalog.actionSchemas(badSelection, schemas, error) && schemas.find("native.counter.add"));
    ComponentSchemas componentSchemas;
    NativeModuleRun run;
    CHECK(catalog.activate(manifest, componentSchemas, run, error) && run.active() && calls == 0);
    CHECK(!fullCatalog.activate(badSelection, componentSchemas, run, error) && run.active());

    const std::set<std::string> assets{"reward"};
    std::vector<NarrativeFactDefinition> definitions;
    runtime::NarrativeFacts facts, isolated;
    CHECK(catalog.narrativeFacts(manifest, definitions, error));
    CHECK(facts.configure(definitions, assets, error) && isolated.configure(definitions, assets, error));
    entity::Registry first, second;
    const auto firstEntity = first.create(), secondEntity = second.create();
    CHECK(first.emplace<Counter>(firstEntity, Counter{2}) && second.emplace<Counter>(secondEntity, Counter{10}));
    entity::Registry* current = &first;
    runtime::ActionRegistry registry, isolatedRegistry;
    const auto active = [&]() -> entity::Registry* { ++lookups; return current; };
    CHECK(runtime::buildActionRegistry(catalog, manifest, facts, active, registry, error));
    CHECK(registry.schemas().descriptors().size() == schemas.descriptors().size());
    CHECK(!runtime::buildActionRegistry(catalog, manifest, facts, {}, registry, error));
    CHECK(registry.schemas().find("native.counter.add") != nullptr);
    CHECK(!runtime::addNarrativeActions(registry, facts, error)); // collision; unchanged
    CHECK(registry.schemas().descriptors().size() == narrativeActionCount + 1);
    auto noModules = manifest; noModules.modules.clear();
    CHECK(runtime::buildActionRegistry(catalog, noModules, isolated, {}, isolatedRegistry, error));
    CHECK(isolatedRegistry.schemas().descriptors().size() == narrativeActionCount && calls == 0 && lookups == 0);
    runtime::ActionDispatcher dispatcher(std::move(registry), assets), other(std::move(isolatedRegistry), assets);
    runtime::ActionReceipt receipt;

    const ActionInvocation add{"native.counter.add", 2, {{"amount", integer(3)}}};
    CHECK(!other.dispatch("not-selected", add, receipt, error));
    CHECK(dispatcher.dispatch("first", add, receipt, error) && receipt.result.outcome == ActionOutcome::Applied);
    CHECK(first.get<Counter>(firstEntity)->value == 5 && calls == 1 && lookups == 1);
    current = &second;
    CHECK(dispatcher.dispatch("first", add, receipt, error)); // replay does not query/modify replacement registry
    CHECK(second.get<Counter>(secondEntity)->value == 10 && calls == 1 && lookups == 1);
    CHECK(dispatcher.dispatch("second", add, receipt, error) && second.get<Counter>(secondEntity)->value == 13);
    CHECK(first.get<Counter>(firstEntity)->value == 5 && calls == 2 && lookups == 2);
    current = nullptr;
    CHECK(dispatcher.dispatch("travel", add, receipt, error) && receipt.result.outcome == ActionOutcome::Rejected);
    CHECK(calls == 2 && lookups == 3);
    current = &second;
    CHECK(dispatcher.dispatch("travel", add, receipt, error) && receipt.result.outcome == ActionOutcome::Rejected);
    CHECK(calls == 2 && lookups == 3);
    auto invalidAdd = add; invalidAdd.version = 1;
    CHECK(!dispatcher.dispatch("wrong-version", invalidAdd, receipt, error) && lookups == 3);

    // A real read-only observer and condition plan see the same owner state.
    runtime::WorldQueries queries(assets);
    CHECK(runtime::addNarrativeWorldQueries(queries, facts, error));
    Condition condition; condition.kind = ConditionKind::Compare;
    condition.comparison = ConditionComparison{QuestValueKind::Boolean, ComparisonOperator::Equal, game, boolean(true)};
    runtime::ConditionPlan plan;
    CHECK(plan.configure(condition, error) && plan.evaluate(queries).truth == runtime::ConditionTruth::False);
    runtime::WorldFactObserver observer;
    CHECK(observer.setDependencies({game, level}, error));
    std::vector<WorldFactChange> changes;
    const runtime::FactReader reader = [&](const FactAddress& address) { return queries.read(address); };
    CHECK(observer.sample(1, reader, changes, error) && changes.empty());
    auto set = narrative("set", "boolean", "access");
    set.arguments["value"] = boolean(true);
    CHECK(dispatcher.dispatch("decision", set, receipt, error) && receipt.result.outcome == ActionOutcome::Applied);
    CHECK(queries.read(game).value.boolean && !queries.read(level).value.boolean && !isolated.read(game).value.boolean);
    CHECK(plan.evaluate(queries).truth == runtime::ConditionTruth::True);
    CHECK(observer.sample(2, reader, changes, error) && changes.size() == 1 && changes.front().current.value.boolean);
    CHECK(dispatcher.dispatch("decision", set, receipt, error));
    CHECK(observer.sample(3, reader, changes, error) && changes.empty());
    auto missing = narrative("set", "boolean", "missing"); missing.arguments["value"] = boolean(true);
    CHECK(dispatcher.dispatch("missing", missing, receipt, error) && receipt.result.outcome == ActionOutcome::Rejected);
    auto wrongScope = set; wrongScope.arguments["id"] = text("town");
    CHECK(dispatcher.dispatch("scope", wrongScope, receipt, error) && receipt.result.outcome == ActionOutcome::Rejected);
    auto dynamic = narrative("set", "boolean", "access", "dynamic-entity", "incarnation", "town");
    dynamic.arguments["value"] = boolean(true);
    CHECK(dispatcher.dispatch("dynamic", dynamic, receipt, error) && receipt.result.outcome == ActionOutcome::Rejected);
    auto scoped = narrative("set", "integer", "trust", "entity", "door", "town", "gate");
    scoped.arguments["value"] = integer(7);
    CHECK(dispatcher.dispatch("entity", scoped, receipt, error) && facts.read(entityFact).value.number == 7);
    auto grant = narrative("set", "asset", "reward"); grant.arguments["value"] = text("unknown");
    CHECK(!dispatcher.dispatch("bad-asset", grant, receipt, error));
    grant.arguments["value"] = text("reward");
    CHECK(dispatcher.dispatch("grant", grant, receipt, error) && facts.read(reward).value.str == "reward");
    auto number = narrative("set", "number", "reputation"); number.arguments["value"] = integer(5);
    CHECK(dispatcher.dispatch("number", number, receipt, error) && facts.read(reputation).value.number == 5);
    auto string = narrative("set", "string", "note"); string.arguments["value"] = text("approved");
    CHECK(dispatcher.dispatch("note", string, receipt, error) && facts.read(note).value.str == "approved");
    CHECK(dispatcher.dispatch("unset", narrative("unset", "boolean", "access"), receipt, error));
    CHECK(receipt.result.outcome == ActionOutcome::Applied && facts.read(game).status == FactStatus::Unavailable);
    CHECK(plan.evaluate(queries).truth == runtime::ConditionTruth::Indeterminate);
    CHECK(observer.sample(4, reader, changes, error) && changes.size() == 1 && changes.front().current.status == FactStatus::Unavailable);
    return 0;
}

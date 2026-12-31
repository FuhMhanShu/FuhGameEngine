#include <fuhgame/runtime/action_native_adapter.hpp>
#include <fuhgame/runtime/legacy_world_query.hpp>
#include <fuhgame/runtime/condition.hpp>
#include <fuhgame/runtime/world_fact_observer.hpp>

#include <iostream>

using namespace fuhgame;
using namespace fuhgame::project;
using fuhglgraphics::io::Json;

namespace {
Json text(const std::string& value) {
    Json result; result.type = Json::Type::String; result.str = value; return result;
}
Json number(double value) {
    Json result; result.type = Json::Type::Number; result.number = value; return result;
}
ActionInvocation scoped(const std::string& kind, const std::string& scope, const std::string& level,
                        const std::string& id, std::optional<double> value = std::nullopt) {
    ActionInvocation command{"engine.legacy." + kind, 1, {{"scope", text(scope)}, {"level", text(level)}, {"id", text(id)}}};
    if (value) command.arguments["value"] = number(*value);
    return command;
}
ActionInvocation item(const std::string& operation, const std::string& id, double count) {
    return {"engine.legacy.item." + operation, 1, {{"id", text(id)}, {"value", number(count)}}};
}
LogicRule noticeRule(const std::string& id, const std::string& event, const std::string& source) {
    LogicRule rule;
    rule.id = id; rule.when = {event, source}; rule.actions = {{"message", "", 0, id, ""}};
    return rule;
}
}

int main() {
    std::string error;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << #condition << " (" << error << ")\n"; return 1; } } while (false)
    GameDefinition game;
    game.logic.variables = {{"score", 10, "", false, 0, 100}};
    game.logic.timers = {{"clock", 2, false, false, false, ""}};
    game.items = {{"coin", "", 4, 8, false, false}};
    game.logic.rules = {noticeRule("global-score", "variable", "game.score"),
                        noticeRule("inventory", "item", "coin"),
                        noticeRule("global-timer", "timer", "game.clock")};
    LevelLogic level;
    level.variables = {{"score", 1, "", false, 0, 5}};
    level.timers = {{"clock", 3, false, false, false, ""}};
    level.rules = {noticeRule("local-score", "variable", "score"), noticeRule("local-timer", "timer", "clock")};
    runtime::GameState state;
    runtime::GameLogic first, second;
    first.build(level, &game, &state);
    runtime::LogicRequests requests;
    first.step(1, 0, {}, requests); // first tick, no changed events yet
    runtime::ActiveLegacyLogicContext current{&first, "town"};
    unsigned resolves = 0;
    const auto resolve = [&] { ++resolves; return current; };
    NativeModuleCatalog modules;
    Manifest manifest;
    runtime::NarrativeFacts facts;
    runtime::ActionRegistry registry, unbound;
    ActionSchemas schemas;
    CHECK(modules.actionSchemas(manifest, schemas, error) && schemas.descriptors().size() == builtinActionCount);
    CHECK(runtime::buildActionRegistry(modules, manifest, facts, {}, registry, error, resolve));
    CHECK(registry.schemas().descriptors().size() == schemas.descriptors().size() && resolves == 0);
    CHECK(!runtime::addLegacyStateActions(registry, resolve, error) && resolves == 0);
    CHECK(runtime::buildActionRegistry(modules, manifest, facts, {}, unbound, error));
    runtime::ActionDispatcher dispatcher(std::move(registry), {}), unavailable(std::move(unbound), {});
    runtime::ActionReceipt receipt;
    const auto accepted = [&](const std::string& key, const ActionInvocation& command) {
        return dispatcher.dispatch(key, command, receipt, error) && receipt.result.outcome == ActionOutcome::Applied;
    };
    const auto rejected = [&](const std::string& key, const ActionInvocation& command) {
        return dispatcher.dispatch(key, command, receipt, error) && receipt.result.outcome == ActionOutcome::Rejected;
    };
    const auto localAdd = scoped("variable.add", "level", "town", "score", 2);
    const auto globalSet = scoped("variable.set", "game", "", "score", 12);
    const auto take = item("take", "coin", 2);
    CHECK(unavailable.dispatch("unbound", take, receipt, error) && receipt.result.outcome == ActionOutcome::Rejected);
    runtime::WorldQueries view;
    CHECK(runtime::addLegacyWorldQueries(view, first, "town", {"town", "forest"}, error));
    const FactAddress coins{"legacy", "item", {}, "coin"};
    const FactAddress score{"legacy", "variable", {}, "score"};
    runtime::WorldFactObserver observer;
    CHECK(observer.setDependencies({coins, score}, error));
    std::vector<WorldFactChange> changes;
    const runtime::FactReader reader = [&](const FactAddress& address) { return view.read(address); };
    CHECK(observer.sample(1, reader, changes, error) && changes.empty());
    Condition condition; condition.kind = ConditionKind::Compare;
    condition.comparison = ConditionComparison{QuestValueKind::Integer, ComparisonOperator::Equal, coins, number(2)};
    runtime::ConditionPlan plan;
    CHECK(plan.configure(condition, error) && plan.evaluate(view).truth == runtime::ConditionTruth::False);

    CHECK(accepted("local", localAdd) && accepted("global", globalSet) && accepted("cost", take));
    CHECK(first.value("score") == 3 && first.value("game.score") == 12 && first.itemCount("coin") == 2);
    CHECK(first.notices().empty() && resolves == 3);
    CHECK(accepted("cost", take) && resolves == 3 && first.itemCount("coin") == 2);
    CHECK(plan.evaluate(view).truth == runtime::ConditionTruth::True);
    CHECK(observer.sample(2, reader, changes, error) && changes.size() == 2);
    CHECK(rejected("overdraw", item("take", "coin", 3)));
    CHECK(rejected("overfill", item("give", "coin", 7)));
    CHECK(rejected("zero", item("give", "coin", 0)));
    CHECK(rejected("unknown-item", item("give", "unknown", 1)));
    CHECK(!dispatcher.dispatch("fractional", item("give", "coin", 1.5), receipt, error));
    CHECK(rejected("clamp", scoped("variable.add", "level", "town", "score", 5)));
    CHECK(rejected("prefix", scoped("variable.set", "level", "town", "game.score", 1)));
    CHECK(rejected("wrong-level", scoped("variable.set", "level", "forest", "score", 1)));
    CHECK(rejected("bad-global", scoped("variable.set", "game", "town", "score", 1)));
    CHECK(first.value("score") == 3 && first.value("game.score") == 12 && first.itemCount("coin") == 2);
    CHECK(accepted("local-timer", scoped("timer.start", "level", "town", "clock")));
    CHECK(accepted("global-timer", scoped("timer.start", "game", "", "clock")));
    CHECK(first.timerRemaining("clock") == 3 && first.timerRemaining("game.clock") == 2);
    first.step(2, 1, {}, requests);
    CHECK(first.notices().size() == 3 && first.notices()[0].text == "local-score" &&
          first.notices()[1].text == "global-score" && first.notices()[2].text == "inventory");
    CHECK(first.timerRemaining("clock") == 2 && first.timerRemaining("game.clock") == 1);
    CHECK(accepted("global-timer", scoped("timer.start", "game", "", "clock")) && first.timerRemaining("game.clock") == 1);
    CHECK(accepted("stop", scoped("timer.stop", "level", "town", "clock")) && !first.timerRunning("clock"));
    first.step(3, 1, {}, requests);
    CHECK(first.notices().size() == 4 && first.notices().back().text == "global-timer" && !first.timerRunning("game.clock"));

    // Ordinary travel keeps game state and committed game events, but not
    // pending notifications addressed to a discarded level instance.
    CHECK(accepted("before-travel-game", item("give", "coin", 1)));
    CHECK(accepted("before-travel-level", scoped("variable.set", "level", "town", "score", 4)));
    second.build(level, &game, &state);
    current = {&second, "forest"};
    CHECK(rejected("stale-level", localAdd));
    CHECK(accepted("local", localAdd) && second.value("score") == 1); // old receipt, no mutation
    CHECK(accepted("new-level", scoped("variable.add", "level", "forest", "score", 1)));
    CHECK(second.itemCount("coin") == 3 && second.value("game.score") == 12 && second.value("score") == 2);
    second.step(4, 0, {}, requests);
    CHECK(second.notices().size() == 2 && second.notices()[0].text == "inventory" && second.notices()[1].text == "local-score");
    current = {};
    CHECK(rejected("travel", take) && second.itemCount("coin") == 3);
    current = {&second, "forest"};
    CHECK(rejected("travel", take) && second.itemCount("coin") == 3);

    // Direct owner boundary is bounded independently of the run ledger.
    for (std::size_t n = 0; n < runtime::GameLogic::maxPendingActionChanges; ++n)
        CHECK(second.applyStateAction({"set", "game.score", n % 2 == 0 ? 13.0 : 14.0, "", ""}, error));
    CHECK(!second.applyStateAction({"set", "game.score", 15, "", ""}, error));
    CHECK(second.value("game.score") == 14 && state.actionChanges.size() == runtime::GameLogic::maxPendingActionChanges);
    second.step(5, 0, {}, requests);
    CHECK(second.overflowed() && state.actionChanges.empty()); // existing cascade budget
    CHECK(second.applyStateAction({"set", "game.score", 15, "", ""}, error));
    // A normal legacy rule retains its original clamping behavior.
    LevelLogic legacyLevel = level;
    LogicRule oldRule; oldRule.id = "legacy-clamp"; oldRule.when = {"start", ""};
    oldRule.actions = {{"set", "score", 100, "", ""}};
    legacyLevel.rules.push_back(oldRule);
    runtime::GameLogic originalRules;
    originalRules.build(legacyLevel, &game);
    originalRules.step(1, 0, {}, requests);
    CHECK(originalRules.value("score") == 5 && originalRules.ruleRuns("legacy-clamp") == 1);
    state.outcome = runtime::GameOutcome::Won;
    CHECK(rejected("game-ended", item("give", "coin", 1)) && second.itemCount("coin") == 3);
    return 0;
}

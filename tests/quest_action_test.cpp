#include <fuhgame/runtime/quest_runtime.hpp>
#include <fuhgame/runtime/action_native_adapter.hpp>

#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace fuhgame;
using namespace fuhgame::project;
using namespace fuhgame::runtime;
using fuhglgraphics::io::Json;

namespace {
Json number(double n) { Json value; value.type = Json::Type::Number; value.number = n; return value; }
Json text(const std::string& s) { Json value; value.type = Json::Type::String; value.str = s; return value; }
QuestGraph graph() {
    QuestGraph result;
    result.id = "reward";
    result.nodes = {{"start", "start"}, {"reward", "action"}, {"done", "complete"},
                    {"denied", "fail"}, {"uncertain", "cancel"}};
    result.nodes[1].action = ActionInvocation{"engine.legacy.item.give", 1, {{"id", text("coin")}, {"value", number(2)}}};
    result.edges = {{"first", {"start", "next"}, {"reward", "in"}},
                    {"yes", {"reward", "applied"}, {"done", "in"}},
                    {"no", {"reward", "rejected"}, {"denied", "in"}},
                    {"error", {"reward", "error"}, {"uncertain", "in"}}};
    return result;
}
}

int main() {
    std::string error, encoded, originalFingerprint, changedFingerprint;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << #condition << " (" << error << ")\n"; return 1; } } while (false)
    const auto definition = graph();
    QuestNodeRegistry metadata;
    CHECK(metadata.actionSchemas().descriptors().size() == builtinActionCount);
    CHECK(validateQuestGraph(definition, error) && validateQuestExtensions(definition, metadata, error));
    CHECK(encodeQuestGraph(definition, encoded, error));
    QuestGraph decoded;
    CHECK(decodeQuestGraph(encoded, decoded, error) && decoded.nodes[1].action->arguments.at("value").number == 2);
    CHECK(questGraphFingerprint(decoded, originalFingerprint, error));
    std::reverse(decoded.nodes.begin(), decoded.nodes.end());
    CHECK(questGraphFingerprint(decoded, changedFingerprint, error) && changedFingerprint == originalFingerprint);
    auto invalid = definition;
    invalid.nodes[1].action->arguments["value"] = number(3);
    CHECK(questGraphFingerprint(invalid, changedFingerprint, error) && changedFingerprint != originalFingerprint);
    invalid.nodes[1].action->version = 2;
    CHECK(validateQuestGraph(invalid, error) && !validateQuestExtensions(invalid, metadata, error));
    invalid = definition;
    invalid.nodes[1].action->arguments["value"] = number(1.5);
    CHECK(validateQuestGraph(invalid, error) && !validateQuestExtensions(invalid, metadata, error));
    invalid.nodes[1].action->arguments["value"] = Json{};
    CHECK(!validateQuestGraph(invalid, error));
    invalid = definition; invalid.nodes[1].action.reset();
    CHECK(!validateQuestGraph(invalid, error));
    invalid = definition; invalid.nodes[0].action = invalid.nodes[1].action;
    CHECK(!validateQuestGraph(invalid, error));
    invalid = definition; invalid.edges.pop_back();
    CHECK(!validateQuestGraph(invalid, error));
    invalid = definition;
    invalid.nodes.erase(invalid.nodes.begin() + 2); // applied self-loop, other terminals reachable
    invalid.edges[1].to = {"reward", "in"};
    CHECK(!validateQuestGraph(invalid, error));
    invalid = definition; invalid.nodes[1].action = ActionInvocation{"engine.host.effect.stop", 1,
        {{"level", text("town")}, {"asset", text("spark")}}};
    const std::set<std::string> empty, assetIds{"spark"};
    CHECK(validateQuestExtensions(invalid, metadata, error, &assetIds));
    CHECK(!validateQuestExtensions(invalid, metadata, error, &empty));
    // Selected native metadata only, exact version, no callback at discovery.
    NativeModuleCatalog modules;
    NativeModule module; module.id = "native.rewards";
    unsigned nativeCalls = 0;
    module.actions.push_back({{"native.rewards.give", 2, {}},
        [&](entity::Registry&, const ActionArguments&) { ++nativeCalls; return ActionResult{ActionOutcome::Applied, {}}; }});
    CHECK(modules.add(module, error));
    Manifest manifest; manifest.modules = {"native.rewards"};
    CHECK(modules.questNodes(manifest, metadata, error) && nativeCalls == 0);
    invalid = definition; invalid.nodes[1].action = ActionInvocation{"native.rewards.give", 2, {}};
    CHECK(validateQuestExtensions(invalid, metadata, error));
    CHECK(!validateQuestExtensions(invalid, QuestNodeRegistry{}, error));

    // Actual legacy owner: two instances spend independent receipt identities.
    GameDefinition game;
    game.items = {{"coin", "", 0, 3, false, false}};
    GameLogic logic; logic.build({}, &game);
    NarrativeFacts facts;
    ActionRegistry actions;
    CHECK(buildActionRegistry(NativeModuleCatalog{}, Manifest{}, facts, {}, actions, error,
          [&] { return ActiveLegacyLogicContext{&logic, "town"}; }));
    QuestRuntime runtime;
    QuestCatalog catalog{{definition.id, definition}};
    CHECK(runtime.configure(catalog, error));
    std::uint64_t first = 0, second = 0;
    CHECK(!runtime.start(definition.id, {}, first, error) && first == 0);
    CHECK(runtime.configure(catalog, error, empty, QuestNodeRegistry{}, {}, &actions));
    CHECK(runtime.start(definition.id, {}, first, error) && runtime.start(definition.id, {}, second, error));
    CHECK(runtime.step({}, error) && logic.itemCount("coin") == 2);
    CHECK(runtime.find(first)->status == QuestStatus::Completed && runtime.find(second)->status == QuestStatus::Failed);
    CHECK(runtime.step({}, error) && logic.itemCount("coin") == 2);
    // Receipts stay in the run that made them; a restored run never repeats a key.
    CHECK(runtime.restore(runtime.snapshot(), error) && runtime.step({}, error) && logic.itemCount("coin") == 2);
    ActionRegistry mismatch;
    CHECK(mismatch.add({"engine.legacy.item.give", 1, {{"id", QuestValueKind::String}, {"value", QuestValueKind::Number}}},
        [](const ActionArguments&) { return ActionResult{ActionOutcome::Applied, {}}; }, error));
    CHECK(!runtime.configure(catalog, error, empty, QuestNodeRegistry{}, {}, &mismatch));
    CHECK(runtime.find(first)->status == QuestStatus::Completed);
    runtime.resetRun();
    logic.build({}, &game);
    CHECK(runtime.start(definition.id, {}, first, error) && runtime.step({}, error) && logic.itemCount("coin") == 2);

    // Outcome uncertainty is routed separately and never implicitly retried.
    ActionRegistry uncertain;
    QuestNodeRegistry defaults;
    unsigned calls = 0;
    CHECK(uncertain.add(*defaults.actionSchemas().find("engine.legacy.item.give"),
        [&](const ActionArguments&) -> ActionResult {
            ++calls;
            throw std::runtime_error("owner failed after mutation");
        }, error));
    CHECK(runtime.configure(catalog, error, empty, defaults, {}, &uncertain));
    CHECK(runtime.start(definition.id, {}, first, error) && runtime.step({}, error));
    CHECK(runtime.find(first)->status == QuestStatus::Cancelled && calls == 1);
    CHECK(runtime.step({}, error) && calls == 1);
    CHECK(std::any_of(runtime.trace().begin(), runtime.trace().end(),
          [](const auto& event) { return event.event == "action-indeterminate"; }));

    // Later visits are new logical operations. The ledger keeps the latest receipts
    // and never ends the actions of a long game.
    auto loop = definition;
    loop.nodes.push_back({"wait", "wait-ticks", {}, 1});
    loop.edges[1].to = {"wait", "in"};
    loop.edges.push_back({"again", {"wait", "next"}, {"reward", "in"}});
    loop.edges[2].to = {"done", "in"};
    loop.nodes.erase(loop.nodes.begin() + 3); // no unreachable 'denied' terminal
    ActionRegistry repeated;
    calls = 0;
    CHECK(repeated.add(*defaults.actionSchemas().find("engine.legacy.item.give"),
        [&](const ActionArguments&) { ++calls; return ActionResult{ActionOutcome::Applied, {}}; }, error));
    CHECK(runtime.configure({{loop.id, loop}}, error, empty, defaults, {}, &repeated));
    CHECK(runtime.start(loop.id, {}, first, error));
    for (std::size_t tick = 0; tick < ActionDispatcher::maxReceipts + 40; ++tick) CHECK(runtime.step({}, error));
    CHECK(calls == ActionDispatcher::maxReceipts + 40);
    CHECK(runtime.find(first)->status == QuestStatus::Waiting);
    return 0;
}

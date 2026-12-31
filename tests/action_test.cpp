#include <fuhgame/runtime/action.hpp>
#include <fuhgame/runtime/narrative_facts.hpp>

#include <iostream>
#include <limits>
#include <stdexcept>

using namespace fuhgame;
using fuhglgraphics::io::Json;
using project::QuestValueKind;
using runtime::ActionOutcome;

namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << #condition << " (" << error << ")\n"; ++failures; } } while (false)

Json json(const char* text) {
    Json value;
    if (!fuhglgraphics::io::parseJson(text, value)) throw std::runtime_error("Invalid test JSON");
    return value;
}
}

int main() {
    std::string error;
    const std::set<std::string> assets{"reward"};
    using K = QuestValueKind;

    project::ActionSchemas schemas;
    const project::ActionDescriptor spend{"native.demo.spend", 2, {{"amount", K::Integer}, {"reward", K::AssetId}}};
    CHECK(schemas.add(spend, error));
    CHECK(!schemas.add(spend, error));
    CHECK(!schemas.add({"native.demo", 1, {}}, error));
    CHECK(!schemas.add({"engine..invalid", 1, {}}, error));
    CHECK(!schemas.add({"engine.bad", 0, {}}, error));
    CHECK(!schemas.add({"engine.bad", 1, {{"Bad", K::Boolean}}}, error));
    CHECK(!schemas.add({"engine.bad", 1, {{"value", static_cast<K>(999)}}}, error));
    CHECK(schemas.descriptors().size() == 1 && schemas.find(spend.id)->version == 2);
    project::ActionInvocation command{spend.id, 2, {{"amount", json("3")}, {"reward", json("\"reward\"")}}};
    CHECK(schemas.validate(command, assets, error));
    CHECK(!schemas.validate(command, {}, error));
    auto invalid = command;
    invalid.arguments["amount"] = json("1.5");
    CHECK(!schemas.validate(invalid, assets, error));
    invalid.arguments["amount"] = json("9007199254740992");
    CHECK(!schemas.validate(invalid, assets, error));
    invalid.arguments["amount"] = json("3");
    invalid.arguments["amount"].number = std::numeric_limits<double>::infinity();
    CHECK(!schemas.validate(invalid, assets, error));
    invalid.arguments["amount"] = json("3");
    invalid.arguments["amount"].arr.push_back(json("5"));
    CHECK(!schemas.validate(invalid, assets, error));
    invalid = command;
    invalid.arguments.erase("reward");
    invalid.arguments["unknown"] = json("true");
    CHECK(!schemas.validate(invalid, assets, error));
    invalid = command;
    invalid.version = 1;
    CHECK(!schemas.validate(invalid, assets, error));
    const project::ActionDescriptor broad{"engine.text", 1, {{"first", K::String}, {"second", K::String}, {"third", K::String}}};
    CHECK(schemas.add(broad, error));
    auto large = json("\"\"");
    large.str.assign(4096, 'a');
    CHECK(!schemas.validate({broad.id, 1, {{"first", large}, {"second", large}, {"third", large}}}, assets, error));

    runtime::NarrativeFacts facts;
    const project::FactAddress decision{"narrative", "boolean", {}, "access"};
    CHECK(facts.configure({{decision, json("false")}}, assets, error));
    int calls = 0, currency = 5, grants = 0, exceptions = 0, nesting = 0;
    runtime::ActionRegistry registry;
    CHECK(!registry.add(spend, {}, error));
    CHECK(registry.schemas().descriptors().empty());
    // An owner validates all preconditions before touching its state.
    CHECK(registry.add(spend, [&](const project::ActionArguments& arguments) -> runtime::ActionResult {
        ++calls;
        const double amount = arguments.at("amount").number;
        if (amount < 1 || amount > currency) return {ActionOutcome::Rejected, "Insufficient balance or invalid cost"};
        currency -= static_cast<int>(amount);
        ++grants;
        return {ActionOutcome::Applied, {}};
    }, error));
    CHECK(!registry.add(spend, [](const auto&) { return runtime::ActionResult{}; }, error));
    // A second independent owner reuses the actual narrative transaction API.
    CHECK(registry.add({"native.demo.mark", 1, {{"value", K::Boolean}}},
        [&](const project::ActionArguments& arguments) -> runtime::ActionResult {
            std::string problem;
            if (!facts.apply({{decision, arguments.at("value")}}, problem))
                return {ActionOutcome::Rejected, problem};
            return {ActionOutcome::Applied, {}};
        }, error));
    CHECK(registry.add({"native.demo.uncertain", 1, {}}, [&](const auto&) -> runtime::ActionResult {
        ++exceptions; // deliberate partial side effect before failure
        throw std::runtime_error("owner error");
    }, error));
    runtime::ActionDispatcher* activeDispatcher = nullptr;
    CHECK(registry.add({"native.demo.nested", 1, {}}, [&](const auto&) -> runtime::ActionResult {
        runtime::ActionReceipt ignored;
        std::string problem;
        if (!activeDispatcher->dispatch("nested-request", command, ignored, problem)) ++nesting;
        return {ActionOutcome::Applied, {}};
    }, error));
    CHECK(registry.add({"engine.noop", 1, {}}, [](const auto&) {
        return runtime::ActionResult{ActionOutcome::Applied, std::string(513, 'x')};
    }, error));
    CHECK(registry.add({"engine.bad-result", 1, {}}, [](const auto&) {
        return runtime::ActionResult{static_cast<ActionOutcome>(999), {}};
    }, error));
    CHECK(calls == 0 && !facts.read(decision).value.boolean);
    runtime::ActionDispatcher dispatcher(registry, assets);
    activeDispatcher = &dispatcher;
    runtime::ActionReceipt receipt;
    receipt.key = "unchanged";
    CHECK(!dispatcher.dispatch("invalid key", command, receipt, error) && receipt.key == "unchanged");
    CHECK(!dispatcher.dispatch("missing", {"native.demo.missing", 1, {}}, receipt, error));
    CHECK(!dispatcher.dispatch("bad-version", invalid, receipt, error));
    invalid = command;
    invalid.arguments["reward"] = json("\"unknown\"");
    CHECK(!dispatcher.dispatch("bad-asset", invalid, receipt, error));
    invalid = command;
    invalid.arguments["amount"] = json("true");
    CHECK(!dispatcher.dispatch("bad-type", invalid, receipt, error));
    CHECK(calls == 0 && dispatcher.receiptCount() == 0 && receipt.key == "unchanged");

    CHECK(dispatcher.dispatch("quest.1.action.1", command, receipt, error));
    CHECK(receipt.result.outcome == ActionOutcome::Applied && currency == 2 && grants == 1 && calls == 1);
    CHECK(dispatcher.dispatch("quest.1.action.1", command, receipt, error) && calls == 1);
    auto changed = command;
    changed.arguments["amount"] = json("2");
    CHECK(!dispatcher.dispatch("quest.1.action.1", changed, receipt, error) && calls == 1);
    CHECK(receipt.key == "quest.1.action.1");
    CHECK(!dispatcher.dispatch("quest.1.action.1", {"engine.noop", 1, {}}, receipt, error));
    CHECK(dispatcher.dispatch("quest.1.action.2", command, receipt, error));
    CHECK(receipt.result.outcome == ActionOutcome::Rejected && currency == 2 && grants == 1 && calls == 2);
    currency = 10;
    CHECK(dispatcher.dispatch("quest.1.action.2", command, receipt, error));
    CHECK(receipt.result.outcome == ActionOutcome::Rejected && calls == 2 && currency == 10);
    // A new intentional logical operation, not a replay, can try again.
    CHECK(dispatcher.dispatch("quest.1.action.3", command, receipt, error));
    CHECK(currency == 7 && grants == 2 && calls == 3);

    const project::ActionInvocation mark{"native.demo.mark", 1, {{"value", json("true")}}};
    CHECK(dispatcher.dispatch("quest.1.mark", mark, receipt, error));
    CHECK(receipt.result.outcome == ActionOutcome::Applied && facts.read(decision).value.boolean);
    CHECK(dispatcher.dispatch("quest.1.mark", mark, receipt, error));
    CHECK(dispatcher.dispatch("uncertain", {"native.demo.uncertain", 1, {}}, receipt, error));
    CHECK(receipt.result.outcome == ActionOutcome::Indeterminate && exceptions == 1);
    CHECK(dispatcher.dispatch("uncertain", {"native.demo.uncertain", 1, {}}, receipt, error) && exceptions == 1);
    CHECK(dispatcher.dispatch("nesting", {"native.demo.nested", 1, {}}, receipt, error));
    CHECK(nesting == 1 && calls == 3 && !dispatcher.findReceipt("nested-request"));
    CHECK(dispatcher.dispatch("bad-result", {"engine.bad-result", 1, {}}, receipt, error));
    CHECK(receipt.result.outcome == ActionOutcome::Indeterminate);
    CHECK(dispatcher.findReceipt("quest.1.action.1") &&
          dispatcher.findReceipt("quest.1.action.1")->result.outcome == ActionOutcome::Applied);

    const project::ActionInvocation noop{"engine.noop", 1, {}};
    while (dispatcher.receiptCount() < runtime::ActionDispatcher::maxReceipts) {
        const auto key = "budget." + std::to_string(dispatcher.receiptCount());
        if (!dispatcher.dispatch(key, noop, receipt, error)) { CHECK(false); break; }
        CHECK(receipt.result.outcome == ActionOutcome::Applied && receipt.result.diagnostic.empty());
    }
    CHECK(!dispatcher.dispatch("overflow", command, receipt, error));
    CHECK(dispatcher.receiptCount() == runtime::ActionDispatcher::maxReceipts && calls == 3);
    CHECK(dispatcher.dispatch("quest.1.action.1", command, receipt, error) && calls == 3);
    // A new run owns a new ledger, not the old run's execution identities.
    runtime::ActionDispatcher fresh(registry, assets);
    CHECK(fresh.receiptCount() == 0);
    CHECK(fresh.dispatch("quest.1.action.1", command, receipt, error) && calls == 4);
    return failures ? 1 : 0;
}

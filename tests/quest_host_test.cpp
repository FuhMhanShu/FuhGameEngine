#include <fuhgame/runtime/quest_host.hpp>
#include <iostream>
#include <stdexcept>

using namespace fuhgame;
namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << #condition << '\n'; ++failures; } } while (false)
}

int main() {
    std::string error;
    project::QuestGraph graph;
    CHECK(project::decodeQuestGraph(R"({"formatVersion":1,"id":"travel-test","revision":1,
"nodes":[{"id":"begin","kind":"start"},{"id":"target","kind":"objective"},{"id":"done","kind":"complete"},{"id":"bad","kind":"fail"}],
"edges":[{"id":"a","from":{"node":"begin","port":"next"},"to":{"node":"target","port":"in"}},
{"id":"b","from":{"node":"target","port":"success"},"to":{"node":"done","port":"in"}},
{"id":"c","from":{"node":"target","port":"failure"},"to":{"node":"bad","port":"in"}}]})", graph, error));
    project::Manifest manifest;
    manifest.assets.push_back({graph.id, "travel-test.quest.json", {}, {}, {}});
    runtime::QuestHost headless, player;
    CHECK(headless.fixedTick(true, error) && headless.runtime().tick() == 0);
    CHECK(headless.configure({{graph.id, graph}}, manifest, error));
    CHECK(player.configure({{graph.id, graph}}, manifest, error));
    std::uint64_t first = 0, second = 0;
    CHECK(headless.start(graph.id, {}, first, error) && player.start(graph.id, {}, second, error));
    CHECK(first == second && first == 1);
    CHECK(!headless.queueObjective({first, "target", 1, true}, error));
    CHECK(headless.fixedTick(true, error) && player.fixedTick(true, error));
    CHECK(headless.queueObjective({first, "target", 1, true}, error));
    CHECK(!headless.queueObjective({first, "target", 1, false}, error));
    CHECK(player.queueObjective({second, "target", 1, true}, error));
    CHECK(player.fixedTick(false, error) && player.fixedTick(false, error) && player.runtime().tick() == 1);
    CHECK(headless.fixedTick(true, error) && player.fixedTick(true, error));
    CHECK(fuhglgraphics::io::writeJson(headless.runtime().snapshot()) == fuhglgraphics::io::writeJson(player.runtime().snapshot()));
    CHECK(player.runtime().find(second)->status == runtime::QuestStatus::Completed);
    CHECK(!player.queueObjective({second, "target", 1, true}, error));
    CHECK(player.start(graph.id, {}, second, error) && player.fixedTick(true, error));
    CHECK(player.queueObjective({second, "target", 1, false}, error) && player.cancel(second, error));
    CHECK(player.fixedTick(true, error));
    player.resetRun();
    CHECK(player.enabled() && player.runtime().instances().empty() && player.runtime().tick() == 0);
    CHECK(player.start(graph.id, {}, second, error) && second == 1);
    // The source preserves extension identity; stock runtime cannot run it.
    auto extended = graph;
    extended.nodes[1].extension = project::QuestExtensionReference{"native.demo.target", 2};
    project::QuestNodeRegistry nodes;
    CHECK(nodes.add({"native.demo.target", 2, "objective"}, error));
    CHECK(!nodes.add({"native.demo.target", 2, "objective"}, error));
    CHECK(!nodes.add({"native.demo.finish", 1, "complete"}, error));
    CHECK(!nodes.add({"native..bad", 1, "objective"}, error));
    CHECK(!nodes.add({"native.demo.invalid", 0, "objective"}, error));
    std::string source, plainFingerprint, extensionFingerprint;
    CHECK(project::encodeQuestGraph(extended, source, error));
    project::QuestGraph roundTrip;
    CHECK(project::decodeQuestGraph(source, roundTrip, error) && roundTrip.nodes[1].extension &&
          roundTrip.nodes[1].extension->id == "native.demo.target" && roundTrip.nodes[1].extension->version == 2);
    CHECK(project::questGraphFingerprint(graph, plainFingerprint, error));
    CHECK(project::questGraphFingerprint(roundTrip, extensionFingerprint, error) && extensionFingerprint != plainFingerprint);
    auto wrong = roundTrip;
    wrong.nodes[1].extension->version = 1;
    CHECK(!project::validateQuestExtensions(wrong, nodes, error));
    CHECK(project::questGraphFingerprint(wrong, source, error) && source != extensionFingerprint);
    CHECK(!player.configure({{graph.id, extended}}, manifest, error) && player.runtime().find(second));
    CHECK(player.configure({{graph.id, extended}}, manifest, error, nodes));
    CHECK(player.start(graph.id, {}, first, error) && player.start(graph.id, {}, second, error));
    int calls = 0;
    bool ready = false, failSecond = false;
    const runtime::QuestHost::ObjectiveProbe probe = [&](const auto& instance, const auto& node, auto& result, std::string&) {
        ++calls;
        CHECK(node.extension && node.extension->id == "native.demo.target" && instance.activation == 1);
        if (failSecond && instance.id == second) throw std::runtime_error("probe failed");
        if (ready) result = instance.id == first;
        return true;
    };
    CHECK(player.fixedTick(true, error, probe) && calls == 0); // enters objective
    CHECK(player.fixedTick(false, error, probe) && calls == 0);
    CHECK(player.fixedTick(true, error, probe) && calls == 2); // still waiting
    const auto checkpoint = fuhglgraphics::io::writeJson(player.runtime().snapshot());
    ready = failSecond = true;
    CHECK(!player.fixedTick(true, error, probe) && error.find("probe failed") != std::string::npos);
    CHECK(fuhglgraphics::io::writeJson(player.runtime().snapshot()) == checkpoint);
    failSecond = false;
    CHECK(player.queueObjective({first, "target", 1, false}, error)); // explicit input wins
    const auto callsBefore = calls;
    CHECK(player.fixedTick(true, error, probe) && calls == callsBefore + 1);
    CHECK(player.runtime().find(first)->status == runtime::QuestStatus::Failed &&
          player.runtime().find(second)->status == runtime::QuestStatus::Failed);
    CHECK(player.start(graph.id, {}, first, error) && player.fixedTick(true, error, probe));
    const auto* activeNode = player.runtime().activeNode(first);
    CHECK(activeNode && activeNode->extension && activeNode->extension->version == 2);
    CHECK(player.fixedTick(true, error, [&](const auto&, const auto&, auto& result, std::string&) {
        result = true; return true;
    }) && player.runtime().find(first)->status == runtime::QuestStatus::Completed);
    // A project without quests still observes facts on eligible world ticks.
    runtime::QuestHost observation;
    const runtime::FactAddress alpha{"legacy", "variable", {}, "alpha"};
    const runtime::FactAddress beta{"legacy", "variable", {}, "beta"};
    CHECK(observation.configure({}, manifest, error));
    CHECK(observation.setFactDependencies("native-modules", {beta, alpha, alpha}, error));
    CHECK(observation.setFactDependencies("sdk", {alpha}, error));
    CHECK(!observation.setFactDependencies("invalid owner", {alpha}, error));
    auto invalidAddress = alpha; invalidAddress.subject.clear();
    CHECK(!observation.setFactDependencies("sdk", {invalidAddress}, error));
    int value = 1, reads = 0;
    const runtime::FactReader reader = [&](const auto&) {
        ++reads;
        fuhglgraphics::io::Json scalar; scalar.type = fuhglgraphics::io::Json::Type::Number;
        scalar.number = value;
        return runtime::FactResult::known(scalar);
    };
    CHECK(!observation.fixedTick(true, error) && observation.worldTick() == 0);
    CHECK(observation.fixedWorldTick(true, error, reader) && reads == 2 && observation.factChanges().empty());
    ++value;
    CHECK(observation.fixedWorldTick(false, error, reader) && reads == 2 && observation.worldTick() == 1);
    CHECK(observation.fixedWorldTick(true, error, reader) && reads == 4 && observation.factChanges().size() == 2);
    CHECK(observation.factChanges().front().address.subject == "alpha" &&
          observation.factChanges().front().previous.value.number == 1 &&
          observation.factChanges().back().current.value.number == 2);
    CHECK(observation.setFactDependencies("native-modules", {}, error));
    ++value;
    CHECK(observation.fixedWorldTick(true, error, reader) && reads == 5 && observation.factChanges().size() == 1);
    CHECK(observation.factChanges().front().tick == 3 && observation.factChanges().front().address.subject == "alpha");
    CHECK(observation.fixedWorldTick(false, error, reader) && observation.factChanges().size() == 1);
    observation.resetRun();
    CHECK(observation.hasFactDependencies() && observation.worldTick() == 0 && observation.factChanges().empty());
    CHECK(observation.fixedWorldTick(true, error, reader) && observation.factChanges().empty());
    CHECK(observation.configure({{graph.id, extended}}, manifest, error, nodes) && !observation.hasFactDependencies());
    CHECK(observation.setFactDependencies("sdk", {alpha}, error));
    CHECK(observation.start(graph.id, {}, first, error));
    CHECK(observation.fixedWorldTick(true, error, reader));
    ++value;
    const runtime::QuestHost::ObservedObjectiveProbe reject = [&](const auto&, const auto&, const auto& changes, auto&, auto&) {
        CHECK(changes.size() == 1 && changes.front().tick == 2);
        return false;
    };
    CHECK(!observation.fixedWorldTick(true, error, reader, reject) && observation.worldTick() == 1 &&
          observation.factChanges().empty() && observation.runtime().tick() == 1);
    CHECK(observation.fixedWorldTick(true, error, reader, [&](const auto&, const auto&, const auto& changes, auto& result, auto&) {
        CHECK(changes.size() == 1 && changes.front().previous.value.number == value - 1);
        result = true; return true;
    }) && observation.runtime().find(first)->status == runtime::QuestStatus::Completed);
    CHECK(observation.worldTick() == 2 && observation.factChanges().size() == 1);
    return failures ? 1 : 0;
}


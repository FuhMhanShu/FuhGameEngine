#include <fuhgame/runtime/quest_runtime.hpp>

#include <algorithm>
#include <iostream>

using namespace fuhgame;
using fuhglgraphics::io::Json;
namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << #condition << '\n'; ++failures; } } while (false)

Json json(const std::string& value) {
    Json result; CHECK(fuhglgraphics::io::parseJson(value, result)); return result;
}
project::QuestGraph mainGraph() {
    project::QuestGraph graph;
    std::string error;
    CHECK(project::decodeQuestGraph(R"({
      "formatVersion":1,"id":"delivery","revision":2,
      "parameters":[{"id":"accept","type":"boolean"}],
      "locals":[{"id":"other","type":"boolean","default":true}],
      "nodes":[{"id":"begin","kind":"start"},{"id":"choice","kind":"branch","variable":"accept"},
        {"id":"delay","kind":"wait-ticks","ticks":2},{"id":"target","kind":"objective"},
        {"id":"done","kind":"complete"},{"id":"bad","kind":"fail"},{"id":"stop","kind":"cancel"}],
      "edges":[{"id":"a","from":{"node":"begin","port":"next"},"to":{"node":"choice","port":"in"}},
        {"id":"b","from":{"node":"choice","port":"true"},"to":{"node":"delay","port":"in"}},
        {"id":"c","from":{"node":"choice","port":"false"},"to":{"node":"stop","port":"in"}},
        {"id":"d","from":{"node":"delay","port":"next"},"to":{"node":"target","port":"in"}},
        {"id":"e","from":{"node":"target","port":"success"},"to":{"node":"done","port":"in"}},
        {"id":"f","from":{"node":"target","port":"failure"},"to":{"node":"bad","port":"in"}}]
    })", graph, error));
    return graph;
}
bool same(const runtime::QuestRuntime& a, const runtime::QuestRuntime& b) {
    return fuhglgraphics::io::writeJson(a.snapshot(), 0) == fuhglgraphics::io::writeJson(b.snapshot(), 0);
}
bool equalTrace(const runtime::QuestRuntime& a, const runtime::QuestRuntime& b) {
    if (a.trace().size() != b.trace().size()) return false;
    for (std::size_t i = 0; i < a.trace().size(); ++i) {
        const auto& x = a.trace()[i]; const auto& y = b.trace()[i];
        if (x.tick != y.tick || x.instance != y.instance || x.node != y.node || x.event != y.event || x.port != y.port)
            return false;
    }
    return true;
}
runtime::QuestBindings accept(bool value) { return {{"accept", json(value ? "true" : "false")}}; }
} // namespace

int main() {
    std::string error, fingerprint, again, encoded;
    auto graph = mainGraph();
    CHECK(project::questGraphFingerprint(graph, fingerprint, error) && fingerprint.size() == 16);
    auto reordered = graph;
    std::reverse(reordered.nodes.begin(), reordered.nodes.end());
    std::reverse(reordered.edges.begin(), reordered.edges.end());
    CHECK(project::questGraphFingerprint(reordered, again, error) && again == fingerprint);
    auto changed = graph;
    changed.nodes[2].ticks = 3;
    CHECK(project::questGraphFingerprint(changed, again, error) && again != fingerprint);
    CHECK(project::encodeQuestGraph(graph, encoded, error));
    project::QuestGraph decoded;
    CHECK(project::decodeQuestGraph(encoded, decoded, error));
    CHECK(project::questGraphFingerprint(decoded, again, error) && again == fingerprint);
    auto bad = graph;
    bad.nodes[1].variable = "absent";
    CHECK(!project::validateQuestGraph(bad, error));
    bad = graph; bad.nodes[2].ticks = 0;
    CHECK(!project::validateQuestGraph(bad, error));
    bad = graph; bad.nodes[2].ticks = project::QuestGraph::maxWaitTicks + 1;
    CHECK(!project::validateQuestGraph(bad, error));

    runtime::QuestRuntime run, resumed;
    CHECK(run.configure({{graph.id, graph}}, error));
    CHECK(resumed.configure({{graph.id, reordered}}, error));
    std::uint64_t one = 0, two = 0, stopped = 0;
    CHECK(run.start("delivery", accept(true), one, error));
    CHECK(run.start("delivery", accept(true), two, error));
    CHECK(run.start("delivery", accept(false), stopped, error));
    CHECK(one == 1 && two == 2 && stopped == 3 && run.tick() == 0);
    CHECK(!run.start("delivery", {}, stopped, error) && stopped == 3);
    CHECK(!run.step({{one, "target", 1, true}}, error) && run.tick() == 0);
    CHECK(run.step({}, error) && run.tick() == 1);
    CHECK(run.find(one)->status == runtime::QuestStatus::Waiting && run.find(one)->waitUntil == 3);
    CHECK(run.find(stopped)->status == runtime::QuestStatus::Cancelled);
    CHECK(run.step({}, error) && run.tick() == 2 && run.lastSteps() == 0);
    // Pause does not call step; encode/decode mid-wait and resume at the same tick.
    const auto midWait = json(fuhglgraphics::io::writeJson(run.snapshot()));
    CHECK(resumed.restore(midWait, error) && same(run, resumed));
    run.clearTrace();
    CHECK(run.step({}, error) && resumed.step({}, error));
    CHECK(run.find(one)->activeNode == "target" && run.find(one)->activation == 1);
    CHECK(same(run, resumed) && equalTrace(run, resumed));
    const auto beforeSignals = run.snapshot();
    CHECK(!run.step({{one, "target", 0, true}}, error));
    CHECK(!run.step({{one, "target", 1, true}, {one, "target", 1, false}}, error));
    CHECK(fuhglgraphics::io::writeJson(beforeSignals) == fuhglgraphics::io::writeJson(run.snapshot()));
    CHECK(run.step({{two, "target", 1, false}, {one, "target", 1, true}}, error));
    CHECK(resumed.step({{one, "target", 1, true}, {two, "target", 1, false}}, error));
    CHECK(same(run, resumed) && equalTrace(run, resumed));
    CHECK(run.find(one)->status == runtime::QuestStatus::Completed);
    CHECK(run.find(two)->status == runtime::QuestStatus::Failed);
    CHECK(!run.cancel(one, error));
    CHECK(!run.step({{one, "target", 1, true}}, error));
    CHECK(run.discard(one, error) && run.find(one) == nullptr);
    std::uint64_t newId = 0;
    CHECK(run.start("delivery", accept(true), newId, error) && newId == 4);
    CHECK(run.cancel(newId, error) && run.find(newId)->status == runtime::QuestStatus::Cancelled);
    CHECK(!run.configure({{"wrong", graph}}, error) && run.find(newId));
    CHECK(!resumed.restore(json(R"({"formatVersion":2})"), error));
    auto invalid = beforeSignals;
    invalid.obj["instances"].arr[0].obj["activation"] = json("\"0\"");
    const auto unchanged = fuhglgraphics::io::writeJson(resumed.snapshot());
    CHECK(!resumed.restore(invalid, error) && fuhglgraphics::io::writeJson(resumed.snapshot()) == unchanged);
    runtime::QuestRuntime changedRun;
    CHECK(changedRun.configure({{changed.id, changed}}, error));
    CHECK(!changedRun.restore(midWait, error)); // same revision, changed semantics
    invalid = midWait;
    invalid.obj["instances"].arr[0].obj["waitUntil"] = json("\"999\"");
    CHECK(!resumed.restore(invalid, error));
    invalid = midWait;
    invalid.obj["instances"].arr[0].obj["parameters"].obj.clear();
    CHECK(!resumed.restore(invalid, error));

    // A repeatable objective must reject a signal for the previous activation.
    auto loop = graph;
    loop.edges[4].to = {"delay", "in"};
    loop.nodes.erase(loop.nodes.begin() + 4); // remove now unreachable complete node
    CHECK(project::validateQuestGraph(loop, error));
    CHECK(run.configure({{loop.id, loop}}, error) && run.start(loop.id, accept(true), one, error));
    for (int i = 0; i < 3; ++i) CHECK(run.step({}, error));
    CHECK(run.step({{one, "target", 1, true}}, error));
    CHECK(run.find(one)->activeNode == "delay");
    CHECK(run.step({}, error) && run.step({}, error));
    CHECK(run.find(one)->activation == 2 && run.find(one)->activeNode == "target");
    CHECK(!run.step({{one, "target", 1, true}}, error));
    CHECK(run.step({{one, "target", 2, false}}, error) && run.find(one)->status == runtime::QuestStatus::Failed);
    auto cycle = graph;
    cycle.edges[1].to = {"choice", "in"};
    cycle.nodes.erase(cycle.nodes.begin() + 2, cycle.nodes.begin() + 6);
    cycle.edges.erase(cycle.edges.begin() + 3, cycle.edges.end());
    CHECK(!project::validateQuestGraph(cycle, error) && error.find("cycle") != std::string::npos);

    // Every one of 128 instances gets two node steps, no low-ID starvation.
    CHECK(run.configure({{graph.id, graph}}, error));
    for (std::size_t i = 0; i < runtime::QuestRuntime::maxInstances; ++i)
        CHECK(run.start(graph.id, accept(false), one, error));
    CHECK(!run.start(graph.id, accept(false), one, error));
    CHECK(run.step({}, error) && run.lastSteps() == runtime::QuestRuntime::stepsPerTick);
    for (const auto& [id, instance] : run.instances()) {
        (void)id; CHECK(instance.activeNode == "stop" && instance.status == runtime::QuestStatus::Running);
    }
    CHECK(resumed.configure({{graph.id, graph}}, error) && resumed.restore(run.snapshot(), error));
    run.clearTrace();
    CHECK(run.step({}, error) && resumed.step({}, error) && same(run, resumed) && equalTrace(run, resumed));
    CHECK(run.lastSteps() == runtime::QuestRuntime::maxInstances);
    for (const auto& [id, instance] : run.instances()) { (void)id; CHECK(instance.status == runtime::QuestStatus::Cancelled); }

    // Non-aligned budget: after two full rounds the remaining 56 execute;
    // snapshot must preserve the cursor rather than restart at ID 1.
    CHECK(run.configure({{graph.id, graph}}, error));
    for (int i = 0; i < 100; ++i) CHECK(run.start(graph.id, accept(true), one, error));
    CHECK(run.step({}, error) && run.lastSteps() == runtime::QuestRuntime::stepsPerTick);
    CHECK(run.find(56)->status == runtime::QuestStatus::Waiting &&
          run.find(57)->status == runtime::QuestStatus::Running);
    CHECK(resumed.configure({{graph.id, graph}}, error) && resumed.restore(run.snapshot(), error));
    run.clearTrace();
    CHECK(run.step({}, error) && resumed.step({}, error) && same(run, resumed) && equalTrace(run, resumed));
    CHECK(!run.trace().empty() && run.trace().front().instance == 57);
    auto localBranch = graph;
    localBranch.nodes[1].variable = "other";
    CHECK(run.configure({{localBranch.id, localBranch}}, error));
    CHECK(run.start(localBranch.id, accept(false), one, error) && run.step({}, error));
    CHECK(run.find(one)->activeNode == "delay"); // local true, parameter false

    CHECK(run.configure({{graph.id, graph}}, error));
    auto largeIds = run.snapshot();
    largeIds.obj["nextId"] = json("\"9007199254740993\"");
    largeIds.obj["tick"] = json("\"9007199254740993\"");
    CHECK(run.restore(largeIds, error));
    CHECK(run.start(graph.id, accept(false), one, error) && one == 9007199254740993ull);
    CHECK(resumed.restore(json(fuhglgraphics::io::writeJson(run.snapshot())), error) && same(run, resumed));
    largeIds.obj["nextId"] = json("\"18446744073709551616\"");
    CHECK(!run.restore(largeIds, error));
    return failures == 0 ? 0 : 1;
}

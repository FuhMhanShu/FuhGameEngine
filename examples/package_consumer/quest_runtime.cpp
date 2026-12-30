#include <fuhgame/runtime/quest_runtime.hpp>
#include <iostream>

int main() {
    using namespace fuhgame;
    project::QuestGraph graph;
    std::string error;
    if (!project::decodeQuestGraph(R"({"formatVersion":1,"id":"test","revision":1,
        "nodes":[{"id":"begin","kind":"start"},{"id":"end","kind":"complete"}],
        "edges":[{"id":"next","from":{"node":"begin","port":"next"},"to":{"node":"end","port":"in"}}]})", graph, error)) {
        std::cerr << error << '\n'; return 1;
    }
    runtime::QuestRuntime run;
    std::uint64_t id = 0;
    if (!run.configure({{graph.id, graph}}, error) || !run.start(graph.id, {}, id, error) ||
        !run.step({}, error) || !run.find(id) || run.find(id)->status != runtime::QuestStatus::Completed) {
        std::cerr << error << '\n'; return 1;
    }
    // Independent installed SDK user can opt in to an extension descriptor.
    project::QuestNodeRegistry nodes;
    if (!nodes.add({"native.sample.delay", 1, "wait-ticks"}, error)) { std::cerr << error << '\n'; return 1; }
    auto delayed = graph;
    delayed.nodes.insert(delayed.nodes.begin() + 1, {"delay", "wait-ticks", {}, 1,
        project::QuestExtensionReference{"native.sample.delay", 1}});
    delayed.edges[0].to.node = "delay";
    delayed.edges.push_back({"finish", {"delay", "next"}, {"end", "in"}});
    if (run.configure({{delayed.id, delayed}}, error) ||
        !run.configure({{delayed.id, delayed}}, error, std::nullopt, nodes) ||
        !run.start(delayed.id, {}, id, error) || !run.step({}, error) ||
        !run.step({}, error) || run.find(id)->status != runtime::QuestStatus::Completed) {
        std::cerr << error << '\n'; return 1;
    }
    return 0;
}

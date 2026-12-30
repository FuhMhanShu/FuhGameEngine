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
    return 0;
}

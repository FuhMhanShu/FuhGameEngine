#include <fuhgame/runtime/quest_host.hpp>
#include <iostream>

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
    return failures ? 1 : 0;
}

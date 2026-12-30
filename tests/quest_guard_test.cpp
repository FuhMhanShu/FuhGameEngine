#include <fuhgame/runtime/quest_host.hpp>

#include <algorithm>
#include <iostream>

using namespace fuhgame;
using namespace fuhgame::project;
using namespace fuhgame::runtime;
using fuhglgraphics::io::Json;

int main() {
    std::string error;
#define CHECK(test) do { if (!(test)) { std::cerr << __LINE__ << ": " << #test << " (" << error << ")\n"; return 1; } } while (false)
    QuestGraph graph;
    CHECK(decodeQuestGraph(R"({
        "formatVersion":1,"id":"reputation","revision":1,
        "nodes":[{"id":"begin","kind":"start"},{"id":"check","kind":"guard",
          "condition":{"formatVersion":1,"root":{"kind":"compare","type":"integer","operator":"ge",
            "left":{"fact":{"namespace":"narrative","query":"integer","scope":{"kind":"game","id":"","level":"","placement":"","owner":""},"subject":"reputation"}},
            "right":{"literal":5}}}},
          {"id":"accepted","kind":"complete"},{"id":"rejected","kind":"fail"},{"id":"diagnostic","kind":"cancel"}],
        "edges":[{"id":"entry","from":{"node":"begin","port":"next"},"to":{"node":"check","port":"in"}},
          {"id":"yes","from":{"node":"check","port":"true"},"to":{"node":"accepted","port":"in"}},
          {"id":"no","from":{"node":"check","port":"false"},"to":{"node":"rejected","port":"in"}},
          {"id":"err","from":{"node":"check","port":"error"},"to":{"node":"diagnostic","port":"in"}}]
    })", graph, error));
    std::string encoded, first, second;
    CHECK(encodeQuestGraph(graph, encoded, error));
    QuestGraph roundtrip;
    CHECK(decodeQuestGraph(encoded, roundtrip, error));
    CHECK(questGraphFingerprint(graph, first, error));
    std::reverse(roundtrip.nodes.begin(), roundtrip.nodes.end());
    CHECK(questGraphFingerprint(roundtrip, second, error) && first == second);
    auto changed = graph;
    changed.nodes[1].condition->obj.at("root").obj.at("right").obj.at("literal").number = 6;
    CHECK(questGraphFingerprint(changed, second, error) && first != second);
    auto invalid = graph;
    invalid.nodes[1].condition.reset();
    CHECK(!validateQuestGraph(invalid, error));
    invalid = graph;
    invalid.edges.pop_back();
    CHECK(!validateQuestGraph(invalid, error));
    invalid = graph;
    invalid.nodes[0].condition = graph.nodes[1].condition;
    CHECK(!validateQuestGraph(invalid, error));

    QuestHost host;
    Manifest manifest;
    CHECK(host.configure({{graph.id, graph}}, manifest, error));
    CHECK(host.hasFactDependencies() && host.runtime().guardDependencies().size() == 1);
    CHECK(!host.setFactDependencies("quest-guards", {}, error));
    const auto address = host.runtime().guardDependencies().front();
    FactResult fact = FactResult::missing(FactStatus::Unavailable);
    const FactReader reader = [&](const FactAddress& requested) {
        return !FactAddressLess{}(requested, address) && !FactAddressLess{}(address, requested) ? fact : FactResult::missing(FactStatus::InvalidAddress);
    };
    const ConditionTypeLookup types = [](const FactAddress&) { return QuestValueKind::Integer; };
    std::uint64_t id = 0;
    CHECK(host.start(graph.id, {}, id, error));
    CHECK(host.fixedWorldTick(true, error, reader, {}, types));
    CHECK(host.runtime().find(id)->status == QuestStatus::Waiting);
    CHECK(host.fixedWorldTick(false, error, reader) && host.runtime().tick() == 1);
    CHECK(host.fixedWorldTick(true, error, reader, {}, types));
    CHECK(host.runtime().find(id)->status == QuestStatus::Waiting && host.runtime().find(id)->waitUntil == 3);
    const auto snapshot = host.runtime().snapshot();
    QuestRuntime restored;
    CHECK(restored.configure({{graph.id, graph}}, error) && restored.restore(snapshot, error));
    QuestRuntime changedRuntime;
    CHECK(changedRuntime.configure({{graph.id, changed}}, error) && !changedRuntime.restore(snapshot, error));
    Json scalar;
    scalar.type = Json::Type::Number;
    scalar.number = 5;
    fact = FactResult::known(scalar);
    CHECK(host.fixedWorldTick(true, error, reader, {}, types));
    CHECK(host.factChanges().size() == 1 && host.runtime().find(id)->status == QuestStatus::Completed);
    CHECK(restored.step({}, error, reader, types) && restored.find(id)->status == QuestStatus::Completed);
    scalar.number = 4;
    fact = FactResult::known(scalar);
    CHECK(host.start(graph.id, {}, id, error));
    CHECK(host.fixedWorldTick(true, error, reader, {}, types) && host.fixedWorldTick(true, error, reader, {}, types));
    CHECK(host.runtime().find(id)->status == QuestStatus::Failed && host.runtime().find(id)->activeNode == "rejected");
    CHECK(host.start(graph.id, {}, id, error));
    const ConditionTypeLookup wrongType = [](const FactAddress&) { return QuestValueKind::Number; };
    CHECK(host.fixedWorldTick(true, error, reader, {}, wrongType) && host.fixedWorldTick(true, error, reader, {}, wrongType));
    CHECK(host.runtime().find(id)->activeNode == "diagnostic");
    CHECK(std::any_of(host.runtime().trace().begin(), host.runtime().trace().end(),
        [&](const auto& entry) { return entry.instance == id && entry.event == "guard-error"; }));
    CHECK(!host.configure({{graph.id, invalid}}, manifest, error) && host.runtime().find(id));
    return 0;
}

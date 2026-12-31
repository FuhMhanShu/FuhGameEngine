#include <fuhgame/runtime/quest_host.hpp>
#include <fuhgame/runtime/condition_native_adapter.hpp>
#include <fuhgame/editor/quest_draft.hpp>
#include <stdexcept>
#include <filesystem>
#include <fstream>
#include <random>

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
    // Manifest-selected registry metadata and callbacks are separated.
    // The portable graph can roundtrip without a linked native module, but
    // project validation and runtime execution must resolve the exact schema.
    auto nativeGraph = graph;
    auto& condition = *nativeGraph.nodes[1].condition;
    const auto factOperand = condition.at("root").at("left");
    CHECK(fuhglgraphics::io::parseJson(R"({"kind":"predicate","id":"native.demo.threshold","version":2,
        "arguments":{"actual":{"literal":0},"minimum":{"literal":5}}})", condition.obj.at("root")));
    condition.obj.at("root").obj.at("arguments").obj["actual"] = factOperand;
    CHECK(encodeQuestGraph(nativeGraph, encoded, error) && decodeQuestGraph(encoded, roundtrip, error));
    CHECK(!validateQuestExtensions(roundtrip, {}, error));
    ConditionDocument standalone;
    CHECK(!decodeConditionValue(condition, standalone, error)); // strict standalone API unchanged
    NativeModule module;
    module.id = "native.demo";
    unsigned calls = 0;
    bool throwCallback = false;
    const ConditionPredicateDescriptor threshold{"native.demo.threshold", 2,
        {{"actual", QuestValueKind::Integer}, {"minimum", QuestValueKind::Integer}}};
    module.conditionPredicates = {{threshold, [&](const auto& args) {
        ++calls;
        if (throwCallback) throw std::runtime_error("test failure");
        return args.at("actual").number >= args.at("minimum").number;
    }}};
    NativeModuleCatalog modules;
    CHECK(modules.add(module, error));
    QuestNodeRegistry metadata;
    CHECK(modules.questNodes(manifest, metadata, error) && metadata.conditionSchemas().descriptors().empty());
    manifest.modules = {"native.demo"};
    ConditionRegistry predicates;
    CHECK(modules.questNodes(manifest, metadata, error) && buildConditionRegistry(modules, manifest, predicates, error));
    CHECK(metadata.conditionSchemas().find(threshold.id) && calls == 0);
    CHECK(validateQuestExtensions(roundtrip, metadata, error));
    auto badPredicate = nativeGraph;
    badPredicate.nodes[1].condition->obj.at("root").obj.at("version").number = 1;
    CHECK(validateQuestGraph(badPredicate, error) && !validateQuestExtensions(badPredicate, metadata, error));
    badPredicate = nativeGraph;
    badPredicate.nodes[1].condition->obj.at("root").obj.at("arguments").obj.erase("minimum");
    CHECK(validateQuestGraph(badPredicate, error) && !validateQuestExtensions(badPredicate, metadata, error));
    badPredicate = nativeGraph;
    auto& literal = badPredicate.nodes[1].condition->obj.at("root").obj.at("arguments").obj.at("minimum").obj.at("literal");
    literal.type = Json::Type::Bool;
    CHECK(validateQuestGraph(badPredicate, error) && !validateQuestExtensions(badPredicate, metadata, error));
    CHECK(!host.configure({{graph.id, nativeGraph}}, manifest, error, metadata) && host.runtime().find(id));
    ConditionRegistry incompatible;
    auto wrongSchema = threshold;
    wrongSchema.parameters["minimum"] = QuestValueKind::Number;
    CHECK(incompatible.add(wrongSchema, [](const auto&) { return true; }, error));
    CHECK(!host.configure({{graph.id, nativeGraph}}, manifest, error, metadata, {}, incompatible));
    CHECK(host.configure({{graph.id, nativeGraph}}, manifest, error, metadata, {}, predicates));
    CHECK(calls == 0 && host.runtime().guardDependencies().size() == 1);
    CHECK(host.start(graph.id, {}, id, error));
    fact = FactResult::missing(FactStatus::Unavailable);
    CHECK(host.fixedWorldTick(true, error, reader, {}, types));
    CHECK(host.fixedWorldTick(true, error, reader, {}, types) && calls == 0);
    scalar.number = 5; fact = FactResult::known(scalar);
    CHECK(host.fixedWorldTick(true, error, reader, {}, types) && calls == 1);
    CHECK(host.runtime().find(id)->status == QuestStatus::Completed);
    scalar.number = 4; fact = FactResult::known(scalar);
    CHECK(host.start(graph.id, {}, id, error));
    CHECK(host.fixedWorldTick(true, error, reader, {}, types));
    CHECK(host.fixedWorldTick(true, error, reader, {}, types) && calls == 2);
    CHECK(host.runtime().find(id)->activeNode == "rejected");
    throwCallback = true;
    CHECK(host.start(graph.id, {}, id, error));
    CHECK(host.fixedWorldTick(true, error, reader, {}, types));
    CHECK(host.fixedWorldTick(true, error, reader, {}, types) && calls == 3);
    CHECK(host.runtime().find(id)->activeNode == "diagnostic");

    // MCP discovers only selected metadata, and validates authored data
    // without executing any callback.
    editor::QuestDraft draft;
    Json arguments, response;
    CHECK(fuhglgraphics::io::parseJson("{}", arguments));
    CHECK(draft.call({}, manifest, metadata, "quest_node_catalog", arguments, response, error));
    const auto guard = std::find_if(response.arr.begin(), response.arr.end(),
        [](const auto& node) { return node.at("kind").str == "guard"; });
    CHECK(guard != response.arr.end() && guard->at("predicates").size() == 1);
    CHECK(guard->at("predicates").arr.front().at("parameters").at("actual").str == "integer");
    Json definition;
    CHECK(fuhglgraphics::io::parseJson(encoded, definition));
    arguments.obj["definition"] = definition;
    CHECK(draft.call({}, manifest, metadata, "quest_validate", arguments, response, error));
    CHECK(!draft.call({}, manifest, {}, "quest_validate", arguments, response, error) && calls == 3);
    // Real project loading, not merely the context-free graph parser.
    namespace fs = std::filesystem;
    struct TemporaryDirectory {
        fs::path path;
        ~TemporaryDirectory() { std::error_code ignored; fs::remove_all(path, ignored); }
    } folder{fs::temp_directory_path() / ("fuhgame-native-guard-" + std::to_string(std::random_device{}()))};
    CHECK(fs::create_directory(folder.path));
    manifest.projectId = "guard-test"; manifest.name = "Guard test"; manifest.engineVersion = "1";
    manifest.game = "game.json";
    manifest.assets.push_back({graph.id, "guard.quest.json", {}, {}, {}});
    std::ofstream(folder.path / manifest.game) << R"({"formatVersion":1})";
    std::ofstream(folder.path / "guard.quest.json") << encoded;
    QuestCatalog loaded;
    CHECK(!loadQuestCatalog(folder.path, manifest, loaded, error) && loaded.empty());
    CHECK(loadQuestCatalog(folder.path, manifest, loaded, error, metadata) && loaded.count(graph.id));
    CHECK(!loadQuestCatalog(folder.path, manifest, loaded, error) && loaded.count(graph.id));
    CHECK(calls == 3);

    return 0;
}

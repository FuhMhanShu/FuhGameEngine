#include <fuhgame/project/quest_graph.hpp>
#include <fuhgame/runtime/quest_instance.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>

using namespace fuhgame;
using fuhglgraphics::io::Json;
namespace fs = std::filesystem;
namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << #condition << '\n'; ++failures; } } while (false)

const std::string source = R"({
    "formatVersion":1,"id":"delivery","revision":2,
    "nodes":[{"id":"begin","kind":"start"},{"id":"finish","kind":"complete"}],
    "edges":[{"id":"route","from":{"node":"begin","port":"next"},"to":{"node":"finish","port":"in"}}],
    "parameters":[{"id":"target","type":"asset-id"},{"id":"count","type":"integer","default":3}],
    "locals":[{"id":"ready","type":"boolean","default":false}]
})";

Json parse(const std::string& value) {
    Json result;
    CHECK(fuhglgraphics::io::parseJson(value, result));
    return result;
}
struct TemporaryDirectory {
    fs::path path;
    ~TemporaryDirectory() { if (!path.empty()) { std::error_code ignored; fs::remove_all(path, ignored); } }
};
bool makeDirectory(TemporaryDirectory& result) {
    std::error_code error;
    for (int attempt = 0; attempt < 100; ++attempt) {
        const auto candidate = fs::temp_directory_path() / ("fuhgame-quest-test-" + std::to_string(attempt));
        if (fs::create_directory(candidate, error)) { result.path = candidate; return true; }
        if (error && error != std::errc::file_exists) return false;
    }
    return false;
}
void write(const fs::path& path, const std::string& data) {
    std::ofstream file(path, std::ios::binary);
    file << data;
    CHECK(file.good());
}
} // namespace

int main() {
    std::string error, encoded, again;
    project::QuestGraph graph;
    if (!project::decodeQuestGraph(source, graph, error)) { std::cerr << error << '\n'; return 1; }
    CHECK(graph.id == "delivery" && graph.revision == 2 && graph.nodes.size() == 2);
    CHECK(project::questNodeDescriptors().size() == 21);
    CHECK(project::questNodeDescriptor("start")->outputs[0].id == "next");
    CHECK(project::questNodeDescriptor("future") == nullptr);
    CHECK(project::encodeQuestGraph(graph, encoded, error));
    project::QuestGraph roundtrip;
    CHECK(project::decodeQuestGraph(encoded, roundtrip, error));
    CHECK(project::encodeQuestGraph(roundtrip, again, error) && encoded == again);
    auto failed = graph;
    failed.nodes[1].kind = "fail";
    CHECK(project::validateQuestGraph(failed, error)); // alternate terminal, not a game loss

    // A failed decode or encode never replaces the caller's prior output.
    const auto reject = [&](const std::string& text) {
        CHECK(!project::decodeQuestGraph(text, roundtrip, error) && !error.empty());
        CHECK(roundtrip.id == "delivery" && roundtrip.revision == 2);
    };
    reject("{}");
    reject(source + "{}");
    reject(std::string(project::QuestGraph::maxDocumentBytes + 1, ' '));
    auto invalid = parse(source);
    invalid.obj["formatVersion"] = parse("2");
    reject(fuhglgraphics::io::writeJson(invalid));
    invalid = parse(source);
    invalid.obj["revision"] = parse("1.5");
    reject(fuhglgraphics::io::writeJson(invalid));
    invalid = parse(source);
    invalid.obj["revision"] = parse("2147483648");
    reject(fuhglgraphics::io::writeJson(invalid));
    invalid = parse(source);
    invalid.obj["extra"] = parse("true");
    reject(fuhglgraphics::io::writeJson(invalid));
    reject(R"({"id":"first","\u0069d":"second"})");

    const auto badGraph = [&](const project::QuestGraph& bad) {
        std::string preserved = "previous";
        CHECK(!project::validateQuestGraph(bad, error) && !error.empty());
        CHECK(!project::encodeQuestGraph(bad, preserved, error) && preserved == "previous");
    };
    auto bad = graph;
    bad.nodes[1].id = "begin"; badGraph(bad);
    bad = graph; bad.nodes[1].kind = "start"; badGraph(bad);
    bad = graph; bad.nodes[1].kind = "dialogue"; badGraph(bad);
    bad = graph; bad.edges[0].from.port = "in"; badGraph(bad);
    bad = graph; bad.edges[0].to.node = "unknown"; badGraph(bad);
    bad = graph; bad.edges.push_back(bad.edges[0]); badGraph(bad);
    bad = graph; auto extraEdge = bad.edges[0]; extraEdge.id = "route2"; bad.edges.push_back(extraEdge); badGraph(bad);
    bad = graph; bad.nodes.push_back({"unreachable", "fail"}); badGraph(bad);
    bad = graph; bad.edges.clear(); badGraph(bad);
    bad = graph; bad.edges[0].to = {"begin", "in"}; badGraph(bad);
    bad = graph; bad.nodes.resize(project::QuestGraph::maxNodes + 1); badGraph(bad);
    bad = graph; bad.edges.resize(project::QuestGraph::maxEdges + 1); badGraph(bad);
    bad = graph; bad.locals.resize(project::QuestGraph::maxDeclarations + 1); badGraph(bad);
    bad = graph; bad.locals[0].id = "count"; badGraph(bad);
    bad = graph; bad.locals[0].defaultValue.reset(); badGraph(bad);
    bad = graph; bad.parameters[1].defaultValue = parse("1.5"); badGraph(bad);
    bad = graph; bad.parameters[1].defaultValue = parse("9007199254740992"); badGraph(bad);
    bad = graph; bad.parameters[1].defaultValue->number = std::numeric_limits<double>::infinity(); badGraph(bad);
    bad = graph; bad.parameters[1].kind = project::QuestValueKind::String; badGraph(bad);

    std::set<std::string> assets{"crate"};
    auto withReference = graph;
    withReference.parameters[0].defaultValue = parse("\"missing\"");
    CHECK(project::validateQuestGraph(withReference, error)); // context-free format validation
    CHECK(!project::validateQuestGraph(withReference, error, &assets));
    withReference.parameters[0].defaultValue = parse("\"crate\"");
    CHECK(project::validateQuestGraph(withReference, error, &assets));

    runtime::QuestInstance first, second;
    const runtime::QuestBindings inputs{{"target", parse("\"crate\"")}};
    CHECK(runtime::createQuestInstance(graph, 1, inputs, first, error, &assets));
    CHECK(runtime::createQuestInstance(graph, 2, inputs, second, error, &assets));
    CHECK(first.id == 1 && second.id == 2 && first.graphRevision == 2 && first.activeNode == "begin");
    CHECK(first.status == runtime::QuestStatus::Running && first.parameters.at("count").asInt() == 3);
    first.locals.at("ready").boolean = true;
    CHECK(!second.locals.at("ready").asBool() && !graph.locals[0].defaultValue->asBool());
    CHECK(!runtime::createQuestInstance(graph, 3, {}, first, error) && first.id == 1);
    CHECK(!runtime::createQuestInstance(graph, 0, inputs, first, error) && first.id == 1);
    CHECK(!runtime::createQuestInstance(graph, 3, {{"target", parse("\"unknown\"")}}, first, error, &assets));
    CHECK(!runtime::createQuestInstance(graph, 3, {{"target", parse("\"crate\"")}, {"other", parse("true")}}, first, error));

    TemporaryDirectory folder;
    if (!makeDirectory(folder)) return 1;
    project::Manifest manifest;
    manifest.projectId = "test"; manifest.name = "Test"; manifest.engineVersion = "1";
    project::QuestCatalog catalog;
    CHECK(project::loadQuestCatalog(folder.path, manifest, catalog, error) && catalog.empty());
    manifest.assets.push_back({"delivery", "flow.QUEST.JSON", {}, {}, {}});
    write(folder.path / "flow.QUEST.JSON", source);
    CHECK(project::isQuestPath(manifest.assets[0].path) && !project::isQuestPath("story.json"));
    CHECK(!project::loadQuestCatalog(folder.path, manifest, catalog, error));
    manifest.game = "game.json";
    CHECK(!project::loadQuestCatalog(folder.path, manifest, catalog, error));
    write(folder.path / "game.json", R"({"formatVersion":1})");
    CHECK(project::loadQuestCatalog(folder.path, manifest, catalog, error) && catalog.count("delivery") == 1);
    CHECK(project::assetCategory(manifest.assets[0]) == "quests");
    manifest.assets[0].id = "wrong-id";
    CHECK(!project::loadQuestCatalog(folder.path, manifest, catalog, error) && catalog.count("delivery") == 1);
    manifest.assets[0].id = "delivery";
    write(folder.path / "flow.QUEST.JSON", "{");
    CHECK(!project::loadQuestCatalog(folder.path, manifest, catalog, error) && catalog.count("delivery") == 1);
    write(folder.path / "flow.QUEST.JSON", encoded);
    manifest.assets[0].path = "../flow.QUEST.JSON";
    CHECK(!project::loadQuestCatalog(folder.path, manifest, catalog, error));
    manifest.assets[0].path = "absent.quest.json";
    CHECK(!project::loadQuestCatalog(folder.path, manifest, catalog, error));
    manifest.assets[0].path = "flow.QUEST.JSON";
    manifest.assets.push_back({"second", "second.quest.json", {}, {}, {}});
    write(folder.path / "second.quest.json", "{");
    CHECK(!project::loadQuestCatalog(folder.path, manifest, catalog, error) && catalog.size() == 1);
    manifest.assets.pop_back();
    withReference.id = "delivery";
    CHECK(project::encodeQuestGraph(withReference, again, error));
    write(folder.path / "flow.QUEST.JSON", again);
    CHECK(!project::loadQuestCatalog(folder.path, manifest, catalog, error));
    manifest.assets.push_back({"crate", "crate.json", {}, {}, {}});
    CHECK(project::loadQuestCatalog(folder.path, manifest, catalog, error));
    // File loading resolves native requirements; a context-free codec alone
    // must not authorize native execution or replace a valid loaded catalog.
    const std::string nativeSource = R"({"formatVersion":1,"id":"delivery","revision":2,
"nodes":[{"id":"begin","kind":"start"},{"id":"wait","kind":"wait-ticks","ticks":1,"extension":{"id":"native.demo.delay","version":1}},{"id":"finish","kind":"complete"}],
"edges":[{"id":"a","from":{"node":"begin","port":"next"},"to":{"node":"wait","port":"in"}},
{"id":"b","from":{"node":"wait","port":"next"},"to":{"node":"finish","port":"in"}}]})";
    write(folder.path / "flow.QUEST.JSON", nativeSource);
    CHECK(!project::loadQuestCatalog(folder.path, manifest, catalog, error) && catalog.count("delivery") == 1);
    project::QuestNodeRegistry wrongKind;
    CHECK(wrongKind.add({"native.demo.delay", 1, "objective"}, error));
    CHECK(!project::loadQuestCatalog(folder.path, manifest, catalog, error, wrongKind));
    project::QuestNodeRegistry selected;
    CHECK(selected.add({"native.demo.delay", 1, "wait-ticks"}, error));
    CHECK(project::loadQuestCatalog(folder.path, manifest, catalog, error, selected) &&
          catalog.at("delivery").nodes[1].extension->id == "native.demo.delay");
    auto malformed = nativeSource;
    malformed.replace(malformed.find("\"version\":1"), std::string("\"version\":1").size(), "\"version\":1.5");
    project::QuestGraph nativeGraph;
    CHECK(!project::decodeQuestGraph(malformed, nativeGraph, error));
    malformed = nativeSource;
    malformed.replace(malformed.find("\"version\":1"), std::string("\"version\":1").size(), "\"version\":1,\"extra\":true");
    CHECK(!project::decodeQuestGraph(malformed, nativeGraph, error));
    manifest.assets.clear();
    CHECK(project::loadQuestCatalog(folder.path, manifest, catalog, error) && catalog.empty());
    return failures == 0 ? 0 : 1;
}


#include <fuhgame/editor/quest_draft.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>

using namespace fuhgame;
using fuhglgraphics::io::Json;
namespace fs = std::filesystem;
namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << #condition << " (" << error << ")\n"; ++failures; } } while (false)
struct TemporaryDirectory {
    fs::path path;
    ~TemporaryDirectory() { std::error_code ignored; fs::remove_all(path, ignored); }
};
std::string read(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
void write(const fs::path& path, const std::string& value) {
    std::ofstream(path, std::ios::binary) << value;
}
}
int main() {
    std::string error;
    TemporaryDirectory temporary{fs::temp_directory_path() / ("fuhgame-quest-draft-" + std::to_string(std::random_device{}()))};
    if (!fs::create_directory(temporary.path)) return 1;
    project::Manifest manifest, staged;
    manifest.projectId = "test"; manifest.name = "Test"; manifest.engineVersion = "1";
    project::QuestNodeRegistry nodes;
    CHECK(nodes.add({"native.sample.delay", 2, "wait-ticks"}, error));
    CHECK(!editor::QuestDraft::createTemplate(temporary.path, manifest, nodes, "test-quest", staged, error));
    manifest.game = "game.json";
    write(temporary.path / manifest.game, R"({"formatVersion":1})");
    CHECK(project::saveManifest(temporary.path, manifest, error));
    CHECK(!editor::QuestDraft::createTemplate(temporary.path, manifest, nodes, "../bad", staged, error));
    CHECK(editor::QuestDraft::createTemplate(temporary.path, manifest, nodes, "test-quest", staged, error));
    if (staged.assets.size() != 1) return 1;
    auto path = temporary.path / staged.assets.front().path;
    const auto original = read(path);
    CHECK(!original.empty() && manifest.assets.empty());
    CHECK(!editor::QuestDraft::createTemplate(temporary.path, manifest, nodes, "test-quest", staged, error));
    CHECK(read(path) == original && staged.assets.size() == 1);
    manifest = staged;
    CHECK(project::saveManifest(temporary.path, manifest, error));
    editor::QuestDraft draft;
    Json response;
    const auto call = [&](const std::string& command, const std::string& args = "{}") {
        Json arguments;
        return fuhglgraphics::io::parseJson(args, arguments) &&
               draft.call(temporary.path, manifest, nodes, command, arguments, response, error);
    };
    CHECK(call("quest_list") && response.size() == 1);
    CHECK(call("quest_node_catalog") && response.size() == project::questNodeDescriptors().size() + 1);
    bool actionMetadata = false;
    for (const auto& descriptor : response.arr)
        if (descriptor.at("kind").str == "action")
            actionMetadata = descriptor.at("fields").arr[0].at("kind").str == "action-invocation" &&
                descriptor.at("actions").size() == project::builtinActionCount;
    CHECK(actionMetadata);
    CHECK(call("quest_open", R"({"asset":"test-quest"})") && !draft.dirty());
    CHECK(call("quest_validate") && response.at("valid").asBool());
    const auto actionBatch = R"({"operations":[
        {"op":"node_add","node":{"id":"reward","kind":"action","action":{"id":"engine.legacy.item.give","version":1,"arguments":{"id":"coin","value":2}}}},
        {"op":"edge_replace","edge":{"id":"next","from":{"node":"start","port":"next"},"to":{"node":"reward","port":"in"}}},
        {"op":"edge_add","edge":{"id":"applied","from":{"node":"reward","port":"applied"},"to":{"node":"complete","port":"in"}}},
        {"op":"edge_add","edge":{"id":"rejected","from":{"node":"reward","port":"rejected"},"to":{"node":"complete","port":"in"}}},
        {"op":"edge_add","edge":{"id":"error","from":{"node":"reward","port":"error"},"to":{"node":"complete","port":"in"}}}]})";
    CHECK(call("quest_batch", actionBatch) && draft.dirty());
    CHECK(!call("quest_batch", R"({"operations":[{"op":"node_replace","node":{"id":"reward","kind":"action","action":{"id":"engine.legacy.item.give","version":1,"arguments":{"id":"coin","value":1.5}}}}]})"));
    CHECK(call("quest_undo") && !draft.dirty());
    CHECK(call("quest_redo") && draft.dirty());
    CHECK(call("quest_undo") && !draft.dirty());

    CHECK(!call("quest_batch", R"({"operations":[{"op":"node_add","node":{"id":"delay","kind":"wait-ticks","ticks":2}}]})"));
    CHECK(!draft.dirty() && read(path) == original);
    const auto batch = R"({"operations":[
        {"op":"node_add","node":{"id":"delay","kind":"wait-ticks","ticks":2,"extension":{"id":"native.sample.delay","version":2}}},
        {"op":"edge_replace","edge":{"id":"next","from":{"node":"start","port":"next"},"to":{"node":"delay","port":"in"}}},
        {"op":"edge_add","edge":{"id":"finish","from":{"node":"delay","port":"next"},"to":{"node":"complete","port":"in"}}}]})";
    CHECK(call("quest_batch", batch) && draft.dirty() && response.at("canUndo").asBool());
    const auto edited = fuhglgraphics::io::writeJson(response.at("definition"), 0);
    CHECK(read(path) == original);
    CHECK(!call("quest_close", R"({"discard":false})"));
    CHECK(!call("quest_open", R"({"asset":"test-quest"})"));
    CHECK(!call("quest_batch", R"({"operations":[{"op":"set_revision","revision":2},{"op":"edge_remove","id":"missing"}]})"));
    CHECK(call("quest_inspect") && fuhglgraphics::io::writeJson(response.at("definition"), 0) == edited);
    CHECK(call("quest_undo") && !draft.dirty() && response.at("canRedo").asBool());
    CHECK(call("quest_batch", R"({"operations":[{"op":"set_revision","revision":1}]})") && response.at("canRedo").asBool());
    CHECK(call("quest_redo") && draft.dirty());
    CHECK(!call("quest_batch", R"({"operations":[{"op":"node_replace","node":{"id":"delay","kind":"wait-ticks","ticks":2,"extension":{"id":"native.sample.delay","version":1}}}]})"));
    CHECK(call("quest_save") && !draft.dirty() && read(path) != original);
    const auto saved = read(path);
    CHECK(call("quest_undo") && draft.dirty() && read(path) == saved);
    CHECK(call("quest_redo") && !draft.dirty());
    CHECK(call("quest_batch", R"({"operations":[{"op":"set_revision","revision":3}]})"));
    write(path, saved + "\n");
    CHECK(!call("quest_save") && draft.dirty() && read(path) == saved + "\n");
    CHECK(call("quest_close", R"({"discard":true})") && !draft.dirty());
    CHECK(call("quest_open", R"({"asset":"test-quest"})") && !draft.dirty());
    auto changedManifest = manifest;
    changedManifest.modules.push_back("native.external");
    CHECK(project::saveManifest(temporary.path, changedManifest, error));
    CHECK(call("quest_batch", R"({"operations":[{"op":"set_revision","revision":4}]})"));
    CHECK(!call("quest_save") && draft.dirty());
    CHECK(project::saveManifest(temporary.path, manifest, error));
    CHECK(call("quest_close", R"({"discard":true})"));
    CHECK(call("quest_open", R"({"asset":"test-quest"})"));
    for (std::size_t n = 0; n < editor::QuestDraft::historyLimit + 2; ++n)
        CHECK(call("quest_batch", "{\"operations\":[{\"op\":\"set_revision\",\"revision\":" + std::to_string(n + 10) + "}]}"));
    for (std::size_t n = 0; n < editor::QuestDraft::historyLimit; ++n) CHECK(call("quest_undo"));
    CHECK(!call("quest_undo"));
    CHECK(read(path) == saved + "\n");
    return failures ? 1 : 0;
}


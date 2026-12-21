#include <fuhgame/editor/effect_draft.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>

using namespace fuhgame;
using fuhglgraphics::io::Json;
namespace fs = std::filesystem;

int main() {
    const auto root = fs::temp_directory_path() / ("fuhgame-draft-unit-" + std::to_string(std::random_device{}()));
    std::error_code ec;
    if (!fs::create_directory(root, ec)) return 1;
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ignored; fs::remove_all(path, ignored); } } cleanup{root};
    project::Manifest manifest;
    manifest.projectId = "draft-unit"; manifest.name = "Draft unit"; manifest.engineVersion = "1";
    manifest.assets = {{"spark", "spark.vfx.json", {}, {}, {}}, {"other", "other.vfx.json", {}, {}, {}}};
    project::EffectDefinition initial;
    initial.name = "Spark";
    project::EffectLayer layer; layer.id = "particles"; initial.layers.push_back(layer);
    std::string error;
    if (!project::saveManifest(root, manifest, error) ||
        !project::saveEffectDefinition(root, manifest, "spark", initial, error) ||
        !project::saveEffectDefinition(root, manifest, "other", initial, error)) {
        std::cerr << error << '\n'; return 1;
    }
    editor::EffectDraft draft;
    Json reply;
    const auto call = [&](const char* name, const std::string& text = "{}") {
        Json args;
        return fuhglgraphics::io::parseJson(text, args, &error) &&
               draft.call(root, manifest, name, args, reply, error);
    };
    const auto patch = [&](int size) {
        return call("effect_patch_layer", "{\"layer\":\"particles\",\"changes\":{\"size\":" +
                    std::to_string(size) + "}}");
    };
    int failures = 0;
    #define CHECK(condition) do { if (!(condition)) { std::cerr << "FAIL " << __LINE__ << ": " << #condition << " (" << error << ")\n"; ++failures; } } while (0)
    CHECK(call("effect_open", R"({"asset":"spark"})") && !draft.dirty());
    CHECK(patch(2) && draft.dirty());
    CHECK(!call("effect_open", R"({"asset":"other"})") && !call("effect_close", R"({"discard":false})"));
    CHECK(!patch(0) && !call("effect_patch_layer", R"({"layer":"particles","changes":{"asset":"missing"}})"));
    CHECK(call("effect_undo") && !draft.dirty());
    CHECK(patch(1) && reply.at("canRedo").asBool(false)); // no-op retains redo
    CHECK(call("effect_redo") && draft.dirty());
    CHECK(patch(3) && call("effect_undo") && patch(4) && !reply.at("canRedo").asBool(true));
    for (int size = 5; size < 45; ++size) CHECK(patch(size));
    for (std::size_t step = 0; step < editor::EffectDraft::historyLimit; ++step) CHECK(call("effect_undo"));
    CHECK(!call("effect_undo"));
    for (std::size_t step = 0; step < editor::EffectDraft::historyLimit; ++step) CHECK(call("effect_redo"));
    CHECK(!call("effect_redo"));
    project::EffectDefinition fromDisk;
    CHECK(project::loadEffectDefinition(root, manifest, "spark", fromDisk, error) && fromDisk == initial);
    CHECK(call("effect_save") && !draft.dirty());
    CHECK(project::loadEffectDefinition(root, manifest, "spark", fromDisk, error) && fromDisk.layers[0].size == 44);
    CHECK(patch(45));
    { std::ofstream out(root / "spark.vfx.json", std::ios::binary | std::ios::app); out << '\n'; }
    CHECK(!call("effect_save") && draft.dirty());
    CHECK(call("effect_close", R"({"discard":true})") && !draft.dirty());
    CHECK(call("effect_open", R"({"asset":"spark"})") && patch(46));
    project::Manifest changed = manifest; changed.assets[0].path = "external.vfx.json";
    CHECK(project::saveManifest(root, changed, error));
    CHECK(!call("effect_save") && !fs::exists(root / "external.vfx.json"));
    CHECK(project::saveManifest(root, manifest, error));
    CHECK(call("effect_close", R"({"discard":true})"));
    std::cout << (failures ? "Effect draft failed" : "Effect draft: validation, bounded history, no-op/redo, persistence and conflicts passed") << '\n';
    return failures ? 1 : 0;
}

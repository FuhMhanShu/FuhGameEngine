// An independent CMake project links this file against the installed SDK.
// The engine source tree and private headers are not used by the game.
#include <fuhgame/editor/session.hpp>
#include <fuhgame/core/version.hpp>
#include <fuhgame/project/native_modules.hpp>
#include <fuhgame/project/project_export.hpp>
#include <fuhgame/runtime/play_session.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <random>
#include <stdexcept>
#include <vector>

using namespace fuhgame;
using fuhglgraphics::io::Json;
namespace fs = std::filesystem;

namespace {
struct Counter { int ticks; };

/// The test observer lives outside the session solely to verify its output.
/// The actual gameplay state is the Counter component on each authored entity.
project::NativeModule counterModule(const std::shared_ptr<std::vector<int>>& observations) {
    Json initial;
    initial.type = Json::Type::Number;
    initial.number = 5;
    project::NativeModule module;
    module.id = "native.example-counter";
    module.components.push_back({{"example.counter", 1, {{"initial", project::FieldKind::Integer, initial, 0.0, 100.0}}},
        [](entity::Registry& registry, entity::Entity handle, const Json& fields, std::string&) {
            return registry.emplace<Counter>(handle, Counter{int(fields.at("initial").number)}) != nullptr;
        }});
    module.systems.push_back({{"example.count-tick", entity::Phase::Fixed, 0, {entity::ComponentAccess::write<Counter>()}},
        [observations](entity::Registry& registry, const entity::SystemStep&) {
            registry.each<Counter>([&](entity::Entity, Counter& counter) {
                observations->push_back(++counter.ticks);
            });
        }});
    module.readout = [](const entity::Registry& registry) {
        std::vector<std::string> lines;
        registry.each<Counter>([&](entity::Entity, const Counter& counter) {
            lines.push_back("Ticks: " + std::to_string(counter.ticks));
        });
        return lines;
    };
    return module;
}

// A fresh test fixture is generated entirely from the public SDK plus an
// authored prefab. Never delete a directory unless this test created it.
struct Fixture {
    fs::path root;
    ~Fixture() {
        std::error_code error;
        if (!root.empty()) fs::remove_all(root, error);
    }
};
} // namespace

int main() {
    std::string error;
#define CHECK(condition) do { if (!(condition)) { std::cerr << "FAIL " << __LINE__ << ": " << #condition << " (" << error << ")\n"; return 1; } } while (false)
    Fixture fixture;
    auto candidate = fs::temp_directory_path() / ("fuhgame-native-module-" + std::to_string(std::random_device{}()));
    CHECK(fs::create_directory(candidate));
    fixture.root = candidate;
    const auto root = fixture.root;
    CHECK(fs::create_directory(root / "prefabs"));
    CHECK(fs::create_directory(root / "levels"));
    {
        std::ofstream prefab(root / "prefabs/counter.json");
        prefab << R"({"formatVersion":1,"id":"counter","entities":[{"id":"root","parent":null,"components":[{"type":"example.counter","version":1,"fields":{}}]}]})";
        CHECK(bool(prefab));
    }
    project::Manifest manifest;
    manifest.projectId = "external-counter";
    manifest.name = "External counter";
    manifest.engineVersion = buildInfo().engineVersion;
    manifest.startLevel = "levels/start.json";
    manifest.modules = {"native.example-counter"};
    project::AssetReference asset;
    asset.id = "counter"; asset.path = "prefabs/counter.json";
    manifest.assets.push_back(asset);
    project::LevelDocument level;
    level.id = "start";
    project::LevelPlacement placement;
    placement.id = "counter-1"; placement.prefabAssetId = "counter";
    level.authored.push_back(placement);
    CHECK(project::saveManifest(root, manifest, error));
    CHECK(project::saveLevel(root, manifest.startLevel, level, manifest, error));

    auto observations = std::make_shared<std::vector<int>>();
    project::NativeModuleCatalog catalog;
    CHECK(catalog.add(counterModule(observations), error));

    // An unextended host must not silently play/export an incomplete game.
    editor::Session stockEditor;
    CHECK(!stockEditor.open(root, error) && error.find("native.example-counter") != std::string::npos);
    runtime::PlaySession stockRun;
    CHECK(!stockRun.start(root, manifest, level, {}, nullptr, error) && !stockRun.running());
    project::ExportReport exportReport;
    CHECK(!project::exportProject(root, manifest, root / "export", {}, exportReport, error));
    CHECK(error.find("Native modules") != std::string::npos && !fs::exists(root / "export"));

    // Custom editor and native game host use the same schema and native systems.
    editor::Session authoring(catalog);
    CHECK(authoring.open(root, error) && observations->empty());
    Json response;
    CHECK(authoring.console("game_play", response, error) && observations->empty());
    const auto reply = editor::handleMcpLine(authoring,
        R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"game_step","arguments":{"ticks":3}}})");
    CHECK(fuhglgraphics::io::parseJson(reply, response) && response.contains("result") &&
          !response.contains("error") && reply.find("Ticks: 8") != std::string::npos);
    CHECK(*observations == std::vector<int>({6, 7, 8}));
    CHECK(authoring.console("game_stop", response, error) && !authoring.dirty());

    runtime::PlaySession game(catalog);
    CHECK(game.start(root, manifest, level, {}, nullptr, error) && game.nativeHudLines() == std::vector<std::string>{"Ticks: 5"});
    CHECK(game.step(runtime::PlaySession::fixedStep, {}, error));
    CHECK(*observations == std::vector<int>({6, 7, 8, 6}) && game.nativeHudLines() == std::vector<std::string>{"Ticks: 6"});
    game.setPaused(true);
    CHECK(game.update(runtime::PlaySession::fixedStep, {}, error) && observations->size() == 4 && game.nativeHudLines() == std::vector<std::string>{"Ticks: 6"});
    CHECK(game.step(runtime::PlaySession::fixedStep, {}, error) && observations->back() == 7);
    runtime::SaveGame save;
    CHECK(!game.save(save, error) && error.find("Native module") != std::string::npos);
    CHECK(!game.load(save, error) && game.running());
    game.stop();
    CHECK(game.start(root, manifest, level, {}, nullptr, error) && game.nativeHudLines() == std::vector<std::string>{"Ticks: 5"});
    CHECK(game.step(runtime::PlaySession::fixedStep, {}, error) && observations->back() == 6);

    // A throwing native callback fails closed; no partly advanced run remains.
    auto badModule = counterModule(observations);
    badModule.systems[0].callback = [](entity::Registry&, const entity::SystemStep&) { throw std::runtime_error("Test failure"); };
    project::NativeModuleCatalog badCatalog;
    CHECK(badCatalog.add(std::move(badModule), error));
    runtime::PlaySession badGame(badCatalog);
    CHECK(badGame.start(root, manifest, level, {}, nullptr, error));
    CHECK(!badGame.step(runtime::PlaySession::fixedStep, {}, error) && !badGame.running() &&
          error.find("Test failure") != std::string::npos);

    std::cout << "Independent native module host: authoring, play, isolation, pause, restart and refusal checks OK\n";
    return 0;
}

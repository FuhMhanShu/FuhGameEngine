// Models of a native module in the editor: on their placements in the build view (found by one tick on
// a copy), and spawned figures, attackers, clicks and keys in the editor's play run.
#include <fuhgame/core/version.hpp>
#include <fuhgame/editor/session.hpp>
#include <fuhgame/runtime/module_scene.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>

using namespace fuhgame;
using fuhglgraphics::io::Json;
namespace fs = std::filesystem;

namespace {
struct Once { int ticks = 0; };

fuhgl::render::MeshData triangle() {
    fuhgl::render::MeshData mesh;
    for (const auto& p : {fuhgl::math::Vec3{0, 0, 0}, fuhgl::math::Vec3{1, 0, 0}, fuhgl::math::Vec3{0, 1, 0}}) {
        const float vertex[fuhgl::render::MeshData::kFloatsPerVertex] = {p.x, p.y, p.z, 0, 0, 1, 1, 1, 1};
        mesh.vertices.insert(mesh.vertices.end(), std::begin(vertex), std::end(vertex));
    }
    mesh.indices = {0, 1, 2};
    return mesh;
}

// First tick: a flag on "base", a clickable slot, a view. Key n: one monster. A click: a tower.
project::NativeModule game() {
    project::NativeModule module;
    module.id = "native.scene";
    module.models = [] {
        std::vector<project::ModelMesh> models;
        for (const char* name : {"flag", "monster", "monster-death", "tower", "archer", "monster-entry", "monster-recovery", "monster-fall"}) {
            project::ModelMesh model;
            model.name = name;
            model.frames.assign(4, triangle());
            model.stride = 1.f;
            models.push_back(model);
        }
        return models;
    };
    module.worldFactDependencies = {{module.id, "ticks", {}, "current"}};
    Json initial; initial.type = Json::Type::Bool; initial.boolean = true;
    module.narrativeFacts = {{{"narrative", "boolean", {}, "started"}, initial}};
    module.worldQueries.push_back({{module.id, "ticks", project::FactScopeKind::Game, project::QuestValueKind::Integer},
        [](const project::NativeFactContext& context) {
            Json value; value.type = Json::Type::Number;
            context.registry.each<Once>([&](entity::Entity, const Once& once) { value.number = once.ticks; });
            return project::FactResult::known(value);
        }});
    module.systems.push_back({{"scene.run", entity::Phase::Fixed, 0, {entity::ComponentAccess::write<Once>()}},
        [](entity::Registry& registry, const entity::SystemStep&) {
            bool started = false;
            registry.each<Once>([&](entity::Entity, Once&) { started = true; });
            if (!started) {
                registry.emplace<Once>(registry.create());
                registry.emplace<runtime::Prop>(registry.create(), runtime::Prop{"base", "flag", 2});
                registry.emplace<runtime::Prop>(registry.create(), runtime::Prop{"nowhere", "flag"});
                registry.emplace<runtime::PickTarget>(registry.create(), runtime::PickTarget{"slot", 2.f, false});
                registry.emplace<runtime::RoutePreview>(registry.create(), runtime::RoutePreview{"gate", {"base"}});
                registry.emplace<runtime::StrategyView>(registry.create(), runtime::StrategyView{"base", 30.f});
            }
            registry.each<Once>([](entity::Entity, Once& once) { ++once.ticks; });
            std::vector<entity::Entity> done;
            bool spawn = false, bridged = false, build = false, block = false, bar = false;
            std::vector<std::string> gone;
            std::vector<entity::Entity> broken;
            registry.each<runtime::Command>([&](entity::Entity e, runtime::Command& c) { spawn = spawn || c.name == "key.n" || c.name == "key.m"; bridged = bridged || c.name == "key.m"; block = block || c.name == "key.o"; bar = bar || c.name == "key.b"; done.push_back(e); });
            registry.each<runtime::Picked>([&](entity::Entity e, runtime::Picked& p) { build = build || p.id == "slot"; done.push_back(e); });
            registry.each<runtime::Defeated>([&](entity::Entity e, runtime::Defeated& d) { gone.push_back(d.id); done.push_back(e); });
            for (const auto e : done) registry.destroy(e);
            if (spawn) {
                runtime::SpawnRequest request{"m1", "monster", "gate", {"base"}, 1.f, "monster", "monster-death", "archer", 0.f, 1.f};
                if (bridged) {
                    auto motion = std::make_shared<runtime::NpcMotionProfile>();
                    motion->walkStride = 1.f;
                    motion->recoverySeconds = .2f;
                    motion->attacksFromWalk = {"monster-entry"};
                    motion->recoveryFromAttack = {"monster-recovery"};
                    motion->deathsFromWalk = {"monster-fall"};
                    request.motion = motion;
                }
                registry.emplace<runtime::SpawnRequest>(registry.create(), std::move(request));
            }
            if (block) registry.emplace<runtime::Obstacle>(registry.create(), runtime::Obstacle{"slot", 0.5f, 4.f});
            if (bar) registry.emplace<runtime::Obstacle>(registry.create(), runtime::Obstacle{"slot", 0.5f, 60.f, 2.f, 5.f});
            registry.each<runtime::Broken>([&](entity::Entity e, runtime::Broken&) { broken.push_back(e); });
            if (!broken.empty()) registry.each<runtime::Obstacle>([&](entity::Entity e, runtime::Obstacle&) { broken.push_back(e); });
            for (const auto e : broken) registry.destroy(e);
            if (build) registry.emplace<runtime::Attacker>(registry.create(), runtime::Attacker{"slot", 50.f, 1.f, 1.f, 0.5f, "tower", "archer", 4.f});
            for (const auto& id : gone) registry.emplace<runtime::DespawnRequest>(registry.create(), runtime::DespawnRequest{id});
        }});
    return module;
}

struct Fixture {
    fs::path root = fs::temp_directory_path() / ("fuhgame-module-scene-" + std::to_string(std::random_device{}()));
    ~Fixture() { std::error_code ec; fs::remove_all(root, ec); }
};
} // namespace

int main() {
    std::string error;
#define CHECK(condition) do { if (!(condition)) { std::cerr << "FAIL " << __LINE__ << ": " << #condition << " (" << error << ")\n"; return 1; } } while (false)
    Fixture fixture;
    const auto& root = fixture.root;
    CHECK(fs::create_directories(root / "prefabs") && fs::create_directories(root / "levels"));
    std::ofstream(root / "prefabs/place.json") << R"({"formatVersion":1,"id":"place","entities":[{"id":"base","parent":null,"components":[{"type":"scene.transform","version":1,"fields":{}}]}]})";
    std::ofstream(root / "prefabs/monster.json") << R"({"formatVersion":1,"id":"monster","entities":[{"id":"base","parent":null,"components":[{"type":"scene.transform","version":1,"fields":{}},{"type":"npc.agent","version":1,"fields":{"behavior":"patrol","speed":2.0,"sight":5,"patrol":[2,0,0],"radius":0.4,"height":1.8}}]}]})";
    project::Manifest manifest;
    manifest.projectId = "module-scene"; manifest.name = "Module scene"; manifest.engineVersion = buildInfo().engineVersion;
    manifest.startLevel = "levels/start.json"; manifest.modules = {"native.scene"};
    for (const char* id : {"place", "monster"}) {
        project::AssetReference asset;
        asset.id = id; asset.path = std::string("prefabs/") + id + ".json";
        manifest.assets.push_back(asset);
    }
    project::LevelDocument level;
    level.id = "start";
    const auto place = [&](const char* id, double x, double yaw) {
        project::LevelPlacement placement;
        placement.id = id; placement.prefabAssetId = "place";
        placement.transform.translation[0] = x;
        placement.transform.rotationDegrees[1] = yaw;
        level.authored.push_back(placement);
    };
    place("base", 10, 90); place("gate", -10, 0); place("slot", 0, 0);
    CHECK(project::saveManifest(root, manifest, error) && project::saveLevel(root, manifest.startLevel, level, manifest, error));

    project::NativeModuleCatalog catalog;
    CHECK(catalog.add(game(), error));
    editor::Session session(catalog);
    CHECK(session.open(root, error));

    // Build view: only the prop on a known placement, turned like it; the document stays clean.
    const auto& props = session.moduleProps();
    CHECK(props.size() == 1 && props[0].placement == "base" && props[0].model == "flag" && props[0].frame == 2);
    CHECK(props[0].position.x == 10.f && std::abs(props[0].yaw - 1.5707963f) < 1e-4f && !session.dirty());
    CHECK(session.meshNamed("flag") && !session.meshNamed("missing") && !session.meshNamed(""));
    Json response;
    CHECK(session.console(R"(level_set_transform {"id":"base","translation":[12,0,0],"rotation-degrees":[0,90,0],"scale":[1,1,1]})", response, error));
    CHECK(session.moduleProps().size() == 1 && session.moduleProps()[0].position.x == 12.f);
    CHECK(session.console("command_undo", response, error) && session.moduleProps()[0].position.x == 10.f);

    // Play run: the same prop, then a figure that walks, a tower that turns and shoots, and the body.
    const auto run = [&](const char* line) { return session.console(line, response, error); };
    CHECK(!run(R"(game_step {"ticks":1,"key":"n"})")); // not playing
    CHECK(run("game_play") && run(R"(game_step {"ticks":1})"));
    const auto& play = session.play();
    CHECK(play.moduleScene() && play.moduleScene()->visuals().size() == 1);
    CHECK(!play.quests() && play.worldFactTick() == 1 && play.worldFactChanges().empty());
    const project::FactAddress started{"narrative", "boolean", {}, "started"};
    CHECK(play.narrativeFacts() && play.narrativeFacts()->read(started).status == project::FactStatus::Value &&
          play.narrativeFacts()->read(started).value.boolean);
    fuhgl::math::Vec3 focus;
    CHECK(play.strategyView(focus) && std::abs(play.strategyView(focus)->turn - 90.f) < 0.01f); // turned like its placement
    CHECK(focus.x == 10.f && play.pickTargets().size() == 1 && !play.pickTargets()[0].marked);
    // The way NPCs take, straight at first and then around an obstacle.
    const auto detour = [&] {
        float most = 0.f;
        for (const auto& p : play.moduleScene()->route()) most = std::max(most, std::abs(p.z));
        return most;
    };
    CHECK(play.moduleScene()->route().size() >= 2 && detour() < 1.f);
    const auto before = play.moduleScene()->routeVersion();
    CHECK(run(R"(game_step {"ticks":2,"key":"o"})") && play.moduleScene()->routeVersion() == before + 1 && detour() > 3.5f);
    CHECK(play.worldFactTick() == 3 && play.worldFactChanges().size() == 1);
    CHECK(play.worldFactChanges().front().previous.value.number == 2 && play.worldFactChanges().front().current.value.number == 3);
    CHECK(run("game_restart") && run(R"(game_step {"ticks":1})") && detour() < 1.f);
    CHECK(play.worldFactTick() == 1 && play.worldFactChanges().empty());
    CHECK(play.narrativeFacts() && play.narrativeFacts()->read(started).value.boolean);
    // A wall across the whole ground: the monster walks up to it, strikes it down and goes on.
    CHECK(run(R"(game_step {"ticks":2,"key":"b"})") && run(R"(game_step {"ticks":330,"key":"n"})"));
    const auto seen = [&](const char* model) {
        const auto& all = play.moduleScene()->visuals();
        return std::any_of(all.begin(), all.end(), [&](const auto& v) { return v.model == model && v.placement == "m1"; });
    };
    CHECK(seen("archer") && !seen("monster"));
    CHECK(run(R"(game_step {"ticks":200})") && seen("monster") && !seen("archer"));
    CHECK(run("game_restart") && run(R"(game_step {"ticks":1})"));
    CHECK(!run(R"(game_step {"ticks":1,"key":"N"})") && !run(R"(game_step {"ticks":1,"pick":"base"})"));
    CHECK(run(R"(game_step {"ticks":60,"key":"n"})"));
    const auto shown = [&](const std::string& model) -> const runtime::ModelVisual* {
        for (const auto& visual : play.moduleScene()->visuals()) if (visual.model == model) return &visual;
        return nullptr;
    };
    CHECK(play.moduleScene()->spawned() == 1 && play.moduleScene()->problems().empty());
    CHECK(play.npcs());
    const auto spawnedIdentity = play.npcs()->spawnIdentity("m1");
    CHECK(!spawnedIdentity.empty());
    CHECK(shown("monster") && shown("monster")->position.x > -9.5f && shown("monster")->progress > 0.5f);
    CHECK(play.moduleScene()->modelOf("m1") == "monster" && response.at("npcs").size() == 1);
    CHECK(run(R"(game_step {"ticks":10,"pick":"slot"})") && shown("tower") && shown("archer"));
    CHECK(shown("archer")->position.y == 4.f && shown("monster"));
    CHECK(run(R"(game_step {"ticks":40})"));
    CHECK(shown("archer")->yaw != 0.f && !shown("monster") && shown("monster-death"));
    CHECK(play.moduleScene()->removed() == 1 && !response.contains("npcs"));
    bool knownSpawn = false;
    CHECK(!play.npcs()->spawnedAgent(spawnedIdentity, knownSpawn) && knownSpawn);
    CHECK(run(R"(game_step {"ticks":200})") && !shown("monster-death")); // the body disappears
    // Optional clips on the actual editor simulation: wall entry, recovery
    // and death. Keep the original tests above for the default (no profile).
    CHECK(run("game_restart") && run(R"(game_step {"ticks":1})"));
    CHECK(run(R"(game_step {"ticks":2,"key":"b"})") && run(R"(game_step {"ticks":1,"key":"m"})"));
    bool entered = false, recovered = false, resumed = false;
    for (int tick = 0; tick < 650 && !resumed; ++tick) {
        CHECK(run(R"(game_step {"ticks":1})"));
        entered = entered || seen("monster-entry");
        recovered = recovered || seen("monster-recovery");
        resumed = recovered && seen("monster");
    }
    CHECK(entered && recovered && resumed);
    CHECK(run("game_restart") && run(R"(game_step {"ticks":60,"key":"m"})"));
    CHECK(run(R"(game_step {"ticks":10,"pick":"slot"})") && run(R"(game_step {"ticks":40})"));
    CHECK(shown("monster-fall") && !shown("monster-death"));
    CHECK(run("game_stop") && !play.moduleScene() && !play.narrativeFacts() && !session.dirty());

    // Frames of a clip.
    runtime::ModelVisual visual;
    visual.frame = 9;
    CHECK(runtime::visualFrame(visual, 4, 1.f) == 3 && runtime::visualFrame(visual, 1, 1.f) == 0);
    visual.clip = runtime::ModelVisual::Clip::Walk; visual.progress = 1.5f;
    CHECK(runtime::visualFrame(visual, 4, 1.f) == 2 && runtime::visualFrame(visual, 4, 0.f) == 0);
    visual.clip = runtime::ModelVisual::Clip::Once; visual.progress = 7.f;
    CHECK(runtime::visualFrame(visual, 4, 0.f) == 3);
    std::cout << "Module models in the build view and in the editor's play run OK\n";
    return 0;
}

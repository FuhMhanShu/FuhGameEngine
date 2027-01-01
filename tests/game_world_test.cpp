// Games across levels (M8/M10 basis): the game document (game.json), the
// manifest's level list, game-wide names in level rules, items, "use", zone
// stays with cooldown, level_load requests and the GameState that a host
// hands from one level to the next.
#include <fuhgame/project/game_definition.hpp>
#include <fuhgame/project/level.hpp>
#include <fuhgame/project/manifest.hpp>
#include <fuhgame/runtime/game_logic.hpp>
#include <fuhgame/runtime/play_session.hpp>
#include <fuhglgraphics/io/json.hpp>

#include <algorithm>
#include <cmath>
#include <memory>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>

using namespace fuhgame;
namespace fs = std::filesystem;
using fuhglgraphics::io::Json;

static int failures = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);          \
            ++failures;                                                                   \
        }                                                                                 \
    } while (0)

static Json parse(const std::string& text) {
    Json value;
    std::string error;
    if (!fuhglgraphics::io::parseJson(text, value, &error)) std::fprintf(stderr, "bad test JSON: %s\n", error.c_str());
    return value;
}
static void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

static const char* gameJson = R"({"formatVersion":1,
  "variables":[{"id":"health","initial":100,"min":0,"max":100,"hud":true,"label":"Leben"},{"id":"score"}],
  "timers":[{"id":"day","seconds":2,"repeat":true,"autostart":true}],
  "items":[{"id":"key","label":"Schlüssel"},{"id":"potion","label":"Trank","initial":1,"max":3,"usable":true},
           {"id":"coin","max":999,"hud":false}],
  "rules":[{"id":"welcome","when":{"event":"start"},"then":[{"do":"message","text":"Los!"}]},
           {"id":"dead","when":{"event":"variable","source":"game.health"},
            "if":[{"variable":"game.health","compare":"<=","value":0}],"then":[{"do":"lose","text":"Keine Kraft mehr"}]},
           {"id":"drink","when":{"event":"item_use","source":"potion"},
            "then":[{"do":"add","target":"game.health","value":30},{"do":"item_take","target":"potion","value":1}]},
           {"id":"dawn","when":{"event":"timer","source":"game.day"},"then":[{"do":"add","target":"game.score","value":1}]}]})";

static void documentChecks() {
    std::string error;
    project::GameDefinition game;
    CHECK(project::parseGameDefinition(parse(gameJson), game, error) && project::validateGameDefinition(game, nullptr, error));
    if (!error.empty()) std::fprintf(stderr, "%s\n", error.c_str());
    CHECK(game.items.size() == 3 && game.item("potion")->usable && game.item("potion")->maximum == 3);
    project::GameDefinition again;
    game.credits = {"Karte: jemand (Lizenz)"};
    CHECK(project::parseGameDefinition(project::gameDefinitionJson(game), again, error) && again == game);
    // Further modes: known levels, one ID each, at least one start.
    game.modes = {{"endless", "Endless", {{"harbour", "Harbour"}, {"market", "Market"}}}};
    CHECK(project::parseGameDefinition(project::gameDefinitionJson(game), again, error) && again == game && project::validateGameDefinition(game, nullptr, error));
    const std::set<std::string> known{"harbour"};
    CHECK(!project::validateGameDefinition(game, &known, error) && error.find("market") != std::string::npos);
    auto twice = game;
    twice.modes.push_back(game.modes[0]);
    CHECK(!project::validateGameDefinition(twice, nullptr, error));
    twice.modes = {{"empty", "Empty", {}}};
    CHECK(!project::validateGameDefinition(twice, nullptr, error));
    game.modes.clear();
    // Game rules name their own values "game.<id>" and know no placements.
    auto broken = game;
    broken.logic.rules[1].when.source = "health";
    CHECK(!project::validateGameDefinition(broken, nullptr, error) && error.find("game.health") != std::string::npos);
    broken = game;
    broken.logic.rules[0].actions = {{"hide", "door", 0, "", ""}};
    CHECK(!project::validateGameDefinition(broken, nullptr, error) && error.find("placements") != std::string::npos);
    broken = game;
    broken.items[1].initial = 5;
    CHECK(!project::validateGameDefinition(broken, nullptr, error));
    broken = game;
    broken.logic.rules[2].actions[1].value = 0.5;
    CHECK(!project::validateGameDefinition(broken, nullptr, error) && error.find("whole number") != std::string::npos);
    const std::set<std::string> levels{"hall"};
    broken = game;
    broken.logic.rules[0].actions = {{"level_load", "cellar", 0, "", ""}};
    CHECK(!project::validateGameDefinition(broken, &levels, error) && error.find("cellar") != std::string::npos);

    // A level names game values with "game."; alone it checks only their form.
    project::LevelLogic level;
    error.clear();
    CHECK(project::parseLevelLogic(parse(R"({"rules":[
        {"id":"pick","when":{"event":"zone_enter","source":"key-1"},"then":[{"do":"item_give","target":"key","value":1},{"do":"hide","target":"key-1"}]},
        {"id":"open","when":{"event":"zone_use","source":"door"},"if":[{"item":"key","compare":">=","value":1}],
         "then":[{"do":"item_take","target":"key","value":1},{"do":"level_load","target":"cellar","at":"stairs"}]},
        {"id":"lava","when":{"event":"zone_stay","source":"lava"},"cooldown":1,"then":[{"do":"add","target":"game.health","value":-25}]}]})"),
        level, error));
    if (!error.empty()) std::fprintf(stderr, "%s\n", error.c_str());
    project::LevelLogic copy;
    CHECK(project::parseLevelLogic(project::levelLogicJson(level), copy, error) && copy == level);
    const std::set<std::string> placements{"key-1", "door", "lava"}, joints;
    CHECK(project::validateLevelLogic(level, placements, joints, error));
    project::LogicScope scope;
    scope.placements = &placements;
    scope.joints = &joints;
    scope.game = &game;
    const std::set<std::string> both{"hall", "cellar"};
    scope.levels = &both;
    CHECK(project::validateLevelLogic(level, scope, error));
    scope.levels = &levels;
    CHECK(!project::validateLevelLogic(level, scope, error) && error.find("cellar") != std::string::npos);
    scope.levels = &both;
    auto typo = level;
    typo.rules[2].actions[0].target = "game.helth";
    CHECK(project::validateLevelLogic(typo, placements, joints, error)); // form only
    CHECK(!project::validateLevelLogic(typo, scope, error) && error.find("game.helth") != std::string::npos);
    typo = level;
    typo.rules[1].conditions[0].item = "keey";
    CHECK(!project::validateLevelLogic(typo, scope, error) && error.find("keey") != std::string::npos);
    typo = level;
    typo.variables.push_back({"game.x", 0, "", false, std::nullopt, std::nullopt});
    CHECK(!project::validateLevelLogic(typo, placements, joints, error)); // a level cannot declare game names
    typo = level;
    typo.rules[2].cooldown = 5000;
    CHECK(!project::validateLevelLogic(typo, placements, joints, error));
    CHECK(project::describeLogicRule(level.rules[2]).find("höchstens alle 1 s") != std::string::npos);
    CHECK(project::describeLogicRule(level.rules[1]).find("Level \"cellar\" laden") != std::string::npos);
}

static void manifestChecks() {
    std::string error, text;
    project::Manifest manifest;
    CHECK(project::decodeManifest(R"({"formatVersion":2,"projectId":"dungeon","name":"Kerker","engineVersion":"0.1.0",
        "startLevel":"levels/hall.json","levels":["levels/cellar.json"],"game":"game.json","modules":[],"assets":[]})",
        manifest, error));
    CHECK(manifest.game == "game.json" && manifest.levels.size() == 1);
    CHECK(project::playableLevels(manifest) == std::vector<std::string>({"levels/hall.json", "levels/cellar.json"}));
    project::Manifest again;
    CHECK(project::encodeManifest(manifest, text, error) && project::decodeManifest(text, again, error) &&
          again.levels == manifest.levels && again.game == manifest.game);
    auto duplicate = manifest;
    duplicate.levels.push_back("levels/hall.json");
    CHECK(!project::validateManifest(duplicate, error));
    CHECK(!project::decodeManifest(R"({"formatVersion":1,"projectId":"d","name":"D","engineVersion":"0.1.0",
        "startLevel":null,"game":"game.json","modules":[],"assets":[]})", again, error)); // v1 knows no game
    project::Manifest plain;
    CHECK(project::decodeManifest(R"({"formatVersion":2,"projectId":"d","name":"D","engineVersion":"0.1.0",
        "startLevel":null,"modules":[],"assets":[]})", plain, error) && plain.game.empty() && plain.levels.empty());
    CHECK(project::encodeManifest(plain, text, error) && text.find("levels") == std::string::npos);
}

static std::string levelJson(const std::string& id, const std::string& placements, const std::string& logic) {
    return R"({"formatVersion":2,"id":")" + id + R"(","mode":"authored","authored":[)" + placements +
           R"(],"generator":null,"overrides":[],"world":null,"logic":)" + logic + "}";
}
static std::string placement(const std::string& id, double x) {
    return R"({"id":")" + id + R"(","prefabAsset":"marker","variantAsset":null,"transform":{"translation":[)" +
           std::to_string(x) + R"(,0,0],"rotation-degrees":[0,0,0],"scale":[1,1,1]}})";
}

static void projectChecks(const fs::path& temp) {
    const auto root = temp / "dungeon";
    write(root / "project.json", R"({"formatVersion":2,"projectId":"dungeon","name":"Kerker","engineVersion":"0.1.0",
        "startLevel":"levels/hall.json","levels":["levels/cellar.json"],"game":"game.json","modules":[],
        "assets":[{"id":"marker","path":"prefabs/marker.json"}]})");
    write(root / "prefabs/marker.json", R"({"formatVersion":1,"id":"marker","entities":[{"id":"base","parent":null,
        "components":[{"type":"scene.transform","version":1,"fields":{}}]}]})");
    write(root / "game.json", gameJson);
    write(root / "levels/hall.json", levelJson("hall", placement("spawn", 0) + "," + placement("door", 4),
        R"({"rules":[{"id":"down","when":{"event":"zone_use","source":"door"},"then":[{"do":"level_load","target":"cellar","at":"stairs"}]}]})"));
    write(root / "levels/cellar.json", levelJson("cellar", placement("stairs", 0),
        R"({"rules":[{"id":"hurt","when":{"event":"start"},"then":[{"do":"add","target":"game.health","value":-10}]}]})"));
    std::string error;
    project::Manifest manifest;
    project::GameProject game;
    CHECK(project::loadManifest(root, manifest, error) && project::validateReferences(root, manifest, error));
    CHECK(project::loadGameProject(root, manifest, game, error));
    if (!error.empty()) std::fprintf(stderr, "%s\n", error.c_str());
    CHECK(game.startLevelId == "hall" && game.levelPaths.at("cellar") == "levels/cellar.json" && game.game.items.size() == 3);
    // QE-02A: a registered graph is validated as part of the whole project,
    // yet merely loading the catalog does not start gameplay.
    CHECK(game.quests.empty());
    manifest.assets.push_back({"delivery", "quests/delivery.quest.json", {}, {}, {}});
    write(root / "quests/delivery.quest.json",
        R"({"formatVersion":1,"id":"delivery","revision":1,"nodes":[{"id":"begin","kind":"start"},{"id":"end","kind":"complete"}],"edges":[{"id":"next","from":{"node":"begin","port":"next"},"to":{"node":"end","port":"in"}}]})");
    CHECK(project::loadGameProject(root, manifest, game, error) && game.quests.count("delivery") == 1);
    write(root / "quests/delivery.quest.json", R"({"formatVersion":2})");
    CHECK(!project::loadGameProject(root, manifest, game, error) && game.quests.count("delivery") == 1 &&
          error.find("delivery.quest.json") != std::string::npos);
    manifest.assets.pop_back();
    CHECK(project::loadGameProject(root, manifest, game, error) && game.quests.empty());
    // A wrong "at" placement, an unknown level or game name is found across documents.
    write(root / "levels/hall.json", levelJson("hall", placement("spawn", 0) + "," + placement("door", 4),
        R"({"rules":[{"id":"down","when":{"event":"zone_use","source":"door"},"then":[{"do":"level_load","target":"cellar","at":"nowhere"}]}]})"));
    CHECK(!project::loadGameProject(root, manifest, game, error) && error.find("nowhere") != std::string::npos);
    write(root / "levels/hall.json", levelJson("hall", placement("spawn", 0),
        R"({"rules":[{"id":"x","when":{"event":"start"},"then":[{"do":"set","target":"game.mana","value":1}]}]})"));
    CHECK(!project::loadGameProject(root, manifest, game, error) && error.find("game.mana") != std::string::npos);
    write(root / "levels/cellar.json", levelJson("hall", placement("stairs", 0), "{}"));
    CHECK(!project::loadGameProject(root, manifest, game, error) && error.find("share") != std::string::npos);
    // Saving the game document round-trips.
    project::GameDefinition definition;
    CHECK(project::loadGameDefinition(root, manifest, definition, error));
    definition.items.push_back({"map", "Karte", 0, 1, true, false});
    CHECK(project::saveGameDefinition(root, manifest, definition, error));
    project::GameDefinition loaded;
    CHECK(project::loadGameDefinition(root, manifest, loaded, error) && loaded == definition);
}

static void runtimeChecks() {
    std::string error;
    project::GameDefinition game;
    CHECK(project::parseGameDefinition(parse(gameJson), game, error));
    project::LevelLogic hall, cellar;
    CHECK(project::parseLevelLogic(parse(R"({"variables":[{"id":"steps"}],"rules":[
        {"id":"pick","when":{"event":"zone_enter","source":"key-1"},"once":true,"then":[{"do":"item_give","target":"key","value":1},{"do":"hide","target":"key-1"}]},
        {"id":"got","when":{"event":"item","source":"key"},"then":[{"do":"add","target":"steps","value":1}]},
        {"id":"locked","when":{"event":"zone_use","source":"door"},"if":[{"item":"key","compare":"<","value":1}],"then":[{"do":"message","text":"Zu!"}]},
        {"id":"open","when":{"event":"zone_use","source":"door"},"if":[{"item":"key","compare":">=","value":1}],
         "then":[{"do":"item_take","target":"key","value":1},{"do":"level_load","target":"cellar","at":"stairs"}]},
        {"id":"lava","when":{"event":"zone_stay","source":"lava"},"cooldown":1,"then":[{"do":"add","target":"game.health","value":-25}]}]})"),
        hall, error));
    CHECK(project::parseLevelLogic(parse(R"({"rules":[{"id":"arrive","when":{"event":"start"},"then":[{"do":"add","target":"game.score","value":10}]}]})"),
        cellar, error));
    const double dt = 1.0 / 60.0;
    runtime::GameState state;
    runtime::GameLogic logic;
    logic.build(hall, &game, &state);
    CHECK(state.ready && state.values.at("health") == 100 && state.items.at("potion") == 1);
    runtime::LogicRequests requests;
    runtime::LogicInput input;
    logic.step(1, dt, input, requests);
    CHECK(state.started && logic.recentMessages() == std::vector<std::string>({"Los!"}));
    // "use" at the locked door, then the key, then the door again.
    input.inside = {"door"};
    input.use = true;
    logic.step(2, dt, input, requests);
    CHECK(!requests.levelLoad && logic.recentMessages().back() == "Zu!");
    input = {};
    input.zones = {{"key-1", true, false}};
    logic.step(3, dt, input, requests);
    CHECK(logic.itemCount("key") == 1 && logic.hidden("key-1") && *logic.value("steps") == 1 && requests.hiddenChanged);
    CHECK(logic.hudLines() == std::vector<std::string>({"Leben: 100", "Schlüssel: 1", "[1] Trank: 1"}));
    // Lava: once a second while inside, not every tick.
    input = {};
    input.inside = {"lava"};
    for (int i = 0; i < 90; ++i) logic.step(4 + i, dt, input, requests);
    CHECK(*logic.value("game.health") == 50);
    // The potion (use key 1) heals and is used up; without one nothing happens.
    CHECK(logic.usableItems() == std::vector<std::string>({"potion"}));
    input = {};
    input.itemUse = {"potion"};
    logic.step(100, dt, input, requests);
    CHECK(*logic.value("game.health") == 80 && logic.itemCount("potion") == 0);
    logic.step(101, dt, input, requests);
    CHECK(*logic.value("game.health") == 80);
    // The game timer counts across ticks (2 s repeat).
    CHECK(state.values.at("score") == 0);
    for (int i = 0; i < 30; ++i) logic.step(102 + i, dt, {}, requests);
    CHECK(state.values.at("score") == 1);
    // Open the door: key used, level change requested.
    input = {};
    input.inside = {"door"};
    input.use = true;
    logic.step(200, dt, input, requests);
    CHECK(requests.levelLoad && requests.levelLoad->level == "cellar" && requests.levelLoad->at == "stairs" &&
          logic.itemCount("key") == 0);
    // Save the game state, enter the next level with it: game values stay,
    // the game's "start" does not repeat, the level's "start" runs.
    state.modules["native.keeper"].type = fuhglgraphics::io::Json::Type::Object; // state of a native module
    state.modules["native.keeper"].obj["day"].type = fuhglgraphics::io::Json::Type::Bool;
    const auto saved = state.snapshot();
    runtime::GameLogic next;
    next.build(cellar, &game, &state);
    next.step(1, dt, {}, requests);
    CHECK(*next.value("game.health") == 80 && *next.value("game.score") == 11 && !next.value("steps"));
    CHECK(next.recentMessages().empty()); // "Los!" belongs to the game start only
    runtime::GameState restored;
    CHECK(restored.restore(saved, game, error) && restored.values.at("health") == 80 && restored.items.at("key") == 0 &&
          restored.started && restored.modules.count("native.keeper") == 1);
    CHECK(!restored.restore(parse(R"({"values":{"mana":1}})"), game, error));
    // Lose through a game rule, in any level.
    next.setValue("game.health", 5);
    project::LevelLogic trap;
    CHECK(project::parseLevelLogic(parse(R"({"rules":[{"id":"spike","when":{"event":"start"},"then":[{"do":"add","target":"game.health","value":-10}]}]})"),
        trap, error));
    runtime::GameLogic third;
    third.build(trap, &game, &state);
    third.step(1, dt, {}, requests);
    CHECK(third.outcome() == runtime::GameOutcome::Lost && third.outcomeText() == "Keine Kraft mehr" && *third.value("game.health") == 0);
    // A fresh start (TravelRequest::fresh): values begin again, played time and what modules keep stay.
    state.modules["m"] = parse(R"({"kept":1})");
    const double played = state.elapsed;
    state.refresh(game);
    CHECK(state.outcome == runtime::GameOutcome::Playing && state.values["health"] > 0 && state.elapsed == played && state.started && state.modules.count("m"));
    // Level snapshots stay compatible and restore without touching the game state.
    const auto levelSave = logic.snapshot();
    runtime::GameLogic reloaded;
    runtime::GameState fresh;
    reloaded.build(hall, &game, &fresh);
    const bool restoredLevel = reloaded.restore(levelSave, error);
    if (!restoredLevel) std::fprintf(stderr, "restore: %s\n", error.c_str());
    CHECK(restoredLevel && *reloaded.value("steps") == 2 && reloaded.hidden("key-1")); // key given and taken
    // Without a game document everything works as before.
    runtime::GameLogic alone;
    alone.build(cellar);
    alone.step(1, dt, {}, requests);
    CHECK(alone.itemCount("key") == 0 && alone.usableItems().empty());
}

// The castle_quest example played through a PlaySession like a host does it:
// walk, use (E), an item key, a level switch there and back (keepLevels),
// a save game of the second level and the win.
static void playChecks(const fs::path& source, const fs::path& temp) {
    // Work on a private copy: the integration test registers an effect asset
    // without modifying the shipped Castle Quest example.
    const auto example = temp / "castle-vfx";
    std::error_code copyError;
    fs::create_directories(temp, copyError);
    fs::copy(source, example, fs::copy_options::recursive, copyError);
    if (copyError) { CHECK(false); return; }
    std::string error;
    project::Manifest manifest;
    project::GameProject game;
    CHECK(project::loadManifest(example, manifest, error) && project::loadGameProject(example, manifest, game, error));
    if (!error.empty()) { std::fprintf(stderr, "%s\n", error.c_str()); ++failures; return; }
    CHECK(game.game.keepLevels && game.levelPaths.size() == 2);
    manifest.assets.push_back({"test-spark", "test-spark.vfx.json", {}, {}, {}});
    project::EffectDefinition spark;
    spark.name = "Looping test spark";
    spark.loop = true;
    spark.layers.push_back({"light", project::EffectLayerKind::Light, 0, 1, {}, 1, 1, {1, 1, 1, 1}});
    if (!project::saveEffectDefinition(example, manifest, "test-spark", spark, error)) {
        CHECK(false); return;
    }
    runtime::PlaySession play;
    play.setGame(std::make_shared<project::GameDefinition>(game.game));
    // The host's part of a level switch: the target level, placed at `at`.
    const auto startLevel = [&](const std::string& id) {
        if (play.levelLoad()) play.setStartPlacement(play.levelLoad()->at);
        project::LevelDocument level;
        const bool ok = project::loadLevel(example, game.levelPaths.at(id), manifest, level, error) &&
                        play.start(example, manifest, level, {}, nullptr, error);
        if (!ok) std::fprintf(stderr, "start %s: %s\n", id.c_str(), error.c_str());
        return ok;
    };
    const auto tick = [&](runtime::PlayInput input = {}) {
        if (!play.step(runtime::PlaySession::fixedStep, input, error)) { std::fprintf(stderr, "step: %s\n", error.c_str()); return false; }
        return true;
    };
    const auto inside = [&](const std::string& zone) {
        const auto zones = play.objects()->playerZones(play.playerFeet(), play.characterSettings());
        return std::find(zones.begin(), zones.end(), zone) != zones.end();
    };
    // Walk toward a placement until the player stands in its trigger zone.
    const auto walkTo = [&](float x, float z, const std::string& zone) {
        for (int i = 0; i < 900 && !inside(zone); ++i) {
            const auto feet = play.playerFeet();
            const float dx = x - feet.x, dz = z - feet.z, d = std::sqrt(dx * dx + dz * dz);
            runtime::PlayInput input;
            if (d > 1e-3f) input.move = {dx / d, dz / d};
            if (!tick(input)) return false;
        }
        return inside(zone);
    };
    const auto use = [&] { runtime::PlayInput input; input.interact = true; return tick(input); };
    const auto& state = play.gameState();
    CHECK(startLevel("courtyard") && tick());
    CHECK(play.levelId() == "courtyard" && state.values.at("health") == 100 && state.items.at("key") == 0);
    runtime::EffectHandle courtyardEffect, cellarEffect;
    CHECK(play.effects() && play.effects()->recipeCount() == 1);
    CHECK(play.startEffect("test-spark", {}, courtyardEffect, error));
    play.setPaused(true);
    double effectTime = -1;
    CHECK(play.update(0.1, {}, error) && play.effects()->elapsed(courtyardEffect, effectTime) && effectTime == 0);
    CHECK(tick() && play.effects()->elapsed(courtyardEffect, effectTime) && effectTime == runtime::PlaySession::fixedStep);
    play.setPaused(false);
    // Key chest (E), the fire hurts once a second, the potion (key 1) heals.
    CHECK(walkTo(7, -6, "key-chest") && use() && state.items.at("key") == 1);
    CHECK(use() && state.items.at("key") == 1); // "once": the chest is empty now
    CHECK(walkTo(0, -11, "fire"));
    for (int i = 0; i < 70; ++i) tick();
    const double burnt = state.values.at("health");
    CHECK(burnt <= 60 && burnt >= 40);
    CHECK(walkTo(-7, -6, "potion-1") && tick() && state.items.at("potion") == 1 && play.logic()->hidden("potion-1"));
    { runtime::PlayInput input; input.itemKey = 1; CHECK(tick(input)); }
    CHECK(state.items.at("potion") == 0 && state.values.at("health") == std::min(100.0, burnt + 40));
    // The gate with the key: a level switch request; the run stands still until the host acts.
    CHECK(walkTo(0, -22, "gate") && use() && play.levelLoad() && play.levelLoad()->level == "cellar" &&
          play.levelLoad()->at == "stairs" && state.items.at("key") == 0);
    const auto waiting = play.ticks();
    CHECK(tick() && play.ticks() == waiting);
    CHECK(play.effects()->activeCount() == 0 && !play.stopEffect(courtyardEffect));
    CHECK(!play.startEffect("test-spark", {}, cellarEffect, error));
    CHECK(startLevel("cellar") && !play.levelLoad() && play.levelId() == "cellar");
    CHECK(play.effects()->activeCount() == 0 && play.startEffect("test-spark", {}, cellarEffect, error));
    CHECK(cellarEffect != courtyardEffect && !play.effects()->active(courtyardEffect));
    const double health = state.values.at("health");
    CHECK(tick() && state.values.at("health") == health && std::abs(play.playerFeet().z) < 2.f);
    // Two coin sacks, a save game, the third sack.
    CHECK(walkTo(-6, -6, "coin-1") && tick() && walkTo(6, -6, "coin-2") && tick() && state.items.at("coin") == 2);
    runtime::SaveGame save;
    CHECK(play.save(save, error) && save.levelId == "cellar" && save.game.isObject());
    runtime::SaveGame reread;
    CHECK(runtime::parseSaveGame(runtime::saveGameJson(save), reread, error) && reread.game.isObject());
    CHECK(walkTo(0, -12, "coin-3") && tick() && state.items.at("coin") == 3);
    // Up the trapdoor and back: both levels go on where they were (keepLevels).
    CHECK(walkTo(0, 4, "exit") && use() && play.levelLoad() && play.levelLoad()->level == "courtyard");
    CHECK(startLevel("courtyard") && tick() && play.logic()->hidden("potion-1") && *play.logic()->value("unlocked") == 1);
    CHECK(std::abs(play.playerFeet().z + 17.f) < 2.f); // at "gate-back"
    CHECK(walkTo(0, -22, "gate") && use() && play.levelLoad() && play.levelLoad()->level == "cellar");
    CHECK(startLevel("cellar") && tick() && play.logic()->hidden("coin-3") && state.items.at("coin") == 3);
    CHECK(walkTo(0, -19, "treasure") && use() && play.outcome() == runtime::GameOutcome::Won);
    // The save of the cellar: two sacks again, the game goes on.
    CHECK(startLevel("cellar") && play.startEffect("test-spark", {}, cellarEffect, error));
    CHECK(play.load(reread, error) && state.items.at("coin") == 2 &&
          play.outcome() == runtime::GameOutcome::Playing && !play.logic()->hidden("coin-3"));
    // The same save after an update: things it knows are gone, others are new, the order differs.
    auto old = reread;
    old.levelFingerprint = "0123456789abcdef";
    const auto number = [](double value) { fuhglgraphics::io::Json n; n.type = fuhglgraphics::io::Json::Type::Number; n.number = value; return n; };
    old.logic.obj["values"].obj["gone"] = number(3);
    old.logic.obj["ruleRuns"].obj["gone-rule"] = number(1);
    old.game.obj["items"].obj["gone-item"] = number(2);
    old.game.obj["values"].obj["gone-value"] = number(2);
    CHECK(old.zones.size() >= 2);
    std::reverse(old.zones.begin(), old.zones.end());
    old.zones.pop_back();
    old.zones.push_back({"gone-zone", true, 7});
    old.doors.push_back(true);
    old.bodies.push_back({"gone-body", {}});
    CHECK(startLevel("cellar") && play.load(old, error) && state.items.at("coin") == 2 && !state.items.count("gone-item") &&
          !state.values.count("gone-value") && !play.logic()->value("gone") && tick());
    runtime::SaveGame after;
    CHECK(play.save(after, error) && after.zones.size() == reread.zones.size() && after.bodies.size() == reread.bodies.size());
    for (std::size_t i = 0; i < after.zones.size(); ++i) CHECK(after.zones[i].placement == reread.zones[i].placement);
    old.player.feet.y = -500.f; // the ground is elsewhere now: back to the start of the level
    CHECK(startLevel("cellar") && play.load(old, error) && play.playerFeet().y > -50.f && tick());
    // A damaged file: the save before it is still there, and the next save does not lose it.
    {
        const auto folder = std::filesystem::temp_directory_path() / "fuhgame-backup-test";
        std::filesystem::remove_all(folder);
        auto first = reread, second = reread;
        first.tick = 100, second.tick = 200;
        runtime::SaveGame read;
        CHECK(!runtime::readSaveGame(folder, "quick", read, error));
        CHECK(runtime::writeSaveGame(folder, "quick", first, error) && runtime::writeSaveGame(folder, "quick", second, error));
        CHECK(runtime::readSaveGame(folder, "quick", read, error) && read.tick == 200 && !read.fromBackup);
        CHECK(runtime::listSaveGames(folder) == std::vector<std::string>{"quick"});
        std::ofstream(folder / "quick.json") << "{ half a sa";
        CHECK(runtime::readSaveGame(folder, "quick", read, error) && read.tick == 100 && read.fromBackup);
        second.tick = 300;
        CHECK(runtime::writeSaveGame(folder, "quick", second, error));
        std::ofstream(folder / "quick.json") << "";
        CHECK(runtime::readSaveGame(folder, "quick", read, error) && read.tick == 100 && read.fromBackup);
        std::ofstream(folder / "quick.json.bak") << "";
        CHECK(!runtime::readSaveGame(folder, "quick", read, error) && !error.empty());
        std::filesystem::remove_all(folder);
    }
    CHECK(play.effects()->activeCount() == 0 && !play.effects()->active(cellarEffect));
    CHECK(play.startEffect("test-spark", {}, cellarEffect, error));
    play.stop();
    CHECK(!play.effects() && !play.stopEffect(cellarEffect));
    // Opt in only on the private copy, so all legacy save checks above remain intact.
    manifest.assets.push_back({"travel-test", "travel-test.quest.json", {}, {}, {}});
    write(example / "travel-test.quest.json", R"({"formatVersion":1,"id":"travel-test","revision":1,
"nodes":[{"id":"begin","kind":"start"},{"id":"target","kind":"objective"},{"id":"done","kind":"complete"},{"id":"bad","kind":"fail"}],
"edges":[{"id":"a","from":{"node":"begin","port":"next"},"to":{"node":"target","port":"in"}},
{"id":"b","from":{"node":"target","port":"success"},"to":{"node":"done","port":"in"}},
{"id":"c","from":{"node":"target","port":"failure"},"to":{"node":"bad","port":"in"}}]})");
    play.setGame(std::make_shared<project::GameDefinition>(game.game));
    // Use the proven return spawn beside the gate, not a straight walk
    // through the courtyard fire. This fixture tests quest travel, not combat.
    play.setStartPlacement("gate-back");
    const bool questLevelStarted = startLevel("courtyard") && play.quests();
    CHECK(questLevelStarted);
    if (!questLevelStarted) return;
    CHECK(std::abs(play.playerFeet().z + 17.f) < 2.f);
    std::uint64_t questId = 0;
    CHECK(play.startQuest("travel-test", {}, questId, error) && questId == 1);
    play.setPaused(true);
    CHECK(play.update(0.1, {}, error) && play.quests()->tick() == 0);
    CHECK(tick() && play.quests()->tick() == 1);
    play.setPaused(false);
    CHECK(play.quests()->find(questId) && play.quests()->find(questId)->status == runtime::QuestStatus::Waiting);
    // The quests are part of the save game (QE-10), through the real file format.
    CHECK(play.save(save, error) && save.narrative.isObject() && save.narrative.contains("quests"));
    runtime::SaveGame written;
    fuhglgraphics::io::Json narrativeJson;
    CHECK(fuhglgraphics::io::parseJson(fuhglgraphics::io::writeJson(runtime::saveGameJson(save)), narrativeJson, &error) &&
          runtime::parseSaveGame(narrativeJson, written, error));
    const auto savedTick = play.quests()->tick();
    CHECK(play.cancelQuest(questId, error) && tick() && tick());
    CHECK(play.load(written, error) && play.quests()->tick() == savedTick && play.questLoadReport().empty());
    CHECK(play.quests()->find(questId) && play.quests()->find(questId)->status == runtime::QuestStatus::Waiting);
    auto before = written; // a save from before the project had quests starts without running ones
    before.narrative = {};
    CHECK(play.load(before, error) && play.quests()->instances().empty());
    before.narrative = narrativeJson.at("player"); // damaged: refused, nothing changes
    CHECK(!play.load(before, error) && play.quests()->instances().empty());
    CHECK(play.load(written, error) && play.quests()->find(questId));
    CHECK(play.setItemCount("key", 1, error) && state.items.at("key") == 1);
    const bool atGate = walkTo(0, -22, "gate") && play.outcome() == runtime::GameOutcome::Playing;
    CHECK(atGate);
    if (!atGate) return;
    // Queue immediately before the travel tick. A skipped quest tick must
    // preserve both the current activation and its pending input.
    CHECK(play.signalQuestObjective({questId, "target", 1, true}, error));
    CHECK(!play.signalQuestObjective({questId, "target", 1, true}, error));
    const auto questTick = play.quests()->tick();
    const bool travelRequested = use() && play.levelLoad() && play.levelLoad()->level == "cellar" &&
                                 play.levelLoad()->at == "stairs";
    CHECK(travelRequested);
    if (!travelRequested) return;
    CHECK(play.quests()->tick() == questTick);
    CHECK(tick() && play.quests()->tick() == questTick);
    const bool destinationStarted = startLevel("cellar") && play.quests() && !play.levelLoad();
    CHECK(destinationStarted);
    if (!destinationStarted) return;
    CHECK(play.quests()->tick() == questTick && play.outcome() == runtime::GameOutcome::Playing);
    CHECK(play.quests()->find(questId) && play.quests()->find(questId)->status == runtime::QuestStatus::Waiting);
    CHECK(!play.signalQuestObjective({questId, "target", 1, true}, error)); // input is still queued
    CHECK(tick() && play.quests()->tick() == questTick + 1 &&
          play.quests()->find(questId) && play.quests()->find(questId)->status == runtime::QuestStatus::Completed);
    play.stop();
    CHECK(!play.quests());
    CHECK(startLevel("courtyard") && play.quests() && play.quests()->tick() == 0 && play.quests()->instances().empty());
    play.stop();

    // Native extension on the same private project: a trusted reader can
    // observe the existing rule state and inventory, but not mutate either.
    project::QuestCatalog questDefinitions;
    CHECK(project::loadQuestCatalog(example, manifest, questDefinitions, error));
    if (!questDefinitions.count("travel-test")) return;
    auto& nativeGraph = questDefinitions.at("travel-test");
    nativeGraph.nodes[1].extension = project::QuestExtensionReference{"native.test.has-key", 1};
    std::string sourceText;
    CHECK(project::encodeQuestGraph(nativeGraph, sourceText, error));
    write(example / "travel-test.quest.json", sourceText);
    CHECK(!project::loadQuestCatalog(example, manifest, questDefinitions, error)); // no selected descriptor
    project::NativeModuleCatalog nativeCatalog;
    project::NativeModule module;
    module.id = "native.test";
    module.questNodes = {{"native.test.has-key", 1, "objective"}};
    module.questObjectiveReaders["native.test.has-key"] = [](const project::NativeQuestObjectiveContext& context) -> std::optional<bool> {
        if (context.ruleValue("game.health").value_or(0) > 0 && context.itemCount("key") == 1) return true;
        return std::nullopt;
    };
    CHECK(nativeCatalog.add(std::move(module), error));
    manifest.modules.push_back("native.test");
    project::QuestNodeRegistry nativeNodes;
    CHECK(nativeCatalog.questNodes(manifest, nativeNodes, error) &&
          project::loadQuestCatalog(example, manifest, questDefinitions, error, nativeNodes));
    project::LevelDocument courtyard;
    CHECK(project::loadLevel(example, game.levelPaths.at("courtyard"), manifest, courtyard, error));
    runtime::PlaySession nativePlay(nativeCatalog);
    nativePlay.setGame(std::make_shared<project::GameDefinition>(game.game));
    const bool nativeStarted = nativePlay.start(example, manifest, courtyard, {}, nullptr, error) && nativePlay.quests();
    CHECK(nativeStarted);
    if (!nativeStarted) return;
    CHECK(nativePlay.startQuest("travel-test", {}, questId, error));
    CHECK(nativePlay.step(runtime::PlaySession::fixedStep, {}, error) &&
          nativePlay.step(runtime::PlaySession::fixedStep, {}, error) &&
          nativePlay.quests()->find(questId)->status == runtime::QuestStatus::Waiting);
    CHECK(nativePlay.setItemCount("key", 1, error));
    CHECK(nativePlay.step(runtime::PlaySession::fixedStep, {}, error) &&
          nativePlay.quests()->find(questId)->status == runtime::QuestStatus::Completed);
    CHECK(nativePlay.gameState().items.at("key") == 1); // reader does not consume item
    nativePlay.stop();

    // A whole chain in the running game: a module event starts the quest by
    // itself, a module strategy decides, the actions reach items, effects, the
    // player and the module's own world, and one consequence comes later.
    struct Bell { int rings = 0; };
    project::NativeModule tower;
    tower.id = "native.tower";
    tower.systems.push_back({{"native.tower.report", entity::Phase::Fixed, 0, {entity::ComponentAccess::write<Bell>()}}, [](entity::Registry& registry, const entity::SystemStep&) {
        int* rings = nullptr;
        registry.each<Bell>([&](entity::Entity, Bell& bell) { rings = &bell.rings; });
        if (!rings) registry.emplace<Bell>(registry.create());
        else if (++*rings == 2) {
            Json place; place.type = Json::Type::String; place.str = "gate-back";
            registry.emplace<runtime::QuestEventRequest>(registry.create(), runtime::QuestEventRequest{"native.tower.rang", 1, {{"place", place}}});
        }
    }});
    tower.state.save = [](const entity::Registry& registry, bool, Json& rings, std::string&) {
        rings = {}; rings.type = Json::Type::Object; rings.obj["rings"].type = Json::Type::Number;
        registry.each<Bell>([&](entity::Entity, const Bell& bell) { rings.obj["rings"].number = bell.rings; });
        return true;
    };
    tower.state.load = [](entity::Registry& registry, const Json& saved) {
        registry.emplace<Bell>(registry.create(), Bell{int(saved.at("rings").number)});
    };
    tower.questEvents = {{"native.tower.rang", 1, {{"place", project::QuestValueKind::String}}}};
    tower.questStrategies["native.tower.last"] = [](const project::NativeQuestDecisionContext& context) { return std::optional<std::string>{context.options.back()}; };
    tower.actions.push_back({{"native.tower.ring", 1, {{"times", project::QuestValueKind::Integer}}}, [](entity::Registry& registry, const project::ActionArguments& arguments) {
        registry.each<Bell>([&](entity::Entity, Bell& bell) { bell.rings += int(arguments.at("times").number); });
        return project::ActionResult{project::ActionOutcome::Applied, {}};
    }});
    project::NativeModuleCatalog towerCatalog;
    CHECK(towerCatalog.add(std::move(tower), error));
    manifest.modules = {"native.tower"};
    std::string nodes, edges;
    const auto edge = [&](const char* from, const char* port, const char* to) {
        edges += std::string(edges.empty() ? "" : ",") + R"({"id":")" + from + "-" + port + R"(","from":{"node":")" + from + R"(","port":")" + port + R"("},"to":{"node":")" + to + R"(","port":"in"}})";
    };
    const auto act = [&](const char* id, const char* action, const char* arguments, const char* bindings, const char* next) {
        nodes += std::string(R"(,{"id":")") + id + R"(","kind":"action","action":{"id":")" + action + R"(","version":1,"arguments":{)" + arguments + "}}" + bindings + "}";
        edge(id, "applied", next); edge(id, "rejected", "bad"); edge(id, "error", "bad");
    };
    edge("begin", "next", "who");
    nodes += R"(,{"id":"who","kind":"choice","config":{"strategy":"native.tower.last","options":[{"id":"nobody"},{"id":"warden"}]}})";
    edge("who", "nobody", "bad"); edge("who", "warden", "give");
    act("give", "engine.legacy.item.give", R"("id":"coin")", R"(,"bindings":{"value":{"local":"reward"}})", "spark");
    act("spark", "engine.host.effect.start", R"("level":"courtyard","asset":"test-spark","anchor":"gate")", "", "ring");
    act("ring", "native.tower.ring", R"("times":40)", "", "later");
    nodes += R"(,{"id":"later","kind":"schedule","config":{"name":"toll","ticks":10,"action":{"id":"engine.legacy.variable.add","version":1,"arguments":{"scope":"game","level":"","id":"health","value":-25}}}})";
    edge("later", "next", "jump"); edge("later", "error", "bad");
    act("jump", "engine.host.teleport", R"("level":"courtyard")", R"(,"bindings":{"anchor":{"parameter":"place"}})", "done");
    write(example / "travel-test.quest.json", R"({"formatVersion":1,"id":"travel-test","revision":1,"nodes":[{"id":"begin","kind":"start"},{"id":"done","kind":"complete"},{"id":"bad","kind":"fail"})" +
        nodes + R"(],"edges":[)" + edges + R"(],"parameters":[{"id":"place","type":"string"}],"locals":[{"id":"reward","type":"integer","default":2}],
        "triggers":[{"id":"bell","event":{"id":"native.tower.rang","version":1},"bindings":{"place":{"event":"place"}}}]})");
    runtime::PlaySession chain(towerCatalog);
    chain.setGame(std::make_shared<project::GameDefinition>(game.game));
    const bool chained = chain.start(example, manifest, courtyard, {}, nullptr, error) && chain.quests();
    CHECK(chained);
    if (!chained) { std::fprintf(stderr, "%s\n", error.c_str()); return; }
    const auto far = chain.playerFeet();
    const auto run = [&](int ticks) { for (int i = 0; i < ticks; ++i) if (!chain.step(runtime::PlaySession::fixedStep, {}, error)) return false; return true; };
    CHECK(run(4));
    CHECK(chain.quests()->history().count("travel-test") && chain.quests()->history().at("travel-test").completed == 1);
    CHECK(chain.gameState().items.at("coin") == 2 && chain.effects()->activeCount() == 1);
    CHECK(length(chain.playerFeet() - far) > 1.f && std::abs(chain.playerFeet().z + 17.f) < 2.f); // it stands at the gate now
    // Save with the consequence still to come; native modules load into a fresh level.
    runtime::SaveGame halfway;
    CHECK(chain.save(halfway, error) && halfway.game.at("modules").at("native.tower").at("rings").number > 40);
    CHECK(run(12) && chain.gameState().values.at("health") == 75);
    CHECK(run(5) && chain.load(halfway, error));
    CHECK(chain.gameState().values.at("health") == 100 && chain.gameState().items.at("coin") == 2 && std::abs(chain.playerFeet().z + 17.f) < 2.f);
    CHECK(run(12) && chain.gameState().values.at("health") == 75 && chain.gameState().items.at("coin") == 2); // once, not twice
    CHECK(chain.quests()->history().at("travel-test").started == 1);
    chain.stop();
    if (!error.empty()) std::fprintf(stderr, "%s\n", error.c_str());
}

int main(int argc, char** argv) {
    const auto temp = fs::temp_directory_path() / ("fuhgame-world-" + std::to_string(std::random_device{}()));
    documentChecks();
    manifestChecks();
    projectChecks(temp);
    runtimeChecks();
    if (argc > 1) playChecks(argv[1], temp);
    std::error_code ignored;
    fs::remove_all(temp, ignored);
    if (failures) std::fprintf(stderr, "%d check(s) failed\n", failures);
    else std::puts("game world: game document, levels, items, use, cooldowns and level changes passed");
    return failures ? 1 : 0;
}

// Game rules (M5): level logic document, the deterministic runtime and the
// editor commands, including a coin hunt that is won in a real play run.
#include <fuhgame/runtime/spawn.hpp>
#include <fuhgame/editor/session.hpp>
#include <fuhgame/project/level.hpp>
#include <fuhgame/project/level_logic.hpp>
#include <fuhgame/runtime/game_logic.hpp>
#include <fuhgame/runtime/npc_agents.hpp>
#include <fuhgame/runtime/play_hud.hpp>
#include <fuhgame/runtime/play_menu.hpp>
#include <fuhglgraphics/procedural/worldgen.hpp>
#include <fuhglgraphics/io/json.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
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

static project::LevelLogic coinLogic() {
    project::LevelLogic logic;
    std::string error;
    const bool ok = project::parseLevelLogic(parse(R"({
        "variables":[{"id":"coins","initial":0,"label":"Münzen","hud":true,"min":0,"max":3}],
        "timers":[{"id":"clock","seconds":2,"autostart":true,"hud":true,"label":"Zeit"}],
        "rules":[
          {"id":"hello","when":{"event":"start"},"then":[{"do":"message","text":"Sammle 3 Münzen!"}]},
          {"id":"coin-a","when":{"event":"zone_enter","source":"a"},"then":[{"do":"add","target":"coins","value":1},{"do":"hide","target":"a"}]},
          {"id":"coin-b","when":{"event":"zone_enter","source":"b"},"then":[{"do":"add","target":"coins","value":5}]},
          {"id":"enough","when":{"event":"variable","source":"coins"},"if":[{"variable":"coins","compare":">=","value":3}],
           "then":[{"do":"win","text":"Alle Münzen!"}],"once":true},
          {"id":"late","when":{"event":"timer","source":"clock"},"then":[{"do":"lose"}]}
        ]})"), logic, error);
    if (!ok) std::fprintf(stderr, "coinLogic: %s\n", error.c_str());
    return logic;
}

static void documentChecks() {
    std::string error;
    auto logic = coinLogic();
    CHECK(logic.variables.size() == 1 && logic.timers.size() == 1 && logic.rules.size() == 5);
    // Round trip through JSON is exact.
    project::LevelLogic again;
    CHECK(project::parseLevelLogic(project::levelLogicJson(logic), again, error) && again == logic);
    const std::set<std::string> placements{"a", "b"}, joints;
    CHECK(project::validateLevelLogic(logic, placements, joints, error));
    // References are checked.
    CHECK(!project::validateLevelLogic(logic, {"a"}, joints, error) && error.find("\"b\"") != std::string::npos);
    auto broken = logic;
    broken.rules[1].actions[0].target = "gold";
    CHECK(!project::validateLevelLogic(broken, placements, joints, error) && error.find("gold") != std::string::npos);
    broken = logic;
    broken.variables[0].initial = 9;
    CHECK(!project::validateLevelLogic(broken, placements, joints, error));
    broken = logic;
    broken.rules.push_back(broken.rules[0]);
    CHECK(!project::validateLevelLogic(broken, placements, joints, error));
    // Strict parser: unknown fields and actions are refused.
    project::LogicRule rule;
    CHECK(!project::parseLogicRule(parse(R"({"id":"r","when":{"event":"start"},"then":[{"do":"explode"}]})"), rule, error));
    CHECK(!project::parseLogicRule(parse(R"({"id":"r","when":{"event":"start"},"then":[{"do":"win","target":"x"}]})"), rule, error));
    CHECK(!project::parseLogicRule(parse(R"({"id":"r","when":{"event":"start"},"then":[]})"), rule, error));
    CHECK(!project::parseLogicRule(parse(R"({"id":"r","when":{"event":"start"},"then":[{"do":"message"}]})"), rule, error));
    CHECK(project::parseLogicRule(parse(R"({"id":"r","when":{"event":"start"},"then":[{"do":"win"}],"color":1})"), rule, error) == false);
    // German description for the editor.
    CHECK(project::describeLogicRule(logic.rules[3]) ==
          "Wenn sich \"coins\" ändert und coins >= 3: gewonnen (nur einmal)");
    // Deleting a placement removes the rules it starts and the actions aimed at it.
    auto forgotten = logic;
    CHECK(project::forgetLogicPlacement(forgotten, "a") == 2 && !forgotten.rule("coin-a") && forgotten.rules.size() == 4);
    // The level document saves and loads the logic block.
    project::Manifest manifest;
    manifest.projectId = "logic-test"; manifest.name = "Logic"; manifest.engineVersion = "0.1.0";
    manifest.startLevel = "levels/start.json";
    project::LevelDocument level;
    level.id = "start";
    level.logic = logic;
    std::string text;
    CHECK(!project::encodeLevel(level, manifest, text, error)); // zones "a"/"b" are not placements
    level.logic.rules.erase(level.logic.rules.begin() + 1, level.logic.rules.begin() + 3);
    project::LevelDocument loaded;
    CHECK(project::encodeLevel(level, manifest, text, error) && project::decodeLevel(text, manifest, loaded, error) &&
          loaded.logic == level.logic);
}

static void runtimeChecks() {
    runtime::GameLogic logic;
    logic.build(coinLogic());
    runtime::LogicRequests requests;
    const double dt = 1.0 / 60.0;
    logic.tick(1, dt, {}, requests);
    CHECK(logic.notices().size() == 1 && logic.notices()[0].text == "Sammle 3 Münzen!");
    CHECK(logic.hudLines().size() == 2 && logic.hudLines()[0] == "Münzen: 0" && logic.hudLines()[1] == "Zeit: 2");
    // Coin a: +1 and hidden; a second enter of the hidden zone does nothing.
    logic.tick(2, dt, {{"a", true}}, requests);
    CHECK(logic.value("coins") == 1.0 && logic.hidden("a") && requests.hiddenChanged);
    logic.tick(3, dt, {{"a", true}}, requests);
    CHECK(logic.value("coins") == 1.0 && !requests.hiddenChanged);
    // Snapshot now, then win via the clamped +5 (max 3) and the variable event.
    const auto saved = logic.snapshot();
    logic.tick(4, dt, {{"b", true}}, requests);
    CHECK(logic.value("coins") == 3.0 && logic.outcome() == runtime::GameOutcome::Won && logic.outcomeText() == "Alle Münzen!");
    // Finished: nothing runs any more, not even the timer rule.
    for (int i = 0; i < 200; ++i) logic.tick(5 + i, dt, {{"b", true}}, requests);
    CHECK(logic.outcome() == runtime::GameOutcome::Won && logic.ruleRuns("late") == 0);
    // Restore the snapshot: one coin, still playing; the timer runs out after 2 s.
    std::string error;
    CHECK(logic.restore(saved, error) && logic.value("coins") == 1.0 && logic.hidden("a") &&
          logic.outcome() == runtime::GameOutcome::Playing);
    int ticks = 0;
    while (logic.outcome() == runtime::GameOutcome::Playing && ticks < 200) logic.tick(10 + ticks++, dt, {}, requests);
    CHECK(logic.outcome() == runtime::GameOutcome::Lost && logic.outcomeText() == "Verloren!");
    CHECK(ticks >= 115 && ticks <= 118); // 2 s minus the 3 ticks before the snapshot
    // A broken snapshot leaves the state alone.
    CHECK(!logic.restore(parse(R"({"values":{}})"), error) && logic.outcome() == runtime::GameOutcome::Lost);

    // Paying is all or nothing (module purchases).
    {
        runtime::GameLogic purse;
        purse.build(coinLogic());
        entity::Registry registry;
        CHECK(purse.setValue("coins", 2.0));
        for (const double cost : {3.0, 2.0, 1.0}) {
            const auto request = registry.create();
            registry.emplace<runtime::SpendRequest>(request, runtime::SpendRequest{"buy", "coins", cost});
            runtime::applySpending(registry, purse);
            bool paid = false;
            std::vector<entity::Entity> answers;
            registry.each<runtime::Spent>([&](entity::Entity e, runtime::Spent& spent) { paid = spent.paid; answers.push_back(e); });
            for (const auto e : answers) registry.destroy(e);
            CHECK(answers.size() == 1 && paid == (cost == 2.0));
        }
        CHECK(purse.value("coins") == 0.0);
        // Several costs at once: a missing or unknown one keeps everything.
        const auto pay = [&](std::vector<std::pair<std::string, double>> more) {
            const auto request = registry.create();
            registry.emplace<runtime::SpendRequest>(request, runtime::SpendRequest{"wall", "coins", 1.0, std::move(more)});
            runtime::applySpending(registry, purse);
            bool paid = false;
            std::vector<entity::Entity> answers;
            registry.each<runtime::Spent>([&](entity::Entity e, runtime::Spent& spent) { paid = spent.paid; answers.push_back(e); });
            for (const auto e : answers) registry.destroy(e);
            return paid;
        };
        CHECK(purse.setValue("coins", 3.0));
        CHECK(!pay({{"unknown", 1.0}}) && purse.value("coins") == 3.0);
        CHECK(!pay({{"coins", 2.5}}) && purse.value("coins") == 3.0); // 1 + 2.5 of the same variable
        CHECK(!pay({{"coins", -1.0}}) && purse.value("coins") == 3.0);
        CHECK(pay({{"coins", 2.0}}) && purse.value("coins") == 0.0);
    }

    // Rules that trigger each other in a circle stop at the cascade limit.
    project::LevelLogic loop;
    std::string parseError;
    CHECK(project::parseLevelLogic(parse(R"({"variables":[{"id":"x"}],"rules":[
        {"id":"go","when":{"event":"start"},"then":[{"do":"add","target":"x","value":1}]},
        {"id":"again","when":{"event":"variable","source":"x"},"then":[{"do":"add","target":"x","value":1}]}]})"), loop, parseError));
    runtime::GameLogic circle;
    circle.build(loop);
    circle.tick(1, dt, {}, requests);
    CHECK(circle.overflowed() && circle.value("x") == double(runtime::GameLogic::cascadeLimit));
    circle.tick(2, dt, {}, requests); // the next tick has a fresh budget (nothing queued now)
    CHECK(circle.value("x") == double(runtime::GameLogic::cascadeLimit));

    // Same input, same result: replay a random sequence twice.
    auto replay = [&](std::uint32_t seed) {
        runtime::GameLogic game;
        game.build(coinLogic());
        std::mt19937 random(seed);
        runtime::LogicRequests r;
        for (int t = 1; t <= 90; ++t) {
            std::vector<runtime::LogicZoneEvent> zones;
            if (random() % 7 == 0) zones.push_back({random() % 2 ? "a" : "b", random() % 2 == 0});
            game.tick(t, dt, zones, r);
        }
        return fuhglgraphics::io::writeJson(game.snapshot());
    };
    CHECK(replay(7) == replay(7));

    // Servo and teleport requests are handed to the host.
    project::LevelLogic requestsLogic;
    CHECK(project::parseLevelLogic(parse(R"({"rules":[{"id":"r","when":{"event":"zone_enter","source":"pad"},
        "then":[{"do":"servo","target":"gate","value":90},{"do":"teleport","target":"home"}]}]})"), requestsLogic, parseError));
    runtime::GameLogic host;
    host.build(requestsLogic);
    host.tick(1, dt, {{"pad", true}}, requests);
    CHECK(requests.servos.size() == 1 && requests.servos[0].first == "gate" && requests.servos[0].second == 90 &&
          requests.teleport && *requests.teleport == "home");

    // Effect actions produce effect requests: start at the event source, stop by asset.
    project::LevelLogic effectLogic;
    CHECK(project::parseLevelLogic(parse(R"({"rules":[
        {"id":"burn","when":{"event":"zone_enter","source":"fire"},"then":[{"do":"effect","target":"flame"}]},
        {"id":"zap","when":{"event":"zone_enter","source":"lamp"},"then":[{"do":"effect","target":"sparks","at":"lamp"}]},
        {"id":"stop-burn","when":{"event":"zone_enter","source":"water"},"then":[{"do":"effect_stop","target":"flame"}]}
    ]})"), effectLogic, parseError));
    runtime::GameLogic fx;
    fx.build(effectLogic);
    fx.tick(1, dt, {{"fire", true}}, requests);
    CHECK(requests.effects.size() == 1 && requests.effects[0].assetId == "flame" &&
          requests.effects[0].anchor == "fire" && !requests.effects[0].stop);
    fx.tick(2, dt, {{"lamp", true}}, requests);
    CHECK(requests.effects.size() == 1 && requests.effects[0].assetId == "sparks" &&
          requests.effects[0].anchor == "lamp" && !requests.effects[0].stop);
    fx.tick(3, dt, {{"water", true}}, requests);
    CHECK(requests.effects.size() == 1 && requests.effects[0].assetId == "flame" &&
          requests.effects[0].stop);
    // Sound action: plays a sound asset, anchored to event source or explicit placement.
    project::LevelLogic soundLogic;
    CHECK(project::parseLevelLogic(parse(R"({"rules":[
        {"id":"ding","when":{"event":"zone_enter","source":"bell"},"then":[{"do":"sound","target":"bell-sound"}]},
        {"id":"boom","when":{"event":"zone_enter","source":"cannon"},"then":[{"do":"sound","target":"boom-sound","at":"cannon"}]}
    ]})"), soundLogic, parseError));
    runtime::GameLogic sfx;
    sfx.build(soundLogic);
    sfx.tick(1, dt, {{"bell", true}}, requests);
    CHECK(requests.sounds.size() == 1 && requests.sounds[0].assetId == "bell-sound" &&
          requests.sounds[0].anchor == "bell");
    sfx.tick(2, dt, {{"cannon", true}}, requests);
    CHECK(requests.sounds.size() == 1 && requests.sounds[0].assetId == "boom-sound" &&
          requests.sounds[0].anchor == "cannon");
    // Combined effect + sound in one rule.
    project::LevelLogic comboLogic;
    CHECK(project::parseLevelLogic(parse(R"({"rules":[
        {"id":"blast","when":{"event":"zone_enter","source":"tnt"},"then":[
            {"do":"effect","target":"explosion","at":"tnt"},
            {"do":"sound","target":"blast-sound","at":"tnt"}
        ]}
    ]})"), comboLogic, parseError));
    runtime::GameLogic combo;
    combo.build(comboLogic);
    combo.tick(1, dt, {{"tnt", true}}, requests);
    CHECK(requests.effects.size() == 1 && requests.effects[0].assetId == "explosion" &&
          requests.effects[0].anchor == "tnt");
    CHECK(requests.sounds.size() == 1 && requests.sounds[0].assetId == "blast-sound" &&
          requests.sounds[0].anchor == "tnt");
    // Sound round-trip through JSON.
    project::LevelLogic soundRoundtrip;
    CHECK(project::parseLevelLogic(project::levelLogicJson(comboLogic), soundRoundtrip, parseError) &&
          soundRoundtrip == comboLogic);
    // Effect round-trip through JSON preserves all fields.
    project::LevelLogic effectRoundtrip;
    CHECK(project::parseLevelLogic(project::levelLogicJson(effectLogic), effectRoundtrip, parseError) &&
          effectRoundtrip == effectLogic);
    // Validation: effect needs a valid asset ID, "at" must be a valid placement ID.
    std::string valError;
    const std::set<std::string> fxPlacements{"fire", "lamp", "water"}, noJoints;
    CHECK(project::validateLevelLogic(effectLogic, fxPlacements, noJoints, valError));
    auto badEffect = effectLogic;
    badEffect.rules[0].actions[0].target = "bad id";
    CHECK(!project::validateLevelLogic(badEffect, fxPlacements, noJoints, valError));
    badEffect = effectLogic;
    badEffect.rules[1].actions[0].at = "";
    CHECK(project::validateLevelLogic(badEffect, fxPlacements, noJoints, valError)); // empty at is fine
    badEffect.rules[1].actions[0].at = "no-such";
    // "at" must be a valid ID format (not necessarily a known placement for effects).
    CHECK(project::validateLevelLogic(badEffect, fxPlacements, noJoints, valError) ||
          valError.find("no-such") == std::string::npos); // at is only checked for validId format
}

/// Coin hunt in the editor: commands, undo, save/reload and a real play run.
static void sessionChecks(const fs::path& source) {
    auto folder = fs::temp_directory_path() / ("fuhgame-logic-test-" + std::to_string(std::random_device{}()));
    fs::copy(source, folder, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    {
        editor::Session session;
        Json response;
        std::string error;
        const auto call = [&](const std::string& line) {
            const bool ok = session.console(line, response, error);
            if (!ok) std::fprintf(stderr, "  %s -> %s\n", line.c_str(), error.c_str());
            return ok;
        };
        CHECK(session.open(folder, error));
        CHECK(call(R"(trigger_create {"id":"coin","size":[2,2,2],"translation":[0,0,-3]})"));
        CHECK(call(R"(logic_set_variable {"variable":{"id":"coins","label":"Münzen","hud":true}})"));
        CHECK(call(R"(logic_set_rule {"rule":{"id":"take","when":{"event":"zone_enter","source":"coin-1"},"then":[{"do":"add","target":"coins","value":1},{"do":"hide","target":"coin-1"}]}})"));
        CHECK(response.at("text").str == "Wenn jemand \"coin-1\" betritt: coins + 1, \"coin-1\" verstecken");
        CHECK(call(R"(logic_set_rule {"rule":{"id":"done","when":{"event":"variable","source":"coins"},"if":[{"variable":"coins","compare":">=","value":1}],"then":[{"do":"win","text":"Geschafft!"}]}})"));
        CHECK(session.level().logic.rules.size() == 2);
        // Invalid references and deleting a used variable are refused; the document stays.
        CHECK(!session.console(R"(logic_set_rule {"rule":{"id":"bad","when":{"event":"timer","source":"none"},"then":[{"do":"win"}]}})", response, error));
        CHECK(!session.console(R"(logic_delete {"kind":"variable","id":"coins"})", response, error));
        CHECK(session.level().logic.rules.size() == 2 && session.level().logic.variables.size() == 1);
        // Undo/redo of a rule.
        CHECK(call("command_undo") && session.level().logic.rules.size() == 1 && call("command_redo") &&
              session.level().logic.rules.size() == 2);
        CHECK(call("logic_get") && response.at("ruleTexts").size() == 2);
        CHECK(call("project_save"));
    }
    editor::Session session;
    Json response;
    std::string error;
    const auto call = [&](const std::string& line) {
        const bool ok = session.console(line, response, error);
        if (!ok) std::fprintf(stderr, "  %s -> %s\n", line.c_str(), error.c_str());
        return ok;
    };
    CHECK(session.open(folder, error) && session.level().logic.rules.size() == 2);
    CHECK(call("game_play") && call(R"(game_step {"ticks":1})"));
    CHECK(response.at("logic").at("outcome").str == "playing" && response.at("logic").at("hud")[0].str == "Münzen: 0");
    // Walk north (-Z) into the coin.
    bool won = false;
    for (int i = 0; i < 20 && !won; ++i) {
        CHECK(call(R"(game_step {"ticks":10,"move":[0,-1]})"));
        won = response.at("logic").at("outcome").str == "won";
    }
    CHECK(won);
    CHECK(response.at("logic").at("values").at("coins").number == 1 && response.at("logic").at("hidden")[0].str == "coin-1" &&
          response.at("logic").at("outcomeText").str == "Geschafft!");
    // The finished game ignores input: the player stays put.
    const auto before = response.at("player");
    CHECK(call(R"(game_step {"ticks":30,"move":[0,-1]})"));
    CHECK(std::abs(response.at("player")[2].number - before[2].number) < 0.05);
    // Restart: fresh logic, back at the start.
    CHECK(call("game_restart") && call(R"(game_step {"ticks":1})") && response.at("logic").at("outcome").str == "playing" &&
          response.at("logic").at("values").at("coins").number == 0);
    CHECK(call(R"(game_logic_set {"variable":"coins","value":5})") && response.at("logic").at("values").at("coins").number == 5);
    CHECK(!session.console(R"(game_logic_set {"variable":"gold","value":5})", response, error));
    CHECK(call("game_stop") && !session.dirty());
    // Deleting the coin removes its rule; undo brings both back.
    CHECK(call(R"(level_delete {"id":"coin-1"})") && session.level().logic.rules.size() == 1 && call("command_undo") &&
          session.level().logic.rules.size() == 2);
    std::error_code ignored;
    fs::remove_all(folder, ignored);
}

/// The example "Schatzsuche": collect three lanterns, then open the chest.
static void treasureChecks(const fs::path& project) {
    editor::Session session;
    Json response;
    std::string error;
    const auto call = [&](const std::string& line) {
        const bool ok = session.console(line, response, error);
        if (!ok) std::fprintf(stderr, "  %s -> %s\n", line.c_str(), error.c_str());
        return ok;
    };
    CHECK(session.open(project, error) && call("game_play"));
    auto walkTo = [&](double x, double z) {
        for (int i = 0; i < 120; ++i) {
            if (!call(R"(game_step {"ticks":1})")) return false;
            const double dx = x - response.at("player")[0].number, dz = z - response.at("player")[2].number;
            const double d = std::sqrt(dx * dx + dz * dz);
            if (d < 0.6 || response.at("logic").at("outcome").str != "playing") return true;
            if (!call("game_step {\"ticks\":5,\"move\":[" + std::to_string(dx / d) + "," + std::to_string(dz / d) + "]}"))
                return false;
        }
        return false;
    };
    auto found = [&] { return response.at("logic").at("values").at("found").number; };
    // The chest refuses to open early.
    CHECK(walkTo(0, -15) && found() == 1 && response.at("logic").at("outcome").str == "playing");
    CHECK(walkTo(0, -5) && walkTo(4, -10) && found() == 2);
    // Save in the middle, play on, then load: two lanterns, the same place and time.
    CHECK(call(R"(game_save {"slot":"middle"})"));
    const auto savedPlayer = response.at("player");
    const auto savedTime = response.at("logic").at("timers").at("clock").at("remaining").number;
    CHECK(walkTo(-4, -10) && found() == 3);
    CHECK(call(R"(game_load {"slot":"middle"})") && found() == 2 && response.at("logic").at("hidden").size() == 2 &&
          std::abs(response.at("player")[0].number - savedPlayer[0].number) < 0.05 &&
          std::abs(response.at("player")[2].number - savedPlayer[2].number) < 0.05 &&
          std::abs(response.at("logic").at("timers").at("clock").at("remaining").number - savedTime) < 0.02);
    CHECK(call("game_saves") && response.at("saves").size() == 1 && response.at("saves")[0].str == "middle");
    CHECK(call(R"(game_step {"ticks":1})"));
    CHECK(walkTo(-4, -10) && found() == 3 && response.at("logic").at("hidden").size() == 3);
    CHECK(walkTo(0, -14.5) && response.at("logic").at("outcome").str == "won" &&
          response.at("logic").at("outcomeText").str == "Schatz gefunden!");
    bool early = false;
    for (const auto& notice : response.at("logic").at("notices").arr)
        early = early || notice.at("rule").str == "too-early";
    CHECK(early);
    CHECK(call("game_stop") && !session.dirty());
    // A changed level still takes the old save, the run goes on where it was; bad slot names are refused.
    CHECK(call(R"(level_set_camera {"camera":"above"})"));
    CHECK(call(R"(game_load {"slot":"middle"})") && found() == 2 && std::abs(response.at("player")[0].number - savedPlayer[0].number) < 0.05);
    CHECK(call("game_stop"));
    CHECK(!session.console(R"(game_save {"slot":"../x"})", response, error));
}

/// Bodies come back where they were saved, with their speed.
static void bodySaveChecks(const fs::path& source) {
    auto folder = fs::temp_directory_path() / ("fuhgame-save-test-" + std::to_string(std::random_device{}()));
    fs::copy(source, folder, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    editor::Session session;
    Json response;
    std::string error;
    const auto call = [&](const std::string& line) {
        const bool ok = session.console(line, response, error);
        if (!ok) std::fprintf(stderr, "  %s -> %s\n", line.c_str(), error.c_str());
        return ok;
    };
    CHECK(session.open(folder, error) && call(R"(body_create {"id":"ball","shape":"ball","translation":[0,4,-4]})"));
    CHECK(call("game_play") && call(R"(game_step {"ticks":20})"));
    const auto saved = response.at("bodies").at("list")[0].at("center");
    CHECK(call(R"(game_save {"slot":"falling"})") && call(R"(game_step {"ticks":120})"));
    CHECK(std::abs(response.at("bodies").at("list")[0].at("center")[1].number - saved[1].number) > 0.5);
    CHECK(call(R"(game_load {"slot":"falling"})"));
    const auto loaded = response.at("bodies").at("list")[0].at("center");
    CHECK(std::abs(loaded[1].number - saved[1].number) < 0.02 && std::abs(loaded[2].number - saved[2].number) < 0.02);
    // The same next ticks as without saving: still falling, not resting.
    CHECK(call(R"(game_step {"ticks":5})") && response.at("bodies").at("list")[0].at("center")[1].number < loaded[1].number);
    CHECK(call("game_stop"));
    std::error_code ignored;
    fs::remove_all(folder, ignored);
}

/// M6 basis: the navigation grid finds a way around a wall; NPCs see, chase,
/// touch once, patrol, and come back from a save.
static void menuChecks() {
    using runtime::MenuAction;
    using runtime::MenuScreen;
    runtime::PlayMenu menu;
    CHECK(!menu.open() && menu.activate() == MenuAction::None && menu.back() == MenuAction::None);
    // Start screen: name, three items, no save -> "Weiterspielen" is skipped.
    { // further modes: a page each, with a save game and starts of their own
        runtime::PlayMenu modes;
        modes.setModes({{"Endless", {"Harbour", "Market"}, true}, {"Race", {"Harbour"}, false}});
        modes.openTitle("Spiel", false);
        CHECK(modes.items().size() == 5 && modes.items()[2].action == runtime::MenuAction::Mode && !modes.select(1));
        CHECK(modes.select(3) && modes.activate() == runtime::MenuAction::None && modes.title() == "Race" && !modes.items()[0].enabled && !modes.onGraphicsPage());
        CHECK(modes.back() == runtime::MenuAction::None && modes.title() == "Spiel" && modes.selected() == 3);
        CHECK(modes.select(2) && modes.activate() == runtime::MenuAction::None && modes.items().size() == 4);
        modes.setCanLoad(false); // that is about the game itself
        CHECK(modes.items()[0].enabled && modes.select(2) && modes.activate() == runtime::MenuAction::NewGame && !modes.open());
        CHECK(modes.chosenMode() == 0 && modes.chosenStart() == 1);
        modes.openTitle("Spiel", false);
        CHECK(modes.activate() == runtime::MenuAction::NewGame && modes.chosenMode() == -1);
        modes.setModes({{"Endless", {}, false, "Free a place first"}});
        modes.openTitle("Spiel", false);
        modes.openModePage(0);
        CHECK(modes.items().size() == 3 && !modes.items()[1].enabled && modes.selected() == 2);
        modes.openPause(false);
        CHECK(modes.items()[modes.items().size() - 2].action == runtime::MenuAction::Title);
    }
    menu.openTitle("Nachtwache", false, {"Karte: jemand"});
    CHECK(menu.credits().size() == runtime::engineCredits().size() + 1 && menu.credits().front() == "Karte: jemand");
    CHECK(menu.screen() == MenuScreen::Title && menu.title() == "Nachtwache" && menu.items().size() == 3);
    CHECK(!menu.items()[1].enabled && !menu.select(1));
    menu.move(1);
    CHECK(menu.selected() == 2);
    menu.move(1);
    CHECK(menu.selected() == 0); // wraps
    CHECK(menu.back() == MenuAction::Quit && menu.open());
    CHECK(menu.activate() == MenuAction::NewGame && !menu.open());
    CHECK(runtime::engineCredits().front() == "Powered by FuhGameEngine by FuhMhanShu");
    // Pause menu: Weiter, Speichern, Laden, Neu anfangen, Beenden.
    menu.openPause(true);
    CHECK(menu.screen() == MenuScreen::Pause && menu.items().size() == 5 && menu.items()[2].enabled);
    menu.move(-1);
    CHECK(menu.selected() == 4 && menu.activate() == MenuAction::Quit && menu.open());
    CHECK(menu.select(1) && menu.activate() == MenuAction::Save && menu.open());
    menu.setNotice("Gespeichert");
    CHECK(menu.notice() == "Gespeichert");
    menu.setCanLoad(false);
    CHECK(!menu.items()[2].enabled && !menu.select(2));
    CHECK(menu.back() == MenuAction::Resume && !menu.open() && menu.notice().empty());
    menu.openPause(true);
    CHECK(menu.select(2) && menu.activate() == MenuAction::Load && !menu.open());
    { // Cutscenes: skip the running one, see others again
        runtime::PlayMenu scenes;
        scenes.setScenes(true, {"The smith", "The gate"});
        scenes.openPause(true);
        CHECK(scenes.items().size() == 7 && scenes.items()[1].action == MenuAction::Skip && scenes.items()[5].action == MenuAction::Scenes);
        CHECK(scenes.select(5) && scenes.activate() == MenuAction::None && scenes.items().size() == 3 && scenes.items()[0].label == "The smith" && !scenes.onOptions());
        CHECK(scenes.select(1) && scenes.activate() == MenuAction::Replay && scenes.chosenScene() == 1 && !scenes.open());
        scenes.openPause(true);
        CHECK(scenes.select(1) && scenes.activate() == MenuAction::Skip && !scenes.open());
        scenes.setScenes(false, {});
        scenes.openPause(true);
        CHECK(scenes.items().size() == 5);
    }
    // Layout: one rectangle per item, inside the view, stacked without overlap.
    menu.openPause(true);
    const auto rects = runtime::menuItemRects(menu, 960, 540, 1.f);
    CHECK(rects.size() == 5);
    for (std::size_t i = 0; i < rects.size(); ++i) {
        CHECK(rects[i].x >= 0.f && rects[i].x + rects[i].w <= 960.f && rects[i].y + rects[i].h <= 540.f);
        if (i) CHECK(rects[i].y >= rects[i - 1].y + rects[i - 1].h);
        CHECK(rects[i].contains(rects[i].x + rects[i].w * 0.5f, rects[i].y + rects[i].h * 0.5f));
    }
    {
        // The longest pause menu: modes, language, graphics and volumes; "Beenden" stays above the hint.
        runtime::PlayMenu full;
        full.setModes({{"Endlos", {"Adorf"}, true, ""}});
        full.setLanguage("Deutsch");
        full.setGraphics(runtime::graphicsOptions(true));
        full.setVolumes(7, 10);
        full.openPause(true);
        CHECK(full.items().size() == 7); // the settings stand on a page of their own
        for (const auto [w, h] : {std::pair{960, 540}, {1280, 720}, {1920, 1080}}) {
            const float s = float(h) / 540.f;
            const auto items = runtime::menuItemRects(full, w, h, s);
            CHECK(items.back().y + items.back().h <= float(h) - 40.f * s && items.front().y >= float(h) * 0.2f);
            for (std::size_t i = 1; i < items.size(); ++i) CHECK(items[i].y >= items[i - 1].y + items[i - 1].h);
        }
    }
    menu.close();
    // Start screen with volumes and as many credits as a game may have: the last item stays above them.
    menu.setVolumes(0.7f, 1.f);
    for (const std::size_t lines : {0u, 4u, 8u}) {
        menu.openTitle("Spiel", true, std::vector<std::string>(lines, "Quelle"));
        const auto items = runtime::menuItemRects(menu, 960, 540, 1.f);
        CHECK(items.size() == 5 && items.front().y >= 540.f * 0.2f);
        CHECK(items.back().y + items.back().h <= 540.f - 8.f - 15.5f * float(menu.credits().size() + 1));
        for (std::size_t i = 1; i < items.size(); ++i) CHECK(items[i].y >= items[i - 1].y + items[i - 1].h);
        menu.close();
    }
    CHECK(runtime::menuItemRects(menu, 960, 540, 1.f).empty());
    // A mode with many starts: two columns, nothing overlaps, everything stays above the credits.
    for (const std::size_t many : {10u, 11u, 16u, 24u}) {
        runtime::PlayMenu long_;
        long_.setModes({{"Endlos", std::vector<std::string>(many, "Markneukirchen"), true, ""}});
        long_.openTitle("Spiel", true, std::vector<std::string>(6, "Quelle"));
        long_.openModePage(0);
        CHECK(long_.items().size() == many + 2);
        const auto items = runtime::menuItemRects(long_, 960, 540, 1.f);
        CHECK(items.size() == many + 2);
        for (std::size_t i = 0; i < items.size(); ++i) {
            CHECK(items[i].x >= 0.f && items[i].x + items[i].w <= 960.f && items[i].y + items[i].h <= items.back().y + items.back().h);
            for (std::size_t k = 0; k < i; ++k)
                CHECK(items[k].x + items[k].w <= items[i].x || items[i].x + items[i].w <= items[k].x || items[k].y + items[k].h <= items[i].y || items[i].y + items[i].h <= items[k].y);
        }
        CHECK(items.back().y + items.back().h <= 540.f - 8.f - 15.5f * float(long_.credits().size() + 1));
    }
}

static void npcGridChecks() {
    fuhglgraphics::procedural::GeneratedWorld ground;
    ground.gridW = ground.gridH = 41;
    ground.sizeX = ground.sizeZ = 40.f;
    ground.heightScale = 1.f;
    ground.waterLevelWorld = -5.f;
    ground.heightmap.assign(41 * 41, 0.f);
    physics::CollisionWorld collision(ground);
    CHECK(collision.addBox({{{-6.f, 0.f, -0.2f}, {6.f, 3.f, 0.2f}}}));
    std::string error;
    runtime::NavGrid grid;
    CHECK(grid.build(collision, {-15.f, -15.f}, {15.f, 15.f}, {{0.f, 0.f, 5.f}}, 0.4f, 1.8f, error));
    CHECK(grid.width() == 60 && grid.depth() == 60 && grid.walkableCount() > 2500);
    int x, z;
    CHECK(grid.cellAt({0.f, 0.f, 0.f}, x, z) && !grid.walkable(x, z));
    std::vector<fuhgl::math::Vec3> path;
    CHECK(grid.findPath({0.f, 0.f, 5.f}, {0.f, 0.f, -5.f}, path) && path.size() >= 3);
    double length = 0;
    for (std::size_t i = 1; i < path.size(); ++i)
        length += std::hypot(path[i].x - path[i - 1].x, path[i].z - path[i - 1].z);
    CHECK(length > 13.0 && length < 20.0); // around the 12 m wall, not through it
    for (const auto& p : path) CHECK(!(std::abs(p.x) < 6.3f && std::abs(p.z) < 0.5f));

    // A shared field finds ways as short as A*; obstacles close it, open it and need no new grid.
    const auto metres = [](const std::vector<fuhgl::math::Vec3>& way) {
        double sum = 0;
        for (std::size_t i = 1; i < way.size(); ++i) sum += std::hypot(way[i].x - way[i - 1].x, way[i].z - way[i - 1].z);
        return sum;
    };
    runtime::NavGrid::Field field;
    std::vector<fuhgl::math::Vec3> way;
    CHECK(grid.buildField({0.f, 0.f, -5.f}, field) && grid.followField({0.f, 0.f, 5.f}, field, way));
    CHECK(std::abs(metres(way) - length) < 1.0);
    CHECK(way.back().z < -4.5f);
    const auto before = grid.revision();
    grid.setObstacle("east", {10.5f, 0.f, 0.f}, 4.5f, 0.3f, 0.f); // from the wall to the east edge
    CHECK(grid.revision() != before && grid.walkable(0, 0));
    CHECK(grid.buildField({0.f, 0.f, -5.f}, field) && grid.followField({5.f, 0.f, 5.f}, field, way));
    CHECK(std::any_of(way.begin(), way.end(), [](const auto& p) { return p.x < -5.5f; })); // the long way round
    grid.setObstacle("west", {-10.5f, 0.f, 0.f}, 0.3f, 4.5f, 1.5707963f); // turned by 90 degrees: the same kind of bar
    CHECK(grid.buildField({0.f, 0.f, -5.f}, field) && !grid.followField({0.f, 0.f, 5.f}, field, way) && way.empty());
    CHECK(!grid.findPath({0.f, 0.f, 5.f}, {0.f, 0.f, -5.f}, way));
    grid.removeObstacle("east");
    CHECK(grid.buildField({0.f, 0.f, -5.f}, field) && grid.followField({0.f, 0.f, 5.f}, field, way));
    CHECK(std::any_of(way.begin(), way.end(), [](const auto& p) { return p.x > 5.5f; }));
    grid.removeObstacle("west");
    // Walls that can be broken: a free way wins, then the weakest; the walker stops in front of it.
    {
        std::string block;
        grid.setObstacle("weak", {10.5f, 0.f, 0.f}, 4.5f, 0.3f, 0.f, 10100.f);
        CHECK(grid.buildField({0.f, 0.f, -5.f}, field) && grid.followField({5.f, 0.f, 5.f}, field, way, &block));
        CHECK(block.empty() && way.back().z < -4.5f);
        grid.setObstacle("strong", {-10.5f, 0.f, 0.f}, 4.5f, 0.3f, 0.f, 10900.f);
        CHECK(grid.buildField({0.f, 0.f, -5.f}, field) && grid.followField({-5.f, 0.f, 5.f}, field, way, &block));
        CHECK(block == "weak" && way.back().z > 0.4f && way.back().x > 5.5f);
        const auto a = grid.besidePoint("weak", way.back(), 0.1f), b = grid.besidePoint("weak", way.back(), 0.9f);
        CHECK(b.x - a.x > 4.f && a.z > 0.6f && b.z > 0.6f && grid.facing("weak", a).z < -0.9f);
        CHECK(grid.followField({-5.f, 0.f, 5.f}, field, way) && way.back().z < -4.5f); // the whole way for a preview
        // Step by step: only as far as needed, and the same distances as in one go.
        runtime::NavGrid::Field near;
        CHECK(grid.startField({0.f, 0.f, -5.f}, near) && grid.reachField({1.f, 0.f, -3.f}, near));
        const auto known = [&] { std::size_t n = 0; for (const float cost : near.cost) n += cost < runtime::NavGrid::unreachable; return n; };
        const auto few = known();
        std::vector<fuhgl::math::Vec3> first, second;
        CHECK(grid.followField({1.f, 0.f, -3.f}, near, first) && grid.followField({1.f, 0.f, -3.f}, field, second) && first.size() == second.size());
        CHECK(grid.reachField({-5.f, 0.f, 5.f}, near) && known() > few && grid.followField({-5.f, 0.f, 5.f}, near, first) && grid.followField({-5.f, 0.f, 5.f}, field, second) && first.size() == second.size());
        for (std::size_t c = 0; c < near.cost.size(); ++c) CHECK(near.cost[c] >= field.cost[c] && (near.cost[c] == field.cost[c] || near.cost[c] >= float(near.done) * runtime::NavGrid::cell));
        CHECK(!grid.reachField({500.f, 0.f, 500.f}, near));
        CHECK(!grid.findPath({0.f, 0.f, 5.f}, {0.f, 0.f, -5.f}, way)); // without a field it is a wall
        grid.removeObstacle("weak");
        grid.removeObstacle("strong");
    }
    // A walker on a route turns round when the way in front of it closes.
    {
        project::PlacedNpc npc;
        npc.placement = "horde";
        npc.origin = {4.f, 0.f, 5.f};
        npc.npc.speed = 3;
        runtime::NpcAgents agents;
        std::size_t slot = 0;
        std::vector<runtime::LogicZoneEvent> none;
        CHECK(agents.build({}, collision, error, {{-7.f, 0.f, -7.f}, {7.f, 0.f, 7.f}}));
        CHECK(agents.add(npc, slot, error, {{0.f, 0.f, -5.f}}));
        const auto tick = [&](int count) { for (int i = 0; i < count; ++i) agents.tick(collision, {0.f, 0.f, -14.f}, 0.35f, 1.8f, 1.f / 60.f, {}, none); };
        tick(40);
        CHECK(agents.agent(slot).feet.x > 4.5f);
        agents.setObstacle("gate", {11.f, 0.f, 0.f}, 5.f, 0.3f, 0.f);
        tick(200);
        CHECK(agents.agent(slot).feet.x < 0.f);
        tick(400);
        CHECK(agents.takeArrivals().size() == 1);
        // Shut in: it walks to the wall, faces it and strikes until the wall is gone.
        npc.placement = "breaker";
        CHECK(agents.add(npc, slot, error, {{0.f, 0.f, -5.f}}));
        agents.setStrength(slot, 1.f);
        agents.setObstacle("gate", {11.f, 0.f, 0.f}, 5.f, 0.3f, 0.f, 10100.f);
        agents.setObstacle("back", {-11.f, 0.f, 0.f}, 5.f, 0.3f, 0.f, 10500.f);
        tick(400);
        CHECK(agents.agent(slot).striking && agents.agent(slot).block == "gate" && agents.agent(slot).feet.z > 0.5f);
        agents.removeObstacle("gate");
        tick(1);
        CHECK(!agents.agent(slot).striking);
        tick(500);
        CHECK(agents.takeArrivals().size() == 1);
    }

    // A gate: its wings stay closed, the passage is free and preferred to breaking a wall.
    {
        std::string block;
        grid.setObstacle("weak", {10.5f, 0.f, 0.f}, 4.5f, 0.3f, 0.f, 60.f);
        grid.setObstacle("gate", {-10.5f, 0.f, 0.f}, 4.5f, 0.3f, 0.f, 10900.f, 1.5f);
        CHECK(grid.buildField({0.f, 0.f, -5.f}, field) && grid.followField({-5.f, 0.f, 5.f}, field, way, &block));
        CHECK(block.empty() && way.back().z < -4.5f);
        for (std::size_t i = 1; i < way.size(); ++i)
            for (float t = 0.f; t <= 1.f; t += 0.02f) CHECK(!grid.forbidden(way[i - 1] + (way[i] - way[i - 1]) * t));
        CHECK(grid.forbidden({-13.f, 0.f, 0.f}) && !grid.forbidden({-10.5f, 0.f, 0.f}));
        grid.setObstacle("gate", {-10.5f, 0.f, 0.f}, 4.5f, 0.3f, 0.f, 10900.f); // shut again
        CHECK(grid.forbidden({-10.5f, 0.f, 0.f}));
        CHECK(grid.buildField({0.f, 0.f, -5.f}, field) && grid.followField({-5.f, 0.f, 5.f}, field, way, &block) && block == "weak");
        grid.removeObstacle("weak");
        grid.removeObstacle("gate");
    }
    // A river across the whole area: only the bridge leads over it, without one there is no way.
    {
        auto valley = ground;
        fuhglgraphics::water::River river;
        for (const auto& p : {fuhgl::math::Vec3{-20.f, -0.4f, 6.f}, fuhgl::math::Vec3{20.f, -0.4f, 6.f}, fuhgl::math::Vec3{20.f, -0.4f, 10.f}, fuhgl::math::Vec3{-20.f, -0.4f, 10.f}}) {
            const float vertex[fuhgl::render::MeshData::kFloatsPerVertex] = {p.x, p.y, p.z, 0, 1, 0};
            river.surface.vertices.insert(river.surface.vertices.end(), std::begin(vertex), std::end(vertex));
        }
        river.surface.indices = {0, 2, 1, 0, 3, 2};
        valley.geoRivers.push_back(river);
        for (int i = 0; i < 41; ++i)
            for (int j = 27; j <= 29; ++j) valley.heightmap[std::size_t(j * 41 + i)] = -0.8f; // z 7..9: shallow, easy to step into
        for (const bool bridge : {false, true}) {
            physics::CollisionWorld world(valley);
            if (bridge) CHECK(world.addBox({{{7.f, -0.2f, 5.f}, {10.f, 0.1f, 11.f}}}));
            runtime::NavGrid wet;
            CHECK(wet.build(world, {-15.f, -15.f}, {15.f, 15.f}, {{0.f, 0.f, 4.f}, {0.f, 0.f, 13.f}}, 0.4f, 1.8f, error));
            CHECK(wet.cellAt({0.f, 0.f, 8.f}, x, z) && !wet.walkable(x, z) && wet.forbidden({0.f, -0.8f, 8.f}));
            CHECK(wet.findPath({-5.f, 0.f, 4.f}, {-5.f, 0.f, 13.f}, way) == bridge);
            for (std::size_t i = 1; bridge && i < way.size(); ++i)
                for (float t = 0.f; t <= 1.f; t += 0.02f) {
                    const auto p = way[i - 1] + (way[i] - way[i - 1]) * t;
                    CHECK(!wet.forbidden(p) && (p.z < 6.8f || p.z > 9.2f || (p.x > 6.7f && p.x < 10.3f)));
                }
        }
    }

    const auto run = [&](fuhgl::math::Vec3 player, int ticks, std::vector<runtime::LogicZoneEvent>& touches,
                         runtime::NpcAgents& agents, const char* behavior) {
        project::PlacedNpc npc;
        npc.placement = "enemy";
        npc.origin = {0.f, 0.f, 5.f};
        npc.npc.behavior = behavior;
        npc.npc.sight = 30;
        npc.npc.speed = 3;
        CHECK(agents.build({npc}, collision, error));
        for (int i = 0; i < ticks; ++i) agents.tick(collision, player, 0.35f, 1.8f, 1.f / 60.f, {}, touches);
    };
    std::vector<runtime::LogicZoneEvent> touches;
    runtime::NpcAgents hidden;
    run({0.f, 0.f, -5.f}, 60, touches, hidden, "chase"); // behind the wall: unseen, waits
    CHECK(!hidden.agent(0).sees && hidden.agent(0).mode == runtime::NpcMode::Idle && touches.empty());
    runtime::NpcAgents chaser;
    run({4.f, 0.f, 9.f}, 240, touches, chaser, "chase");
    CHECK(chaser.agent(0).sees && chaser.agent(0).touching && touches.size() == 1 && touches[0].npc &&
          touches[0].placement == "enemy");
    runtime::NpcAgents again; // deterministic
    std::vector<runtime::LogicZoneEvent> second;
    run({4.f, 0.f, 9.f}, 240, second, again, "chase");
    CHECK(again.agent(0).feet.x == chaser.agent(0).feet.x && again.agent(0).feet.z == chaser.agent(0).feet.z);
    runtime::NpcAgents patrol;
    run({0.f, 0.f, -12.f}, 60, touches, patrol, "patrol"); // unseen: walks towards +X
    CHECK(patrol.agent(0).mode == runtime::NpcMode::Patrol && patrol.agent(0).feet.x > 2.f);
    const auto saved = patrol.states();
    run({0.f, 0.f, -12.f}, 0, touches, patrol, "patrol"); // rebuilt at home
    CHECK(patrol.agent(0).feet.x == 0.f && patrol.restore(saved, error) && patrol.agent(0).feet.x == saved[0].feet.x);
    auto wrong = saved;
    wrong[0].placement = "other";
    CHECK(!patrol.restore(wrong, error));
    runtime::NpcAgents guard;
    run({4.f, 0.f, 9.f}, 60, touches, guard, "guard");
    CHECK(guard.agent(0).feet.x == 0.f && guard.agent(0).feet.z == 5.f && guard.agent(0).sees);
}

/// npc_create, an NPC that catches the player (npc_touch -> lose), save/load.
static void npcSessionChecks(const fs::path& source) {
    auto folder = fs::temp_directory_path() / ("fuhgame-npc-test-" + std::to_string(std::random_device{}()));
    fs::copy(source, folder, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    editor::Session session;
    Json response;
    std::string error;
    const auto call = [&](const std::string& line) {
        const bool ok = session.console(line, response, error);
        if (!ok) std::fprintf(stderr, "  %s -> %s\n", line.c_str(), error.c_str());
        return ok;
    };
    CHECK(session.open(folder, error));
    CHECK(!session.console(R"(npc_create {"behavior":"dance"})", response, error));
    CHECK(!session.console(R"(npc_create {"speed":20})", response, error));
    CHECK(call(R"(npc_create {"behavior":"chase","speed":3,"sight":20,"translation":[0,0,-8]})") &&
          response.at("asset").str == "chase-1" && response.at("placement").str == "chase-1-1");
    CHECK(call(R"(logic_set_rule {"rule":{"id":"caught","when":{"event":"npc_touch","source":"chase-1-1"},"then":[{"do":"lose","text":"Erwischt!"}]}})"));
    CHECK(response.at("text").str == "Wenn \"chase-1-1\" den Spieler berührt: verloren");
    CHECK(call("game_play") && call(R"(game_step {"ticks":30})"));
    CHECK(response.at("npcs").size() == 1 && response.at("navigation").at("walkable").number > 100);
    CHECK(response.at("npcs")[0].at("mode").str == "chase" && response.at("npcs")[0].at("sees").boolean);
    CHECK(call(R"(game_save {"slot":"npc"})"));
    const auto saved = response.at("npcs")[0].at("feet");
    bool lost = false;
    for (int i = 0; i < 40 && !lost; ++i) {
        CHECK(call(R"(game_step {"ticks":10})"));
        lost = response.at("logic").at("outcome").str == "lost";
    }
    CHECK(lost && response.at("logic").at("outcomeText").str == "Erwischt!" && response.at("npcs")[0].at("touching").boolean);
    CHECK(call(R"(game_load {"slot":"npc"})") && response.at("logic").at("outcome").str == "playing");
    CHECK(std::abs(response.at("npcs")[0].at("feet")[0].number - saved[0].number) < 0.02 &&
          std::abs(response.at("npcs")[0].at("feet")[2].number - saved[2].number) < 0.02);
    // Hiding the NPC (e.g. "defeated") stops it.
    CHECK(call("game_stop"));
    CHECK(call(R"(logic_set_rule {"rule":{"id":"gone","when":{"event":"start"},"then":[{"do":"hide","target":"chase-1-1"}]}})"));
    CHECK(call("game_play") && call(R"(game_step {"ticks":120})") && response.at("logic").at("outcome").str == "playing" &&
          std::abs(response.at("npcs")[0].at("feet")[2].number + 8.0) < 0.05);
    CHECK(call("game_stop"));
    // Deleting the NPC removes its rule.
    CHECK(call(R"(level_delete {"id":"chase-1-1"})"));
    bool caughtLeft = false;
    for (const auto& rule : session.level().logic.rules) caughtLeft = caughtLeft || rule.id == "caught";
    CHECK(!caughtLeft);
    std::error_code ignored;
    fs::remove_all(folder, ignored);
}

/// The example "Nachtwache": two watchmen patrol; the turned one walks the other way.
static void nightWatchChecks(const fs::path& project) {
    editor::Session session;
    Json response;
    std::string error;
    const auto call = [&](const std::string& line) {
        const bool ok = session.console(line, response, error);
        if (!ok) std::fprintf(stderr, "  %s -> %s\n", line.c_str(), error.c_str());
        return ok;
    };
    CHECK(session.open(project, error) && session.npcs().size() == 2 && call("game_play"));
    CHECK(call(R"(game_step {"ticks":120})") && response.at("npcs").size() == 2);
    const auto& npcs = response.at("npcs");
    CHECK(npcs[0].at("mode").str == "patrol" && npcs[0].at("feet")[0].number > -5.0);  // to +X
    CHECK(npcs[1].at("mode").str == "patrol" && npcs[1].at("feet")[0].number < 5.0);   // turned: to -X
    // Standing at the start is safe: they never see that far.
    CHECK(call(R"(game_step {"ticks":600})") && response.at("logic").at("outcome").str == "playing");
    CHECK(call("game_stop") && !session.dirty());
}

int main(int argc, char** argv) {
    // Save games of the tests go to a fresh temporary folder.
    const auto saves = fs::temp_directory_path() / ("fuhgame-saves-" + std::to_string(std::random_device{}()));
#if defined(_WIN32)
    _putenv_s("FUHGAME_SAVE_DIR", saves.string().c_str());
#else
    setenv("FUHGAME_SAVE_DIR", saves.string().c_str(), 1);
#endif
    // The end-banner's R must bypass modules which stop ticking at Won/Lost.
    using runtime::GameOutcome;
    CHECK(!runtime::restartKeyStartsFresh(GameOutcome::Playing, true));
    CHECK(runtime::restartKeyStartsFresh(GameOutcome::Playing, false));
    for (const auto outcome : {GameOutcome::Won, GameOutcome::Lost}) {
        CHECK(runtime::restartKeyStartsFresh(outcome, true));
        CHECK(runtime::restartKeyStartsFresh(outcome, false));
    }
    documentChecks();
    runtimeChecks();
    if (argc > 1) sessionChecks(argv[1]);
    if (argc > 2) treasureChecks(argv[2]);
    if (argc > 1) bodySaveChecks(argv[1]);
    npcGridChecks();
    menuChecks();
    if (argc > 1) npcSessionChecks(argv[1]);
    if (argc > 3) nightWatchChecks(argv[3]);
    std::error_code ignored;
    fs::remove_all(saves, ignored);
    if (failures) std::fprintf(stderr, "%d check(s) failed\n", failures);
    else std::puts("game logic: document, runtime and editor checks passed");
    return failures ? 1 : 0;
}

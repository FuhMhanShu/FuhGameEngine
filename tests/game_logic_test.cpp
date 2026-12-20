// Game rules (M5): level logic document, the deterministic runtime and the
// editor commands, including a coin hunt that is won in a real play run.
#include <fuhgame/editor/session.hpp>
#include <fuhgame/project/level.hpp>
#include <fuhgame/project/level_logic.hpp>
#include <fuhgame/runtime/game_logic.hpp>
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
    // A changed level refuses the old save; bad slot names are refused.
    CHECK(call(R"(level_set_camera {"camera":"above"})"));
    CHECK(!session.console(R"(game_load {"slot":"middle"})", response, error) && error.find("changed") != std::string::npos);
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

int main(int argc, char** argv) {
    // Save games of the tests go to a fresh temporary folder.
    const auto saves = fs::temp_directory_path() / ("fuhgame-saves-" + std::to_string(std::random_device{}()));
#if defined(_WIN32)
    _putenv_s("FUHGAME_SAVE_DIR", saves.string().c_str());
#else
    setenv("FUHGAME_SAVE_DIR", saves.string().c_str(), 1);
#endif
    documentChecks();
    runtimeChecks();
    if (argc > 1) sessionChecks(argv[1]);
    if (argc > 2) treasureChecks(argv[2]);
    if (argc > 1) bodySaveChecks(argv[1]);
    std::error_code ignored;
    fs::remove_all(saves, ignored);
    if (failures) std::fprintf(stderr, "%d check(s) failed\n", failures);
    else std::puts("game logic: document, runtime and editor checks passed");
    return failures ? 1 : 0;
}

// examples/ferry_market as a player without a screen plays it: no C++ of a
// game, only documents. The same inputs give the same trace on every platform.
#include <fuhgame/project/level.hpp>
#include <fuhgame/runtime/play_session.hpp>
#include <fuhgame/runtime/quest_screen.hpp>
#include <fuhgame/runtime/texts.hpp>

#include <cmath>
#include <iostream>

using namespace fuhgame;

namespace {
std::string error;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << #condition << " (" << error << ")\n"; return 1; } } while (false)

struct Game {
    runtime::PlaySession play;
    bool tick(const runtime::PlayInput& input = {}) { return play.step(runtime::PlaySession::fixedStep, input, error); }
    bool wait(const std::string& line, int ticks) { // until somebody says this
        for (int i = 0; i < ticks; ++i) {
            const auto* offer = runtime::shownQuestOffer(*play.quests());
            if (offer && offer->text == line) return true;
            if (!tick()) return false;
        }
        return false;
    }
    bool answer(const std::string& option) {
        const auto* offer = runtime::shownQuestOffer(*play.quests());
        const auto decision = offer ? runtime::questAnswer(*offer, "quest." + option) : std::nullopt;
        return decision && play.decideQuest(*decision, error) && tick();
    }
    bool walk(float x, float z) {
        for (int i = 0; i < 1200; ++i) {
            const auto at = play.playerFeet();
            const float dx = x - at.x, dz = z - at.z, far = std::hypot(dx, dz);
            if (far < .4f) return true;
            if (!tick({{dx / far, dz / far}, false, false, 0})) return false;
        }
        return false;
    }
};
std::string trace(const runtime::QuestRuntime& quests) { // FNV-1a over every step taken
    std::uint64_t hash = 14695981039346656037ull;
    for (const auto& step : quests.trace())
        for (const char c : std::to_string(step.instance) + step.node + "|" + step.event + "|" + step.port + ";") hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    return std::to_string(hash);
}
} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path root = argc > 1 ? argv[1] : "examples/ferry_market";
    project::Manifest manifest;
    project::GameProject game;
    project::LevelDocument level;
    CHECK(project::loadManifest(root, manifest, error) && project::loadGameProject(root, manifest, game, error));
    CHECK(project::loadLevel(root, game.levelPaths.at("market"), manifest, level, error) && runtime::loadTexts(root, error));
    // Every text the quests show exists in every language.
    for (const auto& language : runtime::languages()) {
        CHECK(runtime::setLanguage(language.id));
        for (const auto& [id, quest] : game.quests) for (const auto& node : quest.nodes) if (node.config) {
            (void)id;
            std::vector<std::string> keys;
            for (const auto* name : {"text", "title"}) if (const auto* key = node.config->find(name)) keys.push_back(key->str);
            if (const auto* options = node.config->find("options")) for (const auto& option : options->arr) keys.push_back(option.at("text").str);
            if (const auto* speaker = node.config->find("speaker")) keys.push_back("speaker." + speaker->str);
            for (const auto& key : keys) if (!runtime::hasText(key)) { std::cerr << language.id << ": " << key << " is missing\n"; return 1; }
        }
    }
    CHECK(runtime::setLanguage("en"));
    const auto begin = [&](Game& session) {
        session.play.setGame(std::make_shared<project::GameDefinition>(game.game));
        return session.play.start(root, manifest, level, {}, nullptr, error);
    };
    std::string first;
    for (int pass = 0; pass < 2; ++pass) {
        Game session;
        CHECK(begin(session) && session.wait("ferry.greet", 30)); // the arrival alone starts it
        const auto& quests = *session.play.quests();
        hud::GameHud screen;
        runtime::showQuestOffer(screen, *runtime::shownQuestOffer(quests), false);
        CHECK(screen.dialog->title == "Ferryman" && screen.dialog->text.find("costs 2 coins") != std::string::npos);
        CHECK(session.answer("next") && session.wait("ferry.ask", 5));
        CHECK(!session.answer("pay")); // no coins yet: the button is locked
        runtime::showQuestGoal(screen, quests);
        CHECK(screen.guide && screen.guide->title == "Across the river");
        CHECK(session.answer("search") && session.walk(6.f, -2.4f) && session.wait("ferry.found", 60));
        CHECK(session.play.gameState().items.at("coin") == 2);
        runtime::SaveGame saved; // in the middle of the story
        CHECK(session.play.save(saved, error));
        for (int again = 0; again < 2; ++again) {
            if (again) CHECK(session.play.load(saved, error));
            CHECK(session.wait("ferry.ask", 300) && session.answer("pay") && session.wait("ferry.thanks", 10));
            CHECK(session.play.gameState().items.at("coin") == 0 && session.play.gameState().values.at("trust") == 1);
            CHECK(quests.journal().at("crossing").state == project::QuestJournalState::Done);
            CHECK(session.wait("letter.read", 400)); // three seconds later, from another quest
            CHECK(runtime::questText("letter.read", runtime::shownQuestOffer(quests)->arguments).find("From: Ferryman") != std::string::npos);
            CHECK(session.answer("next") && quests.history().at("ferry").completed == 1 && quests.history().at("letter").completed == 1);
        }
        CHECK(runtime::questJournal(quests).labels.size() == 4);
        const auto steps = trace(quests);
        if (pass == 0) first = steps;
        CHECK(first == steps);
    }
    CHECK(first == "15437037422122409918"); // changes only with the documents or the order of steps
    Game rude; // the other way out
    CHECK(begin(rude) && rude.wait("ferry.greet", 30) && rude.answer("next") && rude.wait("ferry.ask", 5) && rude.answer("leave") && rude.tick());
    CHECK(rude.play.quests()->history().at("ferry").failed == 1 && rude.play.quests()->journal().at("crossing").state == project::QuestJournalState::Failed);
    std::cout << "ferry market: " << first << '\n';
    return 0;
}

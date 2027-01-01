// A game that is no adventure: a greenhouse without a player, a dialog or a
// screen. Its module adds everything a quest can use (an event, a decision,
// an action, a readable value and an objective), and the quest itself is the
// document examples/greenhouse/quests/watering.quest.json. Built against the
// installed package only; the engine knows nothing about plants.
#include <fuhgame/editor/quest_simulator.hpp>
#include <fuhgame/project/level.hpp>
#include <fuhgame/runtime/play_session.hpp>
#include <fuhgame/runtime/quest_action_host.hpp>
#include <fuhgame/runtime/spawn.hpp>

#include <cstdint>
#include <iostream>

using namespace fuhgame;
using fuhglgraphics::io::Json;
using Kind = project::QuestValueKind;

namespace {
std::string error;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << #condition << " (" << error << ")\n"; return 1; } } while (false)

constexpr const char* moduleId = "native.greenhouse";
/// The whole world of this game.
struct House {
    int tick = 0, tank = 30;
    std::map<std::string, int> beds{{"herbs", 40}, {"tomatoes", 35}}; ///< name -> moisture in percent
};

Json text(const std::string& value) { Json out; out.type = Json::Type::String; out.str = value; return out; }
Json number(double value) { Json out; out.type = Json::Type::Number; out.number = value; return out; }
const House* houseOf(const entity::Registry& registry) {
    const House* found = nullptr;
    registry.each<House>([&](entity::Entity, const House& house) { found = &house; });
    return found;
}

project::NativeModule greenhouse() {
    project::NativeModule module;
    module.id = moduleId;
    module.systems.push_back({{"native.greenhouse.grow", entity::Phase::Fixed, 0, {entity::ComponentAccess::write<House>()}},
        [](entity::Registry& registry, const entity::SystemStep&) {
            House* house = nullptr;
            registry.each<House>([&](entity::Entity, House& one) { house = &one; });
            if (!house) { registry.emplace<House>(registry.create()); return; }
            bool rain = false;
            std::vector<entity::Entity> heard;
            registry.each<runtime::Command>([&](entity::Entity handle, const runtime::Command& command) { rain = rain || command.name == "rain"; heard.push_back(handle); });
            for (const auto handle : heard) registry.destroy(handle);
            std::vector<std::string> dry;
            const bool thirsty = ++house->tick % 10 == 0;
            for (auto& [name, moisture] : house->beds) {
                if (rain) moisture += 40;
                else if (thirsty && moisture > 0 && --moisture == 30) dry.push_back(name);
            }
            if (rain) registry.emplace<runtime::QuestEventRequest>(registry.create(), runtime::QuestEventRequest{"native.greenhouse.rain", 1, {}});
            for (const auto& name : dry) registry.emplace<runtime::QuestEventRequest>(registry.create(), runtime::QuestEventRequest{"native.greenhouse.dry", 1, {{"bed", text(name)}}});
        }});
    module.questEvents = {{"native.greenhouse.dry", 1, {{"bed", Kind::String}}}, {"native.greenhouse.rain", 1, {}}};
    // Takes the first way that is possible: pumping is only offered while the tank holds enough.
    module.questStrategies["native.greenhouse.thrifty"] = [](const project::NativeQuestDecisionContext& context) {
        return context.options.empty() ? std::nullopt : std::optional<std::string>{context.options.front()};
    };
    module.worldQueries.push_back({{moduleId, "litres", project::FactScopeKind::Game, Kind::Integer}, [](const project::NativeFactContext& context) {
        const auto* house = houseOf(context.registry);
        return house && context.address.subject == "tank" ? project::FactResult::known(number(house->tank)) : project::FactResult::missing();
    }});
    module.actions.push_back({{"native.greenhouse.water", 1, {{"bed", Kind::String}, {"litres", Kind::Integer}}},
        [](entity::Registry& registry, const project::ActionArguments& arguments) {
            project::ActionResult result{project::ActionOutcome::Rejected, "No such bed, or the tank is empty"};
            registry.each<House>([&](entity::Entity, House& house) {
                const auto bed = house.beds.find(arguments.at("bed").str);
                const int litres = int(arguments.at("litres").number);
                if (bed == house.beds.end() || house.tank < litres) return;
                house.tank -= litres, bed->second += litres;
                result = {project::ActionOutcome::Applied, {}};
            });
            return result;
        }});
    module.questNodes = {{"native.greenhouse.moist", 1, "objective"}};
    module.questObjectiveReaders["native.greenhouse.moist"] = [](const project::NativeQuestObjectiveContext& context) -> std::optional<bool> {
        const auto* house = houseOf(context.registry);
        if (!house) return std::nullopt;
        const int moisture = house->beds.at(context.parameters.at("bed").str);
        return moisture >= 45 ? std::optional<bool>{true} : moisture == 0 ? std::optional<bool>{false} : std::nullopt;
    };
    module.state.save = [](const entity::Registry& registry, bool, Json& out, std::string&) {
        const auto* house = houseOf(registry);
        if (!house) return false;
        out = {}, out.type = Json::Type::Object;
        out.obj["tick"] = number(house->tick), out.obj["tank"] = number(house->tank);
        auto& beds = out.obj["beds"];
        beds.type = Json::Type::Object;
        for (const auto& [name, moisture] : house->beds) beds.obj[name] = number(moisture);
        return true;
    };
    module.state.load = [](entity::Registry& registry, const Json& saved) {
        House house;
        house.tick = int(saved.at("tick").number), house.tank = int(saved.at("tank").number);
        house.beds.clear();
        for (const auto& [name, moisture] : saved.at("beds").obj) house.beds[name] = int(moisture.number);
        registry.emplace<House>(registry.create(), house);
    };
    return module;
}

struct Game {
    runtime::PlaySession play;
    explicit Game(const project::NativeModuleCatalog& modules) : play(modules) {}
    bool run(int from, int to) { // the only input is the rain at tick 300
        for (int tick = from; tick < to; ++tick)
            if ((tick == 300 && !play.moduleCommand("rain", error)) || !play.step(runtime::PlaySession::fixedStep, {}, error)) return false;
        return true;
    }
    /// Everything that could differ, as one line.
    std::string state() {
        runtime::SaveGame save;
        return play.save(save, error) ? fuhglgraphics::io::writeJson(runtime::saveGameJson(save).at("game"), 0) : "no save: " + error;
    }
    std::string trace() const {
        std::uint64_t hash = 14695981039346656037ull;
        for (const auto& step : play.quests()->trace())
            for (const char c : std::to_string(step.instance) + step.node + "|" + step.event + "|" + step.port + ";") hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211ull;
        return std::to_string(hash);
    }
};
} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path root = argc > 1 ? argv[1] : "examples/greenhouse";
    project::Manifest manifest;
    project::GameProject project;
    project::LevelDocument level;
    project::NativeModuleCatalog modules, without;
    project::QuestNodeRegistry nodes;
    CHECK(modules.add(greenhouse(), error) && project::loadManifest(root, manifest, error) && modules.questNodes(manifest, nodes, error));
    CHECK(project::loadGameProject(root, manifest, project, error, nodes));
    CHECK(project::loadLevel(root, project.levelPaths.at("house"), manifest, level, error));
    const auto rules = std::make_shared<project::GameDefinition>(project.game);

    // A host without the module says so, instead of playing half a game.
    Game stranger(without);
    stranger.play.setGame(rules);
    CHECK(!stranger.play.start(root, manifest, level, {}, nullptr, error) && error.find(moduleId) != std::string::npos);
    CHECK(!project::loadGameProject(root, manifest, project, error)); // the quest needs what the module brings
    error.clear();

    Game game(modules);
    game.play.setGame(rules);
    CHECK(game.play.start(root, manifest, level, {}, nullptr, error) && game.run(0, 150));
    // The herbs went dry after the tomatoes: 20 of 30 litres went to the first
    // bed, which is fine again. The second one waits for rain.
    const auto& history = [&]() -> const auto& { return game.play.quests()->history().at("watering"); };
    CHECK(history().started == 2 && history().completed == 1);
    CHECK(game.play.gameState().values.at("bill") == 0);
    runtime::SaveGame saved, loaded;
    Json document;
    CHECK(game.play.save(saved, error));
    CHECK(fuhglgraphics::io::parseJson(fuhglgraphics::io::writeJson(runtime::saveGameJson(saved), 0), document, &error) && runtime::parseSaveGame(document, loaded, error));
    CHECK(game.run(150, 300) && game.play.gameState().values.at("bill") == 3); // the bill came two seconds after the water
    CHECK(game.run(300, 360) && history().completed == 3 && history().failed == 0); // the tomatoes went dry a second time

    // Continued from the saved text, and played again from the start: the same.
    Game again(modules), twin(modules);
    again.play.setGame(rules), twin.play.setGame(rules);
    CHECK(again.play.start(root, manifest, level, {}, nullptr, error) && again.play.load(loaded, error) && again.run(150, 360));
    CHECK(twin.play.start(root, manifest, level, {}, nullptr, error) && twin.run(0, 360));
    CHECK(again.state() == game.state() && twin.state() == game.state() && twin.trace() == game.trace());
    CHECK(game.trace() == "5864584522195823852"); // the same on every platform

    // Without the world: every node can be reached, also those after a failure.
    editor::QuestSimulator simulator;
    CHECK(simulator.configure(project.quests, nodes, {}, project.game, {}, std::nullopt, error));
    Json bed = text("herbs");
    const project::FactAddress tank{moduleId, "litres", {project::FactScopeKind::Game, {}, {}, {}}, "tank"};
    CHECK(simulator.setFact(tank, number(30), error));
    const auto full = simulator.explore("watering", {{"bed", bed}}, error);
    CHECK(full.complete && full.unvisited.empty() && full.paths.size() == 2);
    CHECK(simulator.setFact(tank, number(5), error));
    const auto empty = simulator.explore("watering", {{"bed", bed}}, error);
    CHECK(empty.complete && empty.unvisited == std::vector<std::string>({"water", "bill"})); // no pumping now
    std::cout << "greenhouse: event, decision, fact, action, objective, save and replay passed; trace " << game.trace() << '\n';
    return 0;
}

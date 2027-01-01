#include <fuhgame/runtime/action_native_adapter.hpp>

#include <iostream>

using namespace fuhgame;
using namespace fuhgame::project;
using fuhglgraphics::io::Json;

namespace {
Json text(const std::string& value) {
    Json result; result.type = Json::Type::String; result.str = value; return result;
}
Json number(double value) {
    Json result; result.type = Json::Type::Number; result.number = value; return result;
}
ActionInvocation command(const std::string& kind, ActionArguments arguments, const std::string& level = "town") {
    arguments.emplace("level", text(level));
    return {"engine.host." + kind, 1, std::move(arguments)};
}
}
int main() {
    std::string error;
#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << #condition << " (" << error << ")\n"; return 1; } } while (false)
    Manifest manifest;
    manifest.assets = {{"spark", "fx.vfx.json", "other", {}, {}},
                       {"tone", "tone.WAV", "other", {}, {}},
                       {"wrong", "other.json", "effects", {}, {}},
                       {"opening", "opening.cinematic.json", "other", {}, {}}};
    GameProject game;
    game.levelPaths = {{"town", "town.json"}, {"forest", "forest.json"}};
    game.levelEntryPlacements = {{"town", {"gate"}}, {"forest", {"entry"}}};
    runtime::GameLogic logic;
    runtime::GameState state;
    logic.build({}, &game.game, &state);
    runtime::LogicRequests batch;
    logic.step(1, 0, {}, batch);
    const std::set<std::string> anchors{"gate", "generated"};
    const std::map<std::string, runtime::HostServoBounds> servos{{"door", {-30, 30}}};
    runtime::HostActionContext current{&batch, &logic, &game, "town", &anchors, &servos};
    unsigned resolves = 0;
    const auto active = [&] { ++resolves; return current; };
    NativeModuleCatalog modules;
    runtime::NarrativeFacts facts;
    runtime::ActionRegistry registry, unbound;
    ActionSchemas schemas;
    CHECK(modules.actionSchemas(manifest, schemas, error) && schemas.descriptors().size() == builtinActionCount);
    CHECK(runtime::buildActionRegistry(modules, manifest, facts, {}, registry, error, {}, active));
    CHECK(registry.schemas().descriptors().size() == builtinActionCount && resolves == 0);
    CHECK(!runtime::addHostRequestActions(registry, manifest, active, error) && resolves == 0);
    CHECK(runtime::buildActionRegistry(modules, manifest, facts, {}, unbound, error));
    runtime::ActionDispatcher dispatcher(std::move(registry), {"spark", "tone", "wrong", "opening"});
    runtime::ActionDispatcher unavailable(std::move(unbound), {"spark"});
    runtime::ActionReceipt receipt;
    const auto accepted = [&](const std::string& key, const ActionInvocation& invocation) {
        return dispatcher.dispatch(key, invocation, receipt, error) && receipt.result.outcome == ActionOutcome::Applied;
    };
    const auto rejected = [&](const std::string& key, const ActionInvocation& invocation) {
        return dispatcher.dispatch(key, invocation, receipt, error) && receipt.result.outcome == ActionOutcome::Rejected;
    };
    const auto effect = command("effect.start", {{"asset", text("spark")}, {"anchor", text("generated")}});
    const auto stop = command("effect.stop", {{"asset", text("spark")}});
    const auto sound = command("sound.play", {{"asset", text("tone")}, {"anchor", text("")}});
    const auto teleport = command("teleport", {{"anchor", text("gate")}});
    const auto travel = command("level.load", {{"destination", text("forest")}, {"at", text("entry")}});
    const auto scene = command("cinematic.play", {{"asset", text("opening")}});
    const auto servo = command("servo.set", {{"joint", text("door")}, {"value", number(30)}});
    CHECK(unavailable.dispatch("unbound", effect, receipt, error) && receipt.result.outcome == ActionOutcome::Rejected);
    CHECK(accepted("effect", effect) && accepted("stop", stop) && accepted("sound", sound));
    CHECK(batch.effects.size() == 2 && batch.effects[0].assetId == "spark" &&
          batch.effects[0].anchor == "generated" && !batch.effects[0].stop && batch.effects[1].stop);
    CHECK(batch.sounds.size() == 1 && batch.sounds[0].assetId == "tone" && batch.sounds[0].anchor.empty());
    CHECK(accepted("effect", effect) && resolves == 3 && batch.effects.size() == 2);
    CHECK(rejected("wrong-kind", command("effect.start", {{"asset", text("tone")}, {"anchor", text("")}})));
    CHECK(rejected("wrong-category", command("effect.stop", {{"asset", text("wrong")}})));
    CHECK(rejected("bad-anchor", command("sound.play", {{"asset", text("tone")}, {"anchor", text("missing")}})));
    const auto previousResolves = resolves;
    CHECK(!dispatcher.dispatch("missing-asset", command("effect.stop", {{"asset", text("unknown")}}), receipt, error));
    CHECK(resolves == previousResolves);
    CHECK(rejected("stale-level", command("teleport", {{"anchor", text("gate")}}, "forest")));
    CHECK(accepted("teleport", teleport) && batch.teleport == "gate");
    CHECK(rejected("second-teleport", teleport));
    CHECK(accepted("scene", scene) && batch.cinematics == std::vector<std::string>{"opening"});
    CHECK(rejected("no-scene", command("cinematic.play", {{"asset", text("tone")}})));
    CHECK(rejected("bad-servo", command("servo.set", {{"joint", text("door")}, {"value", number(31)}})));
    CHECK(rejected("missing-servo", command("servo.set", {{"joint", text("missing")}, {"value", number(0)}})));
    CHECK(accepted("servo", servo) && batch.servos.size() == 1 && batch.servos[0].second == 30);
    CHECK(rejected("duplicate-servo", servo));
    CHECK(rejected("conflicting-travel", travel) && !batch.levelLoad && batch.effects.size() == 2 &&
          batch.sounds.size() == 1 && batch.servos.size() == 1);
    batch = {};
    CHECK(rejected("unknown-level", command("level.load", {{"destination", text("missing")}, {"at", text("")}})));
    CHECK(rejected("wrong-entry", command("level.load", {{"destination", text("forest")}, {"at", text("gate")}})));
    batch.hiddenChanged = true;
    CHECK(rejected("hidden-change", travel) && !batch.levelLoad);
    batch = {};
    CHECK(accepted("travel", travel) && batch.levelLoad && batch.levelLoad->level == "forest" &&
          batch.levelLoad->at == "entry" && !batch.levelLoad->near);
    CHECK(rejected("post-travel", effect) && batch.effects.empty());
    CHECK(rejected("duplicate-travel", travel));
    batch = {};
    current = {};
    CHECK(accepted("travel", travel) && !batch.levelLoad); // stored receipt, not a second travel
    CHECK(rejected("unloaded", effect));
    current = {&batch, &logic, &game, "forest", &anchors, &servos};
    CHECK(rejected("old-source", teleport));
    CHECK(accepted("forest-sound", command("sound.play", {{"asset", text("tone")}, {"anchor", text("")}}, "forest")));
    batch.effects.resize(runtime::maxHostRequestsPerTick - 1);
    CHECK(rejected("budget", command("effect.stop", {{"asset", text("spark")}}, "forest")));
    CHECK(batch.effects.size() == runtime::maxHostRequestsPerTick - 1);
    batch = {};
    state.outcome = runtime::GameOutcome::Won;
    CHECK(rejected("won", command("effect.stop", {{"asset", text("spark")}}, "forest")) && batch.effects.empty());
    return 0;
}

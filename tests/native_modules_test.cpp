#include <fuhgame/project/native_modules.hpp>
#include <fuhgame/project/prefab.hpp>
#include <fuhgame/runtime/quest_native_adapter.hpp>

#include <iostream>
#include <stdexcept>
#include <vector>

using namespace fuhgame;
using namespace fuhgame::project;
using fuhglgraphics::io::Json;

namespace {
struct Counter { int value; };

Json json(const char* text) {
    Json result;
    if (!fuhglgraphics::io::parseJson(text, result)) throw std::runtime_error("Invalid test JSON");
    return result;
}

NativeModule counterModule() {
    NativeModule module;
    module.id = "native.counter";
    module.components.push_back({{"counter.value", 1, {{"initial", FieldKind::Integer, json("3"), 0.0, 100.0}}},
        [](entity::Registry& registry, entity::Entity handle, const Json& fields, std::string&) {
            return registry.emplace<Counter>(handle, Counter{int(fields.at("initial").number)}) != nullptr;
        }});
    module.systems.push_back({{"counter.increment", entity::Phase::Fixed, 10, {entity::ComponentAccess::write<Counter>()}},
        [](entity::Registry& registry, const entity::SystemStep&) {
            registry.each<Counter>([](entity::Entity, Counter& counter) { ++counter.value; });
        }});
    module.readout = [](const entity::Registry& registry) {
        std::vector<std::string> lines;
        registry.each<Counter>([&](entity::Entity, const Counter& counter) {
            lines.push_back(std::to_string(counter.value));
        });
        return lines;
    };
    return module;
}

NativeModule multiplyModule() {
    NativeModule module;
    module.id = "native.multiply";
    module.systems.push_back({{"counter.multiply", entity::Phase::Fixed, 10, {entity::ComponentAccess::write<Counter>()}},
        [](entity::Registry& registry, const entity::SystemStep&) {
            registry.each<Counter>([](entity::Entity, Counter& counter) { counter.value *= 2; });
        }});
    return module;
}
} // namespace

int main() {
    std::string error;
#define CHECK(condition) do { if (!(condition)) { std::cerr << "FAIL " << __LINE__ << ": " << #condition << " (" << error << ")\n"; return 1; } } while (false)
    NativeModuleCatalog catalog;
    CHECK(catalog.add(counterModule(), error));
    CHECK(catalog.add(multiplyModule(), error));
    CHECK(!catalog.add(counterModule(), error));
    auto invalid = counterModule();
    invalid.id = "native.";
    CHECK(!catalog.add(invalid, error));
    invalid.id = "native.invalid";
    invalid.components[0].factory = {};
    CHECK(!catalog.add(invalid, error));
    invalid = counterModule();
    invalid.id = "native.invalid";
    invalid.systems[0].info.phase = entity::Phase::RenderSync;
    CHECK(!catalog.add(invalid, error));
    invalid = counterModule();
    invalid.id = "native.invalid";
    invalid.systems[0].callback = {};
    CHECK(!catalog.add(invalid, error));

    // Legacy module IDs are metadata. A registered module is not automatically
    // active in every project; the manifest must opt in explicitly.
    Manifest manifest;
    manifest.projectId = "native-test"; manifest.name = "Native test"; manifest.engineVersion = "0.1.0";
    manifest.modules = {"inventory"};
    ComponentSchemas schemas;
    std::unique_ptr<entity::SystemSchedule> systems;
    CHECK(!hasNativeModules(manifest) && catalog.activate(manifest, schemas, systems, error));
    CHECK(systems && systems->describe().empty() && !schemas.find("counter.value"));
    const auto* previous = systems.get();
    manifest.modules = {"native.counter", "native.missing"};
    CHECK(hasNativeModules(manifest) && !catalog.activate(manifest, schemas, systems, error));
    CHECK(error.find("native.missing") != std::string::npos && systems.get() == previous && !schemas.find("counter.value"));
    manifest.modules = {"native.counter", "native.counter"};
    CHECK(!catalog.activate(manifest, schemas, systems, error) && systems.get() == previous && !schemas.find("counter.value"));

    // Conflicting module component or system IDs cannot publish a partial
    // activation or overwrite an engine schema.
    auto collision = counterModule();
    collision.id = "native.collision";
    CHECK(catalog.add(collision, error));
    manifest.modules = {"native.counter", "native.collision"};
    CHECK(!catalog.activate(manifest, schemas, systems, error) && systems.get() == previous && !schemas.find("counter.value"));
    collision.components.clear();
    collision.id = "native.system-collision";
    CHECK(catalog.add(collision, error));
    manifest.modules = {"native.counter", "native.system-collision"};
    CHECK(!catalog.activate(manifest, schemas, systems, error) && systems.get() == previous && !schemas.find("counter.value"));
    ComponentSchemas builtin;
    CHECK(builtin.add({"counter.value", 7, {}}, {}, error));
    manifest.modules = {"native.counter"};
    CHECK(!catalog.activate(manifest, builtin, systems, error) && builtin.find("counter.value")->version == 7);

    // Data-defined prefab, default filling and a deterministically ordered
    // schedule, using exactly the engine's existing Registry and Prefab APIs.
    manifest.modules = {"native.counter", "native.multiply"};
    CHECK(catalog.activate(manifest, schemas, systems, error));
    Prefab prefab;
    CHECK(decodePrefab(R"({"formatVersion":1,"id":"counter","entities":[{"id":"root","parent":null,"components":[{"type":"counter.value","version":1,"fields":{}}]}]})",
                       schemas, manifest, prefab, error));
    entity::Registry registry;
    PrefabInstance instance;
    CHECK(instantiatePrefab(prefab, nullptr, schemas, manifest, registry, instance, error));
    const auto handle = instance.at("root");
    CHECK(registry.get<Counter>(handle) && registry.get<Counter>(handle)->value == 3);
    CHECK(systems->run(entity::Phase::Fixed, registry, {1.0 / 60.0, 0.0}) == 2);
    CHECK(registry.get<Counter>(handle)->value == 8); // (3 + 1) * 2

    ComponentSchemas freshSchemas;
    std::unique_ptr<entity::SystemSchedule> freshSystems;
    manifest.modules = {"native.multiply", "native.counter"};
    CHECK(catalog.activate(manifest, freshSchemas, freshSystems, error));
    entity::Registry freshRegistry;
    PrefabInstance freshInstance;
    CHECK(instantiatePrefab(prefab, nullptr, freshSchemas, manifest, freshRegistry, freshInstance, error));
    CHECK(freshSystems->run(entity::Phase::Fixed, freshRegistry, {1.0 / 60.0, 0.0}) == 2);
    CHECK(freshRegistry.get<Counter>(freshInstance.at("root"))->value == 7); // 3 * 2 + 1
    CHECK(registry.get<Counter>(handle)->value == 8);
    // A runtime snapshot is refreshed after the ordered native systems,
    // remains isolated between runs and is not published on invalid output.
    NativeModuleRun run;
    ComponentSchemas runSchemas;
    manifest.modules = {"native.counter", "native.multiply"};
    CHECK(catalog.activate(manifest, runSchemas, run, error) && run.active());
    CHECK(run.refresh(registry, error) && run.hudLines() == std::vector<std::string>{"8"});
    CHECK(run.step(registry, 1.0 / 60.0, error) && run.hudLines() == std::vector<std::string>{"18"});
    CHECK(!run.step(registry, -1.0, error) && run.hudLines() == std::vector<std::string>{"18"});
    manifest.modules = {"native.missing"};
    CHECK(!catalog.activate(manifest, runSchemas, run, error) && run.hudLines() == std::vector<std::string>{"18"});

    bool invalidReadout = false;
    bool throwReadout = false;
    NativeModule diagnostic;
    diagnostic.id = "native.diagnostic";
    diagnostic.readout = [&](const entity::Registry&) {
        if (throwReadout) throw std::runtime_error("diagnostic exception");
        return invalidReadout ? std::vector<std::string>(9, "overflow")
                              : std::vector<std::string>{"ready"};
    };
    CHECK(catalog.add(std::move(diagnostic), error));
    ComponentSchemas diagnosticSchemas;
    manifest.modules = {"native.diagnostic"};
    CHECK(catalog.activate(manifest, diagnosticSchemas, run, error));
    CHECK(run.refresh(registry, error) && run.hudLines() == std::vector<std::string>{"ready"});
    invalidReadout = true;
    CHECK(!run.refresh(registry, error) && error.find("eight HUD lines") != std::string::npos &&
          run.hudLines() == std::vector<std::string>{"ready"});
    throwReadout = true;
    CHECK(!run.refresh(registry, error) && error.find("diagnostic exception") != std::string::npos &&
          run.hudLines() == std::vector<std::string>{"ready"});
    manifest.modules.clear();
    CHECK(catalog.activate(manifest, diagnosticSchemas, run, error) && !run.active() && run.hudLines().empty());
    // GE-01: a module's state goes along to another level or into a save game.
    using fuhglgraphics::io::Json;
    bool paying = true, day = false;
    NativeModule keeper;
    keeper.id = "native.keeper";
    keeper.openDoors = true;
    keeper.state.save = [&](const entity::Registry& from, bool leaving, Json& out, std::string& reason) {
        if (!leaving && !day) { reason = "only by day"; return false; }
        if (!leaving && paying) return false;
        from.each<Counter>([&](entity::Entity, const Counter& counter) {
            out.obj["count"].type = Json::Type::Number;
            out.obj["count"].number = counter.value;
        });
        return true;
    };
    keeper.state.load = [](entity::Registry& to, const Json& state) {
        if (!state.contains("count")) throw std::runtime_error("no count");
        to.emplace<Counter>(to.create(), Counter{int(state.at("count").number)});
    };
    CHECK(catalog.add(keeper, error));
    manifest.modules = {"native.keeper"};
    CHECK(catalog.activate(manifest, diagnosticSchemas, run, error) && run.savable() && run.openDoors());
    entity::Registry left, entered;
    left.emplace<Counter>(left.create(), Counter{42});
    NativeStates states;
    std::string reason;
    CHECK(run.load(entered, states, error)); // nothing kept yet
    CHECK(!run.save(left, false, states, reason) && reason == "only by day" && states.empty());
    day = true;
    CHECK(!run.save(left, false, states, reason) && reason.empty() && states.empty()); // asked again next tick
    CHECK(run.save(left, true, states, reason) && states.size() == 1);
    CHECK(run.load(entered, states, error));
    int count = 0;
    entered.each<Counter>([&](entity::Entity, Counter& counter) { count += counter.value; });
    CHECK(count == 42);
    states["native.keeper"].obj.clear();
    CHECK(!run.load(entered, states, error) && error.find("no count") != std::string::npos);
    manifest.modules = {"native.keeper", "native.diagnostic"};
    CHECK(catalog.activate(manifest, diagnosticSchemas, run, error) && !run.savable()); // one module cannot save
    // Loading screen: the first selected module that has one, else the name of the project.
    CHECK(catalog.loading(manifest, {"harbour"}).first.title == manifest.name);
    NativeModule greeter;
    greeter.id = "native.greeter";
    greeter.loading = [](const LoadingLevel& level) { hud::HudLoading view; view.title = level.id; return view; };
    CHECK(catalog.add(greeter, error));
    greeter.id = "native.thrower";
    greeter.loading = [](const LoadingLevel&) -> hud::HudLoading { throw 1; };
    CHECK(catalog.add(greeter, error));
    manifest.modules = {"native.keeper", "native.greeter"};
    CHECK(catalog.loading(manifest, {"harbour"}).first.title == "harbour");
    manifest.modules = {"native.thrower"};
    CHECK(catalog.loading(manifest, {"harbour"}).first.title == manifest.name); // a broken one does not stop the game
    // Data descriptors are manifest-selected, versioned and owned by modules.
    NativeModule questModule;
    questModule.id = "native.goals";
    questModule.questNodes = {{"native.goals.counter", 2, "objective"}, {"native.goals.delay", 1, "wait-ticks"}};
    bool readerThrows = false;
    questModule.questObjectiveReaders["native.goals.counter"] = [&](const NativeQuestObjectiveContext& context) -> std::optional<bool> {
        if (readerThrows) throw std::runtime_error("test reader error");
        if (context.ruleValue("game.score").value_or(0) >= 10 && context.itemCount("key") >= 1)
            return true;
        return std::nullopt;
    };
    CHECK(catalog.add(questModule, error));
    auto invalidQuest = questModule;
    invalidQuest.id = "native.foreign";
    CHECK(!catalog.add(invalidQuest, error));
    invalidQuest = {};
    invalidQuest.id = "native.unbound";
    invalidQuest.questObjectiveReaders["native.unbound.missing"] = questModule.questObjectiveReaders.begin()->second;
    CHECK(!catalog.add(invalidQuest, error));
    invalidQuest.questNodes = {{"native.unbound.missing", 1, "branch"}};
    CHECK(!catalog.add(invalidQuest, error));
    NativeModule nested;
    nested.id = "native.goals.counter";
    nested.questNodes = {{"native.goals.counter.more", 1, "objective"}};
    CHECK(catalog.add(nested, error));
    // Use a separate catalog to prove a nested namespace can collide.
    NativeModuleCatalog collidingCatalog;
    NativeModule outer;
    outer.id = "native.goals";
    outer.questNodes = nested.questNodes;
    CHECK(collidingCatalog.add(outer, error) && collidingCatalog.add(nested, error));
    QuestNodeRegistry selectedNodes;
    manifest.modules = {"inventory", "native.goals"};
    CHECK(catalog.questNodes(manifest, selectedNodes, error) && selectedNodes.descriptors().size() == 2);
    CHECK(selectedNodes.find("native.goals.counter")->version == 2);
    manifest.modules = {"native.goals", "native.goals.counter"};
    CHECK(!collidingCatalog.questNodes(manifest, selectedNodes, error) && selectedNodes.descriptors().size() == 2);
    manifest.modules = {"native.missing"};
    CHECK(!catalog.questNodes(manifest, selectedNodes, error) && selectedNodes.descriptors().size() == 2);
    manifest.modules = {"native.goals"};
    CHECK(catalog.activate(manifest, diagnosticSchemas, run, error) && run.hasQuestObjectiveReaders());
    QuestNode target{"test", "objective"};
    target.extension = QuestExtensionReference{"native.goals.counter", 2};
    std::map<std::string, Json> bindings;
    double score = 0;
    const NativeQuestObjectiveContext context{registry, target, 1, 1, bindings, bindings,
        [&](const std::string&) -> std::optional<double> { return score; },
        [](const std::string&) { return 1.0; }};
    std::optional<bool> answer;
    CHECK(run.questObjective(context, answer, error) && !answer.has_value());
    score = 10;
    CHECK(run.questObjective(context, answer, error) && answer == true);
    readerThrows = true;
    CHECK(!run.questObjective(context, answer, error) && answer == true && error.find("test reader error") != std::string::npos);
    target.extension->version = 1;
    CHECK(!run.questObjective(context, answer, error));
    manifest.modules = {"inventory"};
    CHECK(catalog.questNodes(manifest, selectedNodes, error) && selectedNodes.descriptors().empty());
    CHECK(catalog.activate(manifest, diagnosticSchemas, run, error) && !run.hasQuestObjectiveReaders());
    // QE-03B.2: registration is metadata-only, selected per activation;
    // real ECS reads and Quest objective access use the shared host adapter.
    NativeModule facts;
    facts.id = "native.facts";
    unsigned factCalls = 0;
    facts.worldQueries.push_back({{"native.facts", "count", FactScopeKind::Game, QuestValueKind::Integer},
        [&](const NativeFactContext& input) {
            ++factCalls;
            Json value = json("0");
            input.registry.each<Counter>([&](entity::Entity, const Counter& counter) { value.number += counter.value; });
            return FactResult::known(value);
        }});
    facts.worldQueries.push_back({{"native.facts", "count", FactScopeKind::Entity, QuestValueKind::Integer},
        [&](const NativeFactContext& input) {
            ++factCalls;
            const auto* counter = input.entityHandle ? input.registry.get<Counter>(*input.entityHandle) : nullptr;
            if (!counter) return FactResult::missing();
            Json value = json("0"); value.number = counter->value; return FactResult::known(value);
        }});
    facts.worldQueries.push_back({{"native.facts", "ready", FactScopeKind::Level, QuestValueKind::Boolean},
        [](const NativeFactContext&) { return FactResult::known(json("true")); }});
    facts.worldQueries.push_back({{"native.facts", "bad", FactScopeKind::Game, QuestValueKind::Integer},
        [](const NativeFactContext&) { return FactResult::known(json("1.5")); }});
    facts.questNodes = {{"native.facts.goal", 1, "objective"}};
    const FactAddress gameFact{"native.facts", "count", {}, "total"};
    facts.worldFactDependencies = {gameFact, gameFact};
    const FactAddress memoryFact{"narrative", "boolean", {FactScopeKind::Level, "town", {}, {}}, "decision"};
    facts.narrativeFacts = {{memoryFact, json("false")}};
    bool observedNarrative = false;
    std::size_t observedChanges = 0;
    facts.questObjectiveReaders["native.facts.goal"] = [gameFact, memoryFact, &observedChanges, &observedNarrative](const NativeQuestObjectiveContext& context) -> std::optional<bool> {
        if (context.factChanges) {
            observedChanges = context.factChanges->size();
            const auto memory = context.fact(memoryFact);
            observedNarrative = memory.status == FactStatus::Value && memory.value.boolean;
        }
        const auto result = context.fact(gameFact);
        return result.status == FactStatus::Value ? std::optional<bool>{result.value.number >= 5} : std::nullopt;
    };
    CHECK(catalog.add(facts, error));
    std::vector<NarrativeFactDefinition> narrativeDefinitions;
    manifest.modules = {facts.id};
    CHECK(catalog.narrativeFacts(manifest, narrativeDefinitions, error) && narrativeDefinitions.size() == 1);
    NativeModule memoryCollision; memoryCollision.id = "native.memory-collision"; memoryCollision.narrativeFacts = facts.narrativeFacts;
    CHECK(catalog.add(memoryCollision, error));
    manifest.modules = {facts.id, memoryCollision.id};
    CHECK(!catalog.narrativeFacts(manifest, narrativeDefinitions, error) && narrativeDefinitions.size() == 1);
    NativeModule badMemory; badMemory.id = "native.bad-memory";
    badMemory.narrativeFacts = {{gameFact, json("true")}};
    CHECK(!catalog.add(badMemory, error)); // existing gameplay owners cannot be redeclared
    badMemory.narrativeFacts = {{{"narrative", "asset", {}, "reward"}, json("\"missing-asset\"")}};
    CHECK(catalog.add(badMemory, error)); // asset references resolved against the selected manifest
    manifest.modules = {badMemory.id};
    CHECK(!catalog.narrativeFacts(manifest, narrativeDefinitions, error) && narrativeDefinitions.size() == 1);
    manifest.modules = {"inventory"};
    std::vector<NarrativeFactDefinition> none;
    CHECK(catalog.narrativeFacts(manifest, none, error) && none.empty());
    NativeModule badDependency; badDependency.id = "native.bad-dependency";
    badDependency.worldFactDependencies = {{"", "count", {}, "total"}};
    CHECK(!catalog.add(badDependency, error));
    std::vector<FactAddress> dependencies;
    manifest.modules = {facts.id};
    CHECK(catalog.worldFactDependencies(manifest, dependencies, error) && dependencies.size() == 1 && factCalls == 0);
    manifest.modules = {"native.missing"};
    CHECK(!catalog.worldFactDependencies(manifest, dependencies, error) && dependencies.size() == 1);
    auto invalidFacts = facts;
    invalidFacts.id = "native.foreign-facts";
    invalidFacts.questNodes.clear(); invalidFacts.questObjectiveReaders.clear();
    CHECK(!catalog.add(invalidFacts, error)); // exact namespace ownership
    invalidFacts.worldQueries.clear();
    invalidFacts.worldQueries.push_back({{"native.foreign-facts", "bad", FactScopeKind::Game, QuestValueKind::Integer}, {}});
    CHECK(!catalog.add(invalidFacts, error));
    invalidFacts.worldQueries.front().reader = facts.worldQueries.front().reader;
    invalidFacts.worldQueries.push_back(invalidFacts.worldQueries.front());
    CHECK(!catalog.add(invalidFacts, error)); // duplicate descriptor
    std::vector<FactDescriptor> descriptors;
    manifest.modules = {"inventory"};
    CHECK(catalog.worldQueryDescriptors(manifest, descriptors, error) && descriptors.empty());
    manifest.modules = {"native.facts"};
    CHECK(catalog.worldQueryDescriptors(manifest, descriptors, error) && descriptors.size() == 4 && factCalls == 0);
    manifest.modules = {"native.missing"};
    CHECK(!catalog.worldQueryDescriptors(manifest, descriptors, error) && descriptors.size() == 4);
    manifest.modules = {"native.facts"};
    CHECK(catalog.activate(manifest, diagnosticSchemas, run, error) && run.worldQueries().size() == 4 && factCalls == 0);
    manifest.modules = {"native.facts", "native.missing"};
    CHECK(!catalog.activate(manifest, diagnosticSchemas, run, error) && run.worldQueries().size() == 4);
    manifest.modules = {"native.facts"};
    entity::Registry factRegistry;
    LevelInstance factLevel;
    factLevel.root = factRegistry.create();
    const auto member = factRegistry.create();
    factLevel.placements["gate"].entities["root"] = member;
    CHECK(factRegistry.emplace<Counter>(member, Counter{6}));
    runtime::GameLogic factLogic;
    factLogic.build({});
    const std::string activeLevel = "town";
    const std::set<std::string> knownLevels{"town", "forest"};
    const auto factResolver = runtime::levelEntityResolver(factRegistry, factLevel, activeLevel, knownLevels, error);
    CHECK(factResolver);
    runtime::WorldQueries untouched;
    CHECK(!runtime::buildWorldQueries(run, registry, factLogic, *factResolver, activeLevel, knownLevels, manifest, untouched, error) &&
          untouched.descriptors().empty());
    const auto read = runtime::nativeWorldFactReader(run, factRegistry, factLogic, factLevel, activeLevel, knownLevels, manifest);
    CHECK(factCalls == 0);
    CHECK(read(gameFact).value.number == 6);
    const FactAddress entityFact{"native.facts", "count", {FactScopeKind::Entity, "root", "town", "gate"}, "current"};
    CHECK(read(entityFact).value.number == 6);
    auto elsewhere = entityFact; elsewhere.scope.level = "forest";
    const auto beforeOther = factCalls;
    CHECK(read(elsewhere).status == FactStatus::Unloaded && factCalls == beforeOther);
    CHECK(read({"native.facts", "ready", {FactScopeKind::Level, "forest", {}, {}}, "ready"}).status == FactStatus::Unloaded);
    CHECK(read({"native.facts", "bad", {}, "bad"}).status == FactStatus::ProviderError);
    runtime::QuestInstance questInstance;
    QuestNode objective{"goal", "objective"};
    objective.extension = QuestExtensionReference{"native.facts.goal", 1};
    const auto probe = runtime::nativeQuestObjectiveProbe(run, factRegistry, factLogic, read);
    CHECK(probe && probe(questInstance, objective, answer, error) && answer == true);
    // Shared host samples ECS after gameplay, independently of quest activation.
    runtime::QuestHost factHost;
    CHECK(factHost.configure({}, manifest, error));
    CHECK(factHost.setFactDependencies("native-modules", dependencies, error));
    CHECK(runtime::nativeQuestFixedTick(factHost, true, run, factRegistry, factLogic, factLevel,
        activeLevel, knownLevels, manifest, nullptr, error) && factHost.factChanges().empty());
    factRegistry.get<Counter>(member)->value = 7;
    CHECK(runtime::nativeQuestFixedTick(factHost, true, run, factRegistry, factLogic, factLevel,
        activeLevel, knownLevels, manifest, nullptr, error) && factHost.factChanges().size() == 1);
    CHECK(factHost.factChanges().front().previous.value.number == 6 &&
          factHost.factChanges().front().current.value.number == 7);
    QuestGraph watchedGraph;
    CHECK(decodeQuestGraph(R"({"formatVersion":1,"id":"watched","revision":1,
"nodes":[{"id":"start","kind":"start"},{"id":"goal","kind":"objective"},{"id":"end","kind":"complete"},{"id":"fail","kind":"fail"}],
"edges":[{"id":"a","from":{"node":"start","port":"next"},"to":{"node":"goal","port":"in"}},
{"id":"b","from":{"node":"goal","port":"success"},"to":{"node":"end","port":"in"}},
{"id":"c","from":{"node":"goal","port":"failure"},"to":{"node":"fail","port":"in"}}]})", watchedGraph, error));
    watchedGraph.nodes[1].extension = QuestExtensionReference{"native.facts.goal", 1};
    CHECK(catalog.questNodes(manifest, selectedNodes, error));
    CHECK(factHost.configure({{watchedGraph.id, watchedGraph}}, manifest, error, selectedNodes, narrativeDefinitions));
    CHECK(factHost.setFactDependencies("narrative", {memoryFact}, error));
    CHECK(factHost.narrativeFacts().read(memoryFact).status == FactStatus::Value &&
          !factHost.narrativeFacts().read(memoryFact).value.boolean);
    CHECK(factHost.setFactDependencies("native-modules", dependencies, error));
    std::uint64_t watchedId = 0;
    CHECK(factHost.start(watchedGraph.id, {}, watchedId, error));
    CHECK(runtime::nativeQuestFixedTick(factHost, true, run, factRegistry, factLogic, factLevel,
        activeLevel, knownLevels, manifest, nullptr, error));
    factRegistry.get<Counter>(member)->value = 8;
    CHECK(factHost.applyNarrativeFacts({{memoryFact, json("true")}}, error));
    CHECK(runtime::nativeQuestFixedTick(factHost, true, run, factRegistry, factLogic, factLevel,
        activeLevel, knownLevels, manifest, nullptr, error));
    CHECK(observedChanges == 2 && observedNarrative &&
          factHost.runtime().find(watchedId)->status == runtime::QuestStatus::Completed);
    // A narrative fact scoped to an authored level stays readable even when
    // that level is not active; legacy/ECS queries still obey materialization.
    const auto travelRead = runtime::nativeWorldFactReader(run, factRegistry, factLogic, factLevel,
        "forest", knownLevels, manifest, nullptr, &factHost.narrativeFacts());
    CHECK(travelRead(memoryFact).status == FactStatus::Value && travelRead(memoryFact).value.boolean);
    CHECK(travelRead(entityFact).status == FactStatus::Unloaded);
    factHost.resetRun();
    CHECK(!factHost.narrativeFacts().read(memoryFact).value.boolean);
    CHECK(factRegistry.destroy(member));
    const auto beforeDestroyed = factCalls;
    CHECK(read(entityFact).status == FactStatus::Destroyed && factCalls == beforeDestroyed);
    const auto probeNextTick = runtime::nativeQuestObjectiveProbe(run, factRegistry, factLogic,
        runtime::nativeWorldFactReader(run, factRegistry, factLogic, factLevel, activeLevel, knownLevels, manifest));
    CHECK(probeNextTick(questInstance, objective, answer, error) && answer == false);
    manifest.modules = {"inventory"};
    CHECK(catalog.activate(manifest, diagnosticSchemas, run, error) && run.worldQueries().empty());
    // QE-03B.2b: the module's incarnation ID is not a reusable ECS index
    // or an authored placement. The host resolves only the selected owner.
    NativeModule dynamic;
    dynamic.id = "native.dynamic";
    unsigned resolutions = 0, dynamicReads = 0;
    std::map<std::string, entity::Entity> incarnations;
    std::set<std::string> retired;
    dynamic.worldQueries.push_back({{dynamic.id, "count", FactScopeKind::DynamicEntity, QuestValueKind::Integer},
        [&](const NativeFactContext& input) {
            ++dynamicReads;
            const auto* value = input.registry.get<Counter>(*input.entityHandle);
            if (!value) return FactResult::missing();
            Json result = json("0"); result.number = value->value;
            return FactResult::known(result);
        }});
    CHECK(!catalog.add(dynamic, error)); // descriptor alone cannot claim dynamic entities
    dynamic.dynamicEntityResolver = [&](const entity::Registry&, const FactScope& scope) -> NativeDynamicEntityResolution {
        ++resolutions;
        if (scope.id == "throws") throw std::runtime_error("owner failed");
        if (scope.id == "malformed") return {FactStatus::Value, std::nullopt};
        if (scope.id == "sentinel") return {FactStatus::Value, entity::Entity{}};
        if (scope.id == "blocked") return {FactStatus::Unavailable, std::nullopt};
        if (retired.count(scope.id)) return {FactStatus::Destroyed, std::nullopt};
        const auto found = incarnations.find(scope.id);
        return found == incarnations.end() ? NativeDynamicEntityResolution{} :
            NativeDynamicEntityResolution{FactStatus::Value, found->second};
    };
    CHECK(catalog.add(dynamic, error));
    NativeModule otherOwner;
    otherOwner.id = "native.other-owner";
    otherOwner.dynamicEntityResolver = [](const entity::Registry&, const FactScope&) -> NativeDynamicEntityResolution {
        throw std::runtime_error("wrong owner called");
    };
    CHECK(catalog.add(otherOwner, error));
    NativeModuleRun dynamicRun;
    manifest.modules = {dynamic.id};
    CHECK(catalog.activate(manifest, diagnosticSchemas, dynamicRun, error) && resolutions == 0);
    const auto spawned = factRegistry.create();
    CHECK(factRegistry.emplace<Counter>(spawned, Counter{7}));
    incarnations["spawn-1"] = spawned;
    const auto dynamicRead = runtime::nativeWorldFactReader(dynamicRun, factRegistry, factLogic, factLevel,
        activeLevel, knownLevels, manifest);
    FactAddress dynamicFact{dynamic.id, "count", {FactScopeKind::DynamicEntity, "spawn-1", "town", {}, dynamic.id}, "current"};
    FactAddress presence{"ecs", "exists", dynamicFact.scope, "self"};
    CHECK(dynamicRead(dynamicFact).value.number == 7 && resolutions == 1 && dynamicReads == 1);
    CHECK(dynamicRead(presence).value.boolean);
    auto wrong = dynamicFact; wrong.scope.owner = otherOwner.id;
    CHECK(dynamicRead(wrong).status == FactStatus::Unknown);
    wrong = presence; wrong.scope.owner = otherOwner.id;
    CHECK(dynamicRead(wrong).status == FactStatus::Unknown); // registered, but not selected
    wrong = presence; wrong.scope.owner.clear();
    CHECK(dynamicRead(wrong).status == FactStatus::InvalidAddress);
    wrong = presence; wrong.scope.placement = "gate";
    CHECK(dynamicRead(wrong).status == FactStatus::InvalidAddress);
    wrong = presence; wrong.scope.level = "forest";
    CHECK(dynamicRead(wrong).status == FactStatus::Unloaded);
    wrong.scope.level = "missing";
    CHECK(dynamicRead(wrong).status == FactStatus::Unknown);
    CHECK(resolutions == 2 && dynamicReads == 1);
    wrong = presence; wrong.scope.id = "never-seen";
    CHECK(dynamicRead(wrong).status == FactStatus::Unknown);
    wrong.scope.id = "blocked";
    CHECK(dynamicRead(wrong).status == FactStatus::Unavailable);
    for (const auto* invalidId : {"throws", "malformed", "sentinel"}) {
        wrong.scope.id = invalidId;
        CHECK(dynamicRead(wrong).status == FactStatus::ProviderError);
    }
    CHECK(factRegistry.destroy(spawned));
    const auto successor = factRegistry.create();
    CHECK(successor.index == spawned.index && successor.generation != spawned.generation);
    CHECK(factRegistry.emplace<Counter>(successor, Counter{12}));
    incarnations["spawn-2"] = successor;
    CHECK(dynamicRead(dynamicFact).status == FactStatus::Destroyed && dynamicReads == 1);
    wrong = dynamicFact; wrong.scope.id = "spawn-2";
    CHECK(dynamicRead(wrong).value.number == 12 && dynamicReads == 2);
    // The owner retains retirement knowledge independently of live handles.
    incarnations.erase("spawn-1"); retired.insert("spawn-1");
    CHECK(dynamicRead(presence).status == FactStatus::Destroyed);
    const auto beforeUnload = resolutions;
    CHECK(factRegistry.destroy(factLevel.root));
    factLevel.root = factRegistry.create();
    CHECK(dynamicRead(wrong).status == FactStatus::Unloaded && resolutions == beforeUnload);
    const auto nextView = runtime::nativeWorldFactReader(dynamicRun, factRegistry, factLogic, factLevel,
        activeLevel, knownLevels, manifest);
    CHECK(nextView(presence).status == FactStatus::Destroyed);
    CHECK(nextView(wrong).status == FactStatus::Value);

    // Total capacity is checked across activated modules, not just at add().
    NativeModuleCatalog boundedQueries;
    NativeModule full; full.id = "native.full";
    for (std::size_t n = 0; n < maxNativeWorldQueries; ++n)
        full.worldQueries.push_back({{full.id, "q-" + std::to_string(n), FactScopeKind::Game, QuestValueKind::Integer},
            [](const NativeFactContext&) { return FactResult::known(json("0")); }});
    NativeModule extra; extra.id = "native.extra";
    extra.worldQueries.push_back({{extra.id, "query", FactScopeKind::Game, QuestValueKind::Integer},
        [](const NativeFactContext&) { return FactResult::known(json("0")); }});
    CHECK(boundedQueries.add(full, error) && boundedQueries.add(extra, error));
    NativeModuleCatalog boundedDependencies;
    NativeModule watchFull; watchFull.id = "native.watch-full";
    for (std::size_t n = 0; n < maxWorldFactDependencies; ++n)
        watchFull.worldFactDependencies.push_back({"legacy", "variable", {}, "value-" + std::to_string(n)});
    NativeModule watchExtra; watchExtra.id = "native.watch-extra";
    watchExtra.worldFactDependencies = {gameFact};
    CHECK(boundedDependencies.add(watchFull, error) && boundedDependencies.add(watchExtra, error));
    manifest.modules = {watchFull.id, watchExtra.id};
    CHECK(!boundedDependencies.worldFactDependencies(manifest, dependencies, error) && dependencies.size() == 1);
    CHECK(!boundedDependencies.activate(manifest, diagnosticSchemas, run, error));
    manifest.modules = {full.id, extra.id};
    CHECK(!boundedQueries.worldQueryDescriptors(manifest, descriptors, error) && descriptors.size() == 4);
    CHECK(!boundedQueries.activate(manifest, diagnosticSchemas, run, error) && run.worldQueries().empty());

    std::cout << "Native module catalog: selection, validation, rollback, prefab and fixed schedule OK\n";
    return 0;
}

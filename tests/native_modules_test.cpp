#include <fuhgame/project/native_modules.hpp>
#include <fuhgame/project/prefab.hpp>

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
    std::cout << "Native module catalog: selection, validation, rollback, prefab and fixed schedule OK\n";
    return 0;
}

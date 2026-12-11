#include <fuhgame/project/level_scene.hpp>
#include <fuhglgraphics/scene/node.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
using namespace fuhgame;
using namespace fuhgame::project;
using fuhglgraphics::io::Json;

namespace {
LevelPlacement marker(std::string id, double position) {
    LevelPlacement value;
    value.id = std::move(id);
    value.prefabAssetId = "marker-prefab";
    value.transform.translation[0] = position;
    return value;
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: fuhgame_level_demo NEW_PROJECT_DIRECTORY\n";
        return 1;
    }
    const fs::path root = argv[1];
    if (!fs::create_directory(root) || !fs::create_directory(root / "levels") ||
        !fs::create_directory(root / "prefabs")) return 1;

    Manifest manifest;
    manifest.projectId = "level-demo";
    manifest.name = "Level Demo";
    manifest.engineVersion = "0.1.0";
    manifest.startLevel = "levels/start.json";
    manifest.assets = {{"marker-prefab", "prefabs/marker.json"}};
    std::string error, encoded;
    if (!saveManifest(root, manifest, error)) return 1;
    ComponentSchemas schemas;
    SceneComponentFactories sceneFactories;
    if (!registerSceneTransform(schemas, sceneFactories, error)) return 1;
    Prefab prefab;
    prefab.id = "marker";
    Json fields;
    if (!fuhglgraphics::io::parseJson(R"({"translation":[0,1,0]})", fields)) return 1;
    prefab.entities = {{"marker", "", {{"scene.transform", 1, fields}}}};
    if (!encodePrefab(prefab, schemas, manifest, encoded, error)) return 1;
    {
        std::ofstream output(root / "prefabs/marker.json", std::ios::binary);
        output << encoded;
        if (!output) return 1;
    }

    // Only a neutral deterministic example; production dungeon generation
    // remains an independent graphics-library feature.
    LevelGenerators generators;
    if (!generators.add("demo-row", 1, [](const LevelGeneratorSpec& spec,
        std::vector<LevelPlacement>& result, std::string& diagnostic) {
        if (spec.parameters.size() != 1 || !spec.parameters.at("spacing").isNumber()) {
            diagnostic = "Expected numeric spacing";
            return false;
        }
        for (int index = 0; index < 3; ++index)
            result.push_back(marker("generated-" + std::to_string(index),
                                    spec.seed % 7 + index * spec.parameters.at("spacing").number));
        return true;
    }, error)) return 1;
    LevelDocument authored;
    authored.id = "authored";
    authored.authored = {marker("manual", 12)};
    LevelDocument procedural;
    procedural.id = "procedural";
    procedural.mode = LevelMode::Procedural;
    Json parameters;
    if (!fuhglgraphics::io::parseJson(R"({"spacing":3})", parameters)) return 1;
    procedural.generator = LevelGeneratorSpec{"demo-row", 1, 42, parameters};
    LevelDocument hybrid = procedural;
    hybrid.id = "hybrid";
    hybrid.mode = LevelMode::Hybrid;
    hybrid.authored = authored.authored;
    hybrid.overrides = {{"generated-0", std::nullopt},
                        {"generated-1", marker("generated-1", 10)}};

    std::vector<LevelPlacement> resolved;
    std::cout << "LEVEL DOCUMENT v1 / CPU MATERIALIZATION\n";
    for (const auto* level : {&authored, &procedural, &hybrid}) {
        if (!resolveLevel(*level, manifest, generators, resolved, error)) {
            std::cerr << error << '\n'; return 1;
        }
        std::cout << level->id << ": " << resolved.size() << " resolved placements\n";
    }
    if (!saveLevel(root, manifest.startLevel, hybrid, manifest, error)) return 1;
    Manifest reopenedProject;
    LevelDocument reopenedLevel;
    if (!loadManifest(root, reopenedProject, error) ||
        !loadStartLevel(root, reopenedProject, reopenedLevel, error) ||
        !encodeLevel(hybrid, manifest, encoded, error)) return 1;
    std::string reopenedJson;
    if (!encodeLevel(reopenedLevel, reopenedProject, reopenedJson, error) || encoded != reopenedJson ||
        !resolveLevel(reopenedLevel, reopenedProject, generators, resolved, error)) return 1;
    std::cout << "\nproject.json -> " << reopenedProject.startLevel << "\n"
              << "Saved and reopened: identical JSON\n"
              << "Generator: " << reopenedLevel.generator->id << " v" << reopenedLevel.generator->version
              << " | seed " << reopenedLevel.generator->seed << '\n'
              << "Suppressed: generated-0 | Replaced: generated-1\n\n";

    entity::Registry registry;
    fuhglgraphics::scene::Node graph("scene");
    entity::SceneBindings bindings(registry);
    fuhglgraphics::assets::AssetDatabase database;
    LevelInstance instance;
    if (!instantiateLevel(reopenedLevel, reopenedProject, generators, schemas, root,
                          database, sceneFactories, bindings, graph, instance, error)) {
        std::cerr << error << '\n'; return 1;
    }
    const auto* level = registry.get<entity::SceneBinding>(instance.root)->node();
    std::cout << level->name() << '\n';
    for (const auto& placement : resolved) {
        const auto& item = instance.placements.at(placement.id);
        const auto* anchor = registry.get<entity::SceneBinding>(item.anchor)->node();
        const auto* child = registry.get<entity::SceneBinding>(item.entities.at("marker"))->node();
        if (!anchor || !child || child->parent() != anchor || anchor->parent() != level ||
            anchor->translation.x != placement.transform.translation[0] || child->translation.y != 1.f) return 1;
        std::cout << "  + " << anchor->name() << "  X=" << anchor->translation.x
                  << " -> " << child->name() << "  local Y=" << child->translation.y << '\n';
    }
    std::cout << "ECS entities: " << registry.size() << " | Scene level roots: " << graph.childCount() << "\n";
    if (registry.size() != 7 || graph.childCount() != 1 ||
        !registry.destroy(instance.root) || !bindings.synchronize() ||
        registry.size() != 0 || graph.childCount() != 0) return 1;
    std::cout << "Unload: " << registry.size() << " entities, " << graph.childCount() << " scene roots\n";
    return 0;
}

#include <fuhgame/project/scene_prefab.hpp>
#include <fuhglgraphics/scene/node.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
namespace scene = fuhglgraphics::scene;
namespace assets = fuhglgraphics::assets;
using namespace fuhgame;
using namespace fuhgame::project;
using fuhglgraphics::io::Json;

namespace {
Json json(const char* text) {
    Json result;
    if (!fuhglgraphics::io::parseJson(text, result)) throw std::runtime_error("Invalid demo JSON");
    return result;
}
struct MaterialReference { std::string logicalId; };
// CPU-only demonstration adapter: a real imported shader is supplied to the
// scene component. It does not create GPU objects or pretend to render a mesh.
class ImportedShader final : public scene::Component {
public:
    ImportedShader(assets::AssetId id, std::string source) : id(id), source(std::move(source)) {}
    assets::AssetId id;
    std::string source;
};
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: fuhgame_scene_prefab_demo NEW_PROJECT_DIRECTORY\n";
        return 1;
    }
    const fs::path root = argv[1];
    if (!fs::create_directory(root) || !fs::create_directory(root / "assets")) {
        std::cerr << "Provide a new project directory. Existing data is not overwritten.\n";
        return 1;
    }
    std::ofstream(root / "assets/common.glsl") << "float roughness() { return 0.6; }\n";
    std::ofstream(root / "assets/door.frag") << "#version 140\n#include \"common.glsl\"\nvoid main() {}\n";

    std::string error;
    assets::AssetDatabase database;
    if (!database.open(root.string(), (root / ".cache").string(), &error)) {
        std::cerr << error << '\n'; return 1;
    }
    database.scan();

    Manifest project;
    project.projectId = "scene-demo";
    project.name = "Scene Prefab Demo";
    project.engineVersion = "0.1.0";
    project.assets = {{"door-shader", "assets/door.frag"}};
    ComponentSchemas schemas;
    SceneComponentFactories sceneFactories;
    if (!registerSceneTransform(schemas, sceneFactories, error) ||
        !schemas.add({"material-ref", 1, {{"shader", FieldKind::AssetId, {}, {}, {}}}},
            [](entity::Registry& registry, entity::Entity handle, const Json& fields, std::string&) {
                return registry.emplace<MaterialReference>(handle, MaterialReference{fields.at("shader").str}) != nullptr;
            }, error)) {
        std::cerr << error << '\n'; return 1;
    }
    sceneFactories.emplace("material-ref", [](scene::Node& node, const Json& fields,
                                             const PrefabAssets& imported, std::string&) {
        const auto& shader = imported.at(fields.at("shader").str);
        node.attach<ImportedShader>(shader.record.id, std::string(shader.bytes.begin(), shader.bytes.end()));
        return true;
    });

    Prefab prefab;
    prefab.id = "door";
    prefab.entities = {
        {"frame", "", {{"scene.transform", 1, json(R"({"translation":[2,0,3]})")},
                      {"material-ref", 1, json(R"({"shader":"door-shader"})")}}},
        {"handle", "frame", {{"scene.transform", 1, json(R"({"translation":[1,0,0]})")}}}
    };
    PrefabVariant variant;
    variant.id = "wide-door";
    variant.basePrefabId = "door";
    variant.overrides = {{"handle", "scene.transform", "translation", json("[2,0,0]")}};

    entity::Registry registry;
    scene::Node graph("scene-root");
    entity::SceneBindings bindings(registry);
    PrefabInstance instance;
    auto instantiate = [&](const PrefabVariant* value) {
        return instantiateScenePrefab(prefab, value, schemas, project, root, database, sceneFactories,
                                      bindings, graph, instance, error);
    };
    if (instantiate(nullptr) || graph.childCount() != 0 || registry.size() != 0) return 1;
    std::cout << "SCENE PREFAB / CPU MATERIALIZATION\n"
              << "Before import: " << error << '\n'
              << "Scene roots: " << graph.childCount() << " | ECS entities: " << registry.size() << "\n\n";
    const auto imports = database.importChanged();
    if (imports.imported.size() != 2 || !imports.failed.empty()) return 1;
    if (!instantiate(&variant)) { std::cerr << error << '\n'; return 1; }
    auto* frame = registry.get<entity::SceneBinding>(instance.at("frame"))->node();
    auto* handle = registry.get<entity::SceneBinding>(instance.at("handle"))->node();
    const auto* shader = frame->find<ImportedShader>();
    assets::AssetRecord record;
    if (!shader || !database.findByPath("assets/door.frag", record) ||
        shader->id != record.id || shader->source.find("float roughness()") == std::string::npos ||
        shader->source.find("#include") != std::string::npos || handle->parent() != frame ||
        handle->translation.x != 2.f || graph.childCount() != 1 || registry.size() != 2) return 1;

    std::cout << "Imported assets: " << imports.imported.size() << " (shader + dependency)\n"
              << "Logical asset: door-shader -> assets/door.frag\n"
              << "Stable database asset ID: verified\n"
              << "Derived shader includes resolved: yes\n\n"
              << graph.name() << '\n'
              << "  + " << frame->name() << "  local position = (2, 0, 3)\n"
              << "    + " << handle->name() << "  local position = (" << handle->translation.x << ", 0, 0)\n"
              << "Variant: " << variant.id << " | Live ECS entities: " << registry.size() << '\n'
              << "SceneBinding: one node per live entity\n\n";
    if (!registry.destroy(instance.at("frame")) || !bindings.synchronize() ||
        graph.childCount() != 0 || registry.size() != 0) return 1;
    std::cout << "Destroy root entity + synchronize:\n"
              << "Scene roots: " << graph.childCount() << " | ECS entities: " << registry.size() << '\n';
    return 0;
}

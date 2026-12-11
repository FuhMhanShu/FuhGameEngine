#include <fuhgame/project/scene_prefab.hpp>
#include <fuhglgraphics/scene/node.hpp>

#include <cmath>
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
struct TemporaryProject {
    fs::path directory;
    ~TemporaryProject() {
        if (!directory.empty()) { std::error_code ignored; fs::remove_all(directory, ignored); }
    }
    bool create() {
        for (int attempt = 0; attempt < 100; ++attempt) {
            auto path = fs::temp_directory_path() / ("fuhgame-scene-prefab-test-" + std::to_string(attempt));
            std::error_code error;
            if (fs::create_directory(path, error)) { directory = path; return true; }
            if (error && error != std::errc::file_exists) return false;
        }
        return false;
    }
};
Json json(const char* text) {
    Json result;
    if (!fuhglgraphics::io::parseJson(text, result)) throw std::runtime_error("Invalid test JSON");
    return result;
}
struct GameplayAsset { std::string id; };
class ImportedMarker final : public scene::Component {
public:
    ImportedMarker(assets::AssetId id, std::string content) : id(id), content(std::move(content)) {}
    assets::AssetId id;
    std::string content;
};
bool check(bool condition, const char* message, const std::string& error) {
    if (!condition) std::cerr << message << ": " << error << '\n';
    return condition;
}
} // namespace

int main() {
    TemporaryProject temporary;
    if (!temporary.create()) return 1;
    const auto root = temporary.directory / "project";
    fs::create_directories(root / "assets");
    std::ofstream(root / "assets/normal.txt") << "normal";
    std::ofstream(root / "assets/secure.txt") << "secure";
    std::ofstream(root / "assets/broken.frag") << "#include \"missing.glsl\"\n";

    std::string error;
    assets::AssetDatabase database;
    if (!check(database.open(root.string(), (root / ".cache").string(), &error), "Open database", error)) return 1;
    database.scan();

    Manifest project;
    project.projectId = "test";
    project.name = "Scene prefab";
    project.engineVersion = "0.1.0";
    project.assets = {{"normal", "assets/normal.txt"}, {"secure", "assets/secure.txt"},
                      {"broken", "assets/broken.frag"}, {"missing", "assets/missing.txt"}};
    ComponentSchemas schemas;
    SceneComponentFactories sceneFactories;
    if (!check(registerSceneTransform(schemas, sceneFactories, error) &&
               !registerSceneTransform(schemas, sceneFactories, error), "Register transform once", error)) return 1;
    if (!check(schemas.add({"asset-ref", 1, {{"asset", FieldKind::AssetId, json("\"normal\""), {}, {}}}},
        [](entity::Registry& registry, entity::Entity handle, const Json& fields, std::string&) {
            return registry.emplace<GameplayAsset>(handle, GameplayAsset{fields.at("asset").str}) != nullptr;
        }, error), "Register asset schema", error)) return 1;
    sceneFactories.emplace("asset-ref", [](scene::Node& node, const Json& fields,
                                           const PrefabAssets& imported, std::string&) {
        const auto& asset = imported.at(fields.at("asset").str);
        node.attach<ImportedMarker>(asset.record.id, std::string(asset.bytes.begin(), asset.bytes.end()));
        return true;
    });

    Prefab base;
    base.id = "door";
    base.entities = {
        {"handle", "frame", {{"scene.transform", 1, json(R"({"translation":[1,0,0]})")}}},
        {"frame", "", {{"scene.transform", 1, json(R"({"translation":[2,0,3],"rotation-degrees":[0,90,0]})")},
                       {"asset-ref", 1, json("{}")}}}
    };
    PrefabVariant variant;
    variant.id = "secure-door";
    variant.basePrefabId = "door";
    variant.overrides = {{"frame", "asset-ref", "asset", json("\"secure\"")},
                         {"handle", "scene.transform", "translation", json("[2,0,0]")}};

    entity::Registry registry;
    scene::Node graph("scene-root");
    entity::SceneBindings bindings(registry);
    auto& survivor = graph.createChild("survivor");
    const auto survivorId = registry.create();
    if (!bindings.bind(survivorId, survivor)) return 1;
    PrefabInstance instance{{"unchanged", survivorId}}, secure;
    auto instantiate = [&](const PrefabVariant* value, PrefabInstance& output) {
        return instantiateScenePrefab(base, value, schemas, project, root, database, sceneFactories,
                                      bindings, graph, output, error);
    };
    if (!check(!instantiate(nullptr, instance) && instance.count("unchanged") &&
               registry.size() == 1 && graph.childCount() == 1, "Reject unimported asset", error)) return 1;
    auto imports = database.importChanged();
    if (!check(imports.imported.size() == 2 && imports.failed.size() == 1, "Real database import", error)) return 1;
    if (!check(instantiate(nullptr, instance) && instantiate(&variant, secure) &&
               registry.size() == 5 && graph.childCount() == 3, "Two scene instances", error)) return 1;
    auto node = [&](const PrefabInstance& handles, const char* id) {
        const auto* binding = registry.get<entity::SceneBinding>(handles.at(id));
        return binding ? binding->node() : nullptr;
    };
    auto* frame = node(instance, "frame");
    auto* handle = node(instance, "handle");
    auto* secureFrame = node(secure, "frame");
    auto* secureHandle = node(secure, "handle");
    if (!check(frame && handle && secureFrame && secureHandle &&
               frame != secureFrame && handle->parent() == frame && secureHandle->parent() == secureFrame &&
               frame->translation.x == 2.f && handle->translation.x == 1.f &&
               secureHandle->translation.x == 2.f && handle->scale.x == 1.f &&
               std::abs((frame->rotation * fuhgl::math::Vec3{1, 0, 0}).z + 1.f) < 0.0001f &&
               frame->find<ImportedMarker>() && secureFrame->find<ImportedMarker>() &&
               frame->find<ImportedMarker>()->content == "normal" &&
               secureFrame->find<ImportedMarker>()->content == "secure" &&
               frame->find<ImportedMarker>()->id != secureFrame->find<ImportedMarker>()->id &&
               registry.get<GameplayAsset>(secure.at("frame"))->id == "secure",
               "Hierarchy, TRS, derived bytes, IDs and variant", error)) return 1;
    // A selected override replaces the asset before lookup; unused missing
    // references in the manifest do not block healthy instances.
    const auto original = instance;
    auto rejected = [&](const PrefabVariant* value) {
        return !instantiate(value, instance) && !error.empty() && instance == original &&
            registry.size() == 5 && graph.childCount() == 3 && registry.alive(survivorId);
    };
    auto bad = variant;
    bad.overrides[0].value = json("\"missing\"");
    if (!check(rejected(&bad), "Missing source", error)) return 1;
    bad.overrides[0].value = json("\"broken\"");
    if (!check(rejected(&bad), "Failed importer", error)) return 1;
    assets::AssetRecord cached;
    if (!database.findByPath("assets/normal.txt", cached)) return 1;
    const auto derived = fs::path(database.derivedPath(cached.derivedKey));
    const auto savedDerived = temporary.directory / "saved-derived.bin";
    fs::rename(derived, savedDerived);
    if (!check(rejected(nullptr), "Missing cache file", error)) return 1;
    fs::rename(savedDerived, derived);
    fs::remove(root / "assets/secure.txt");
    if (!check(rejected(&variant), "Stale index after source deletion", error)) return 1;

    // Scene adapter failure happens before publishing the subtree or ECS.
    const auto goodFactory = sceneFactories.at("asset-ref");
    sceneFactories["asset-ref"] = [](scene::Node&, const Json&, const PrefabAssets&, std::string&) { return false; };
    if (!check(rejected(nullptr), "Scene adapter failure rolls back", error)) return 1;
    sceneFactories["asset-ref"] = [](scene::Node&, const Json&, const PrefabAssets&, std::string&) -> bool {
        throw std::runtime_error("test exception");
    };
    if (!check(rejected(nullptr), "Scene adapter exception rolls back", error)) return 1;
    sceneFactories["asset-ref"] = goodFactory;

    // Native adapter failure after another entity has already been created.
    if (!schemas.add({"bad-native", 1, {}}, [](entity::Registry&, entity::Entity, const Json&, std::string&) {
        return false;
    }, error)) return 1;
    base.entities[1].components.push_back({"bad-native", 1, json("{}")});
    if (!check(rejected(nullptr), "Native adapter failure", error)) return 1;
    base.entities[1].components.pop_back();
    // Force a late binding conflict by installing a default SceneBinding
    // component in a trusted native adapter (not a supported gameplay schema).
    if (!schemas.add({"binding-conflict", 1, {}}, [](entity::Registry& r, entity::Entity e, const Json&, std::string&) {
        return r.emplace<entity::SceneBinding>(e) != nullptr;
    }, error)) return 1;
    base.entities[1].components.push_back({"binding-conflict", 1, json("{}")});
    if (!check(rejected(nullptr), "Late binding conflict rolls back subtree and entities", error)) return 1;
    base.entities[1].components.pop_back();

    bool rejectedInQuery = false;
    registry.each<GameplayAsset>([&](entity::Entity, GameplayAsset&) {
        rejectedInQuery = !instantiate(nullptr, instance) && instance == original;
    });
    if (!check(rejectedInQuery, "Reject during ECS query", error)) return 1;
    if (!check(registry.destroy(instance.at("frame")) && bindings.synchronize() &&
               !registry.alive(instance.at("handle")) && graph.childCount() == 2 &&
               registry.alive(secure.at("frame")) && registry.alive(survivorId),
               "Cascade lifecycle through existing SceneBindings", error)) return 1;
    std::cout << "Scene prefab hierarchy, TRS, imported assets, variants and transaction checks passed\n";
    return 0;
}

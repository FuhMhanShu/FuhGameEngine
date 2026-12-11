#include <fuhgame/core/version.hpp>
#include <fuhgame/project/prefab.hpp>
#include <iostream>
#include <string_view>

int main() {
    const auto versions = fuhgame::buildInfo();
    std::cout << "FuhGameEngine " << versions.engineVersion
              << ", FuhGlGraphics " << versions.graphicsVersion << '\n';
    // Exercise the new headless API through the installed CMake package.
    fuhgame::project::Manifest project;
    project.projectId = "package-consumer";
    project.name = "Package consumer";
    project.engineVersion = versions.engineVersion;
    std::string json, error;
    fuhgame::project::Manifest loaded;
    if (!fuhgame::project::encodeManifest(project, json, error) ||
        !fuhgame::project::decodeManifest(json, loaded, error) ||
        loaded.projectId != project.projectId) {
        std::cerr << "Project manifest package check failed: " << error << '\n';
        return 1;
    }
    // Prove that the installed headers and library materialize a native component.
    struct Marker {};
    fuhgame::project::ComponentSchemas schemas;
    if (!schemas.add({"marker", 1, {}},
        [](fuhgame::entity::Registry& registry, fuhgame::entity::Entity entity,
           const fuhglgraphics::io::Json&, std::string&) {
            return registry.emplace<Marker>(entity) != nullptr;
        }, error)) {
        std::cerr << error << '\n';
        return 1;
    }
    fuhglgraphics::io::Json fields;
    if (!fuhglgraphics::io::parseJson("{}", fields)) return 1;
    fuhgame::project::Prefab prefab, reopened;
    prefab.id = "consumer-prefab";
    prefab.entities = {{"root", "", {{"marker", 1, fields}}}};
    fuhgame::entity::Registry registry;
    fuhgame::project::PrefabInstance instance;
    if (!fuhgame::project::encodePrefab(prefab, schemas, loaded, json, error) ||
        !fuhgame::project::decodePrefab(json, schemas, loaded, reopened, error) ||
        !fuhgame::project::instantiatePrefab(reopened, nullptr, schemas, loaded, registry, instance, error) ||
        !registry.get<Marker>(instance.at("root"))) {
        std::cerr << "Prefab package check failed: " << error << '\n';
        return 1;
    }
    return std::string_view(versions.engineVersion) == EXPECTED_ENGINE_VERSION
        && !std::string_view(versions.graphicsVersion).empty() ? 0 : 1;
}

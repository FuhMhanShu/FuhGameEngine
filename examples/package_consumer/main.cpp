#include <fuhgame/core/version.hpp>
#include <fuhgame/project/manifest.hpp>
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
    return std::string_view(versions.engineVersion) == EXPECTED_ENGINE_VERSION
        && !std::string_view(versions.graphicsVersion).empty() ? 0 : 1;
}

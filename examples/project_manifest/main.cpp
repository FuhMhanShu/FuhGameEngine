#include <fuhgame/project/manifest.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
using namespace fuhgame::project;

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: fuhgame_project_manifest_demo NEW_PROJECT_DIRECTORY\n";
        return 2;
    }
    // Never overwrite an existing project. The demo owns only the new folder.
    const auto root = fs::u8path(argv[1]);
    std::error_code ec;
    if (!fs::create_directory(root, ec)) {
        std::cerr << "Choose a new project directory: " << ec.message() << '\n';
        return 1;
    }
    if (!fs::create_directory(root / "levels", ec) ||
        !fs::create_directory(root / "assets", ec)) return 1;
    // These are reference placeholders, not instantiated scene or asset files.
    std::ofstream(root / "levels/start.json") << "{}\n";
    std::ofstream(root / "assets/door.fasset") << "demo reference\n";

    Manifest project;
    project.projectId = "editor-demo";
    project.name = "Editor Demo";
    project.engineVersion = "0.1.0";
    project.startLevel = "levels/start.json";
    project.modules = {"gameplay"};
    project.assets = {{"door", "assets/door.fasset"}};
    std::string error, original, reopened;
    Manifest loaded;
    if (!saveManifest(root, project, error) || !loadManifest(root, loaded, error) ||
        !encodeManifest(project, original, error) || !encodeManifest(loaded, reopened, error) ||
        original != reopened || !validateReferences(root, loaded, error)) {
        std::cerr << error << '\n';
        return 1;
    }
    std::cout << "PROJECT MANIFEST v" << loaded.formatVersion << '\n'
              << "Saved project.json and reopened it.\n"
              << "Roundtrip: identical | References: valid\n\n"
              << reopened;
    fs::path resolved;
    if (resolveProjectFile(root, "../outside.json", resolved, error)) return 1;
    std::cout << "\nRejected traversal: " << error << '\n';
    fs::remove(root / "assets/door.fasset", ec);
    if (validateReferences(root, loaded, error)) return 1;
    std::cout << "Missing reference: " << error << '\n';
    if (!loadManifest(root, loaded, error)) return 1;
    std::cout << "Project remains readable for repair.\n";
    return 0;
}

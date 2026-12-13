#include <fuhgame/project/project_template.hpp>
#include <fuhgame/project/level.hpp>
#include <fuhgame/project/manifest.hpp>
#include "document_files.hpp"
#include "document_validation.hpp"

#include <algorithm>
#include <system_error>

namespace fuhgame::project {
namespace {
namespace fs = std::filesystem;
using namespace detail;

constexpr const char* markerPrefab =
    "{\n"
    "  \"formatVersion\": 1,\n"
    "  \"id\": \"marker\",\n"
    "  \"entities\": [\n"
    "    {\"id\": \"base\", \"parent\": null, \"components\": [{\"type\":\"scene.transform\",\"version\":1,\"fields\":{}}]}\n"
    "  ]\n"
    "}\n";
} // namespace

const char* projectTemplateName(ProjectTemplate kind) noexcept {
    switch (kind) {
    case ProjectTemplate::Empty: return "leer";
    case ProjectTemplate::Dungeon: return "dungeon";
    }
    return "leer";
}

bool projectTemplateFromName(const std::string& name, ProjectTemplate& out) noexcept {
    if (name == "leer" || name == "empty") { out = ProjectTemplate::Empty; return true; }
    if (name == "dungeon") { out = ProjectTemplate::Dungeon; return true; }
    return false;
}

std::string projectIdFromName(const std::string& name) {
    std::string id;
    bool dash = false;
    auto push = [&](const std::string& text) {
        if (dash && !id.empty()) id += '-';
        dash = false;
        id += text;
    };
    for (std::size_t i = 0; i < name.size(); ++i) {
        const auto c = static_cast<unsigned char>(name[i]);
        if (c >= 'A' && c <= 'Z') push(std::string(1, char(c - 'A' + 'a')));
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) push(std::string(1, char(c)));
        else if (c == 0xC3 && i + 1 < name.size()) {
            // Two-byte UTF-8 of the German special letters.
            const auto next = static_cast<unsigned char>(name[++i]);
            switch (next) {
            case 0xA4: case 0x84: push("ae"); break; // ä Ä
            case 0xB6: case 0x96: push("oe"); break; // ö Ö
            case 0xBC: case 0x9C: push("ue"); break; // ü Ü
            case 0x9F: push("ss"); break;            // ß
            default: dash = true;
            }
        } else dash = true;
    }
    if (id.size() > 64) id.resize(64);
    while (!id.empty() && id.back() == '-') id.pop_back();
    return id;
}

bool createProject(const fs::path& folder, const std::string& name, ProjectTemplate kind,
                   const std::string& engineVersion, std::string& error) {
    error.clear();
    if (!validText(name, 64)) return fail(error, "The project name must be 1 to 64 characters of plain text");
    const auto id = projectIdFromName(name);
    if (id.empty() || !validId(id)) return fail(error, "The project name needs at least one letter or digit");
    std::error_code ec;
    const bool existed = fs::exists(folder, ec);
    if (existed && (!fs::is_directory(folder, ec) || !fs::is_empty(folder, ec)))
        return fail(error, "The folder already exists and is not empty: " + folder.string());
    if (!existed && !fs::create_directories(folder, ec)) return fail(error, "Cannot create the folder " + folder.string());
    // Remove everything again on failure (the folder too, when it was created here).
    bool done = false;
    struct Cleanup {
        const fs::path& folder; bool existed; bool& done;
        ~Cleanup() {
            if (done) return;
            std::error_code ignored;
            if (existed) for (const auto& entry : fs::directory_iterator(folder, ignored)) fs::remove_all(entry.path(), ignored);
            else fs::remove_all(folder, ignored);
        }
    } cleanup{folder, existed, done};

    if (!fs::create_directory(folder / "levels", ec) || !fs::create_directory(folder / "prefabs", ec))
        return fail(error, "Cannot create the project folders");
    if (!writeProjectDocument(folder, "prefabs/marker.json", markerPrefab, error)) return false;

    Manifest manifest;
    manifest.projectId = id;
    manifest.name = name;
    manifest.engineVersion = engineVersion;
    manifest.startLevel = "levels/start.json";
    manifest.assets.push_back({"marker", "prefabs/marker.json"});
    LevelDocument level;
    level.id = "start";
    if (kind == ProjectTemplate::Empty) {
        LevelPlacement spawn;
        spawn.id = "spawn"; spawn.prefabAssetId = "marker";
        level.authored.push_back(spawn);
    } else {
        LevelWorld world;
        world.kind = LevelWorldKind::Dungeon;
        world.seed = 1;
        level.world = world;
    }
    if (!saveManifest(folder, manifest, error) || !saveLevel(folder, manifest.startLevel, level, manifest, error)) return false;
    done = true;
    return true;
}

std::vector<fs::path> findProjects(const fs::path& parent) {
    std::vector<fs::path> projects;
    std::error_code ec;
    for (fs::directory_iterator it(parent, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code check;
        if (it->is_directory(check) && fs::is_regular_file(it->path() / "project.json", check)) projects.push_back(it->path());
    }
    std::sort(projects.begin(), projects.end());
    return projects;
}

} // namespace fuhgame::project

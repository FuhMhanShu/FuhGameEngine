#include <fuhgame/project/manifest.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace fs = std::filesystem;
using namespace fuhgame::project;

namespace {
struct TestDirectory {
    fs::path path;
    ~TestDirectory() {
        if (!path.empty()) { std::error_code ignored; fs::remove_all(path, ignored); }
    }
};

bool createTestDirectory(TestDirectory& directory) {
    for (int attempt = 0; attempt < 100; ++attempt) {
        const auto candidate = fs::temp_directory_path() /
            ("fuhgame-project-manifest-test-" + std::to_string(attempt));
        std::error_code ec;
        if (fs::create_directory(candidate, ec)) { directory.path = candidate; return true; }
        if (ec && ec != std::errc::file_exists) return false;
    }
    return false;
}

bool report(bool condition, const char* message, const std::string& error) {
    if (!condition) std::cerr << message << ": " << error << '\n';
    return condition;
}
} // namespace

int main() {
    std::string error;
    Manifest empty;
    empty.projectId = "my-game";
    empty.name = "My game";
    empty.engineVersion = "0.1.0";

    std::string json, roundtrip;
    Manifest decoded;
    if (!report(encodeManifest(empty, json, error) && decodeManifest(json, decoded, error) &&
                encodeManifest(decoded, roundtrip, error) && json == roundtrip &&
                decoded.startLevel.empty(), "Empty project roundtrip", error)) return 1;

    Manifest project = empty;
    project.name = "My game \"prototype\"";
    project.startLevel = "levels/start.json";
    project.modules = {"gameplay.core", "inventory"};
    project.assets = {{"wall", "assets/Stone Wall.fasset"}, {"door", "assets/door.fasset"}};
    if (!report(encodeManifest(project, json, error) && decodeManifest(json, decoded, error) &&
                encodeManifest(decoded, roundtrip, error) && json == roundtrip,
                "Populated project roundtrip", error)) return 1;
    const auto previous = json;
    auto rejectsJson = [&](const std::string& input) {
        std::string preserved;
        return !decodeManifest(input, decoded, error) && !error.empty() &&
            encodeManifest(decoded, preserved, error) && preserved == previous;
    };
    if (!report(rejectsJson("{") && rejectsJson(R"({"formatVersion":2})") &&
                rejectsJson(R"({"formatVersion":1.5})") &&
                rejectsJson(R"({"formatVersion":1,"projectId":"game","name":"Game","engineVersion":"0.1","startLevel":null,"modules":[],"assets":[],"extra":1})") &&
                rejectsJson(R"({"formatVersion":1,"projectId":"game","name":"Game","engineVersion":"0.1","startLevel":null,"modules":{},"assets":[]})") &&
                rejectsJson(R"({"formatVersion":1,"projectId":"game","name":"Game","\u006eame":"Other","engineVersion":"0.1","startLevel":null,"modules":[],"assets":[]})") &&
                rejectsJson(R"({"formatVersion":1,"projectId":"game","name":"Game","engineVersion":"0.1","startLevel":null,"modules":[],"assets":[{"id":"a","path":"assets/a","path":"assets/b"}]})") &&
                rejectsJson(R"({"formatVersion":1,"projectId":"game","name":"Game","engineVersion":"0.1","startLevel":"","modules":[],"assets":[]})") &&
                rejectsJson(std::string(1024 * 1024 + 1, ' ')),
                "Malformed or unsupported JSON must preserve previous project", error)) return 1;

    for (const auto* path : {"../secret", "a/../b", "/etc/passwd", "C:/file",
             "C:file", "a\\b", "a//b", "a/./b", "a/", "a/NUL.txt", "a/COM1",
             "a/CON .txt", "a/file.", " a", "a/file ", "a/file:stream", "a/<file"}) {
        auto invalid = project;
        invalid.assets[0].path = path;
        std::string unchanged = "keep";
        if (!report(!encodeManifest(invalid, unchanged, error) && unchanged == "keep",
                    path, error)) return 1;
    }
    auto invalid = project;
    invalid.name = std::string(1, char(0xff));
    if (!report(!validateManifest(invalid, error), "Invalid UTF-8 name", error)) return 1;
    invalid = project;
    invalid.name = u8"\u00dcberwelt \u2013 Spiel";
    if (!report(validateManifest(invalid, error), "Valid UTF-8 display name", error)) return 1;
    invalid = project;
    invalid.modules.push_back(project.modules.front());
    if (!report(!validateManifest(invalid, error), "Duplicate module ID", error)) return 1;
    invalid = project;
    invalid.assets[1].id = project.assets[0].id;
    if (!report(!validateManifest(invalid, error), "Duplicate asset ID", error)) return 1;
    invalid = project;
    invalid.assets[1].path = "assets/stone wall.fasset";
    if (!report(!validateManifest(invalid, error), "Portable case-insensitive duplicate path", error)) return 1;

    TestDirectory temporary;
    if (!report(createTestDirectory(temporary), "Create temporary test directory", error)) return 1;
    const auto root = temporary.path / "game";
    fs::create_directories(root / "levels");
    fs::create_directories(root / "assets");
    std::ofstream(root / "levels/start.json") << "{}";
    std::ofstream(root / "assets/Stone Wall.fasset") << "wall";
    std::ofstream(root / "assets/door.fasset") << "door";

    if (!report(saveManifest(root, empty, error) && loadManifest(root, decoded, error) &&
                decoded.startLevel.empty() && saveManifest(root, project, error) &&
                loadManifest(root, decoded, error) && encodeManifest(decoded, roundtrip, error) &&
                roundtrip == previous && validateReferences(root, decoded, error),
                "Save, replace, load and validate referenced files", error)) return 1;
    if (!report(!saveManifest(root, invalid, error) && loadManifest(root, decoded, error) &&
                encodeManifest(decoded, roundtrip, error) && roundtrip == previous,
                "Invalid save must not overwrite the project", error)) return 1;

    fs::path resolved;
    if (!report(resolveProjectFile(root, project.startLevel, resolved, error) &&
                fs::is_regular_file(resolved), "Resolve internal file", error)) return 1;
    const auto originalPath = resolved;
    fs::remove(root / "assets/door.fasset");
    if (!report(!validateReferences(root, project, error) && !error.empty() &&
                !resolveProjectFile(root, "assets/door.fasset", resolved, error) &&
                resolved == originalPath && loadManifest(root, decoded, error),
                "Missing references are detected separately; project remains readable", error)) return 1;
    if (!report(!resolveProjectFile(root, "assets", resolved, error), "Reject directory", error)) return 1;

    // Windows may require Developer Mode or administrator rights for symlinks.
    // Test actual canonical containment wherever the platform permits them.
    const auto outside = temporary.path / "game-other";
    fs::create_directory(outside);
    std::ofstream(outside / "secret.txt") << "outside";
    std::error_code symlinkError;
    fs::create_symlink(outside / "secret.txt", root / "assets/escape.txt", symlinkError);
    if (!symlinkError) {
        if (!report(!resolveProjectFile(root, "assets/escape.txt", resolved, error),
                    "Reject symlink outside canonical root", error)) return 1;
        fs::remove(root / "project.json");
        fs::create_symlink(outside / "secret.txt", root / "project.json", symlinkError);
        if (!symlinkError && !report(!saveManifest(root, project, error) &&
                !loadManifest(root, decoded, error), "Reject linked project.json", error)) return 1;
    } else {
        std::cout << "Symlink test unavailable on this system: " << symlinkError.message() << '\n';
    }
    return 0;
}

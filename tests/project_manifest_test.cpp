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
    // v2: categories and tags roundtrip; a v1 file loads and is migrated; bad metadata is rejected.
    Manifest sorted = project;
    sorted.assets[0].category = "moebel";
    sorted.assets[0].tags = {"holz", "alt"};
    if (!report(Manifest::currentFormatVersion == 2 && encodeManifest(sorted, json, error) && decodeManifest(json, decoded, error) &&
                decoded.formatVersion == 2 && decoded.assets[0].category == "moebel" &&
                decoded.assets[0].tags == std::vector<std::string>{"holz", "alt"} && decoded.assets[1].category.empty() &&
                json.find("category") != std::string::npos && encodeManifest(decoded, roundtrip, error) && json == roundtrip,
                "Category and tags roundtrip", error)) return 1;
    Manifest legacy;
    const std::string v1 = R"({"formatVersion":1,"projectId":"game","name":"Game","engineVersion":"0.1","startLevel":null,"modules":[],"assets":[{"id":"a","path":"assets/a.fasset"}]})";
    const std::string v1Tags = R"({"formatVersion":1,"projectId":"game","name":"Game","engineVersion":"0.1","startLevel":null,"modules":[],"assets":[{"id":"a","path":"assets/a.fasset","tags":[]}]})";
    if (!report(decodeManifest(v1, legacy, error) && legacy.formatVersion == 2 && legacy.assets.size() == 1 &&
                legacy.assets[0].category.empty() && !decodeManifest(v1Tags, legacy, error) &&
                encodeManifest(legacy, roundtrip, error) && roundtrip.find("\"formatVersion\": 2") != std::string::npos,
                "v1 loads and migrates, v1 rejects v2 fields", error)) return 1;
    auto invalidMetadata = [&](auto change) {
        Manifest copy = sorted;
        change(copy);
        std::string text;
        return !encodeManifest(copy, text, error) && !error.empty();
    };
    if (!report(invalidMetadata([](Manifest& m) { m.assets[0].category = "Möbel"; }) &&
                invalidMetadata([](Manifest& m) { m.assets[0].category = std::string(33, 'a'); }) &&
                invalidMetadata([](Manifest& m) { m.assets[0].tags = {"x", "x"}; }) &&
                invalidMetadata([](Manifest& m) { m.assets[0].tags = std::vector<std::string>(13, "t"); }) &&
                invalidMetadata([](Manifest& m) { m.assets[0].tags = {"Gross"}; }),
                "Invalid category and tags are rejected", error)) return 1;
    if (!report(assetCategory({"s", "sounds/a.WAV", "", {}}) == "ton" && assetCategory({"s", "sounds/x.sound.json", "", {}}) == "ton" &&
                assetCategory({"p", "prefabs/game/a.json", "", {}}) == "physik" && assetCategory({"p", "prefabs/props/a.json", "", {}}) == "props" &&
                assetCategory({"p", "prefabs/a.json", "", {}}) == "bausteine" && assetCategory({"i", "tex/a.png", "", {}}) == "bild" &&
                assetCategory({"w", "worlds/x_osm.json", "", {}}) == "karte" && assetCategory({"o", "other/a.bin", "", {}}) == "sonstiges" &&
                assetCategory({"e", "sounds/a.wav", "lampen", {}}) == "lampen", "Category by file kind", error)) return 1;
    if (!report(encodeManifest(project, json, error) && decodeManifest(json, decoded, error), "Re-encode the populated project", error)) return 1;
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

#include <fuhgame/project/manifest.hpp>
#include "document_validation.hpp"
#include "document_files.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <initializer_list>
#include <set>
#include <string_view>
#include <system_error>
#include <utility>

namespace fuhgame::project {
namespace {
using namespace detail;
namespace fs = std::filesystem;
constexpr std::size_t maxManifestBytes = 1024 * 1024;

Json boolValue(bool value) { Json out; out.type = Json::Type::Bool; out.boolean = value; return out; }

std::string asciiLower(std::string value) {
    for (char& c : value) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return value;
}

// v1 uses a conservative portable path alphabet. ASCII paths behave the same
// on Windows and POSIX, while display names can still use UTF-8.
bool validPath(std::string_view value) {
    if (value.empty() || value.size() > 1024) return false;
    std::size_t begin = 0;
    while (begin <= value.size()) {
        const auto end = value.find('/', begin);
        const auto part = value.substr(begin, end - begin);
        if (part.empty() || part == "." || part == ".." ||
            part.front() == ' ' || part.back() == ' ' || part.back() == '.' ||
            part.size() > 255) return false;
        for (char c : part) {
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '_' || c == '-' ||
                  c == '.' || c == ' ')) return false;
        }
        // Windows also reserves device names with extensions.
        auto stem = asciiLower(std::string(part.substr(0, part.find('.'))));
        while (!stem.empty() && stem.back() == ' ') stem.pop_back();
        if (stem == "con" || stem == "prn" || stem == "aux" || stem == "nul" ||
            (stem.size() == 4 && (stem.substr(0, 3) == "com" || stem.substr(0, 3) == "lpt") &&
             stem[3] >= '0' && stem[3] <= '9')) return false;
        if (end == std::string_view::npos) return true;
        begin = end + 1;
    }
    return false;
}

bool canonicalRoot(const fs::path& root, fs::path& output, std::string& error) {
    std::error_code ec;
    auto canonical = fs::canonical(root, ec);
    if (ec || !fs::is_directory(canonical, ec) || ec)
        return fail(error, "Project root must be an existing directory");
    output = std::move(canonical);
    return true;
}

// Component-wise comparison is essential: /game-other is not inside /game.
bool isDescendant(const fs::path& root, const fs::path& file) {
    auto rootPart = root.begin();
    auto filePart = file.begin();
    for (; rootPart != root.end(); ++rootPart, ++filePart)
        if (filePart == file.end() || *rootPart != *filePart) return false;
    return filePart != file.end();
}

bool manifestTarget(const fs::path& root, fs::path& target, std::string& error) {
    fs::path canonical;
    if (!canonicalRoot(root, canonical, error)) return false;
    target = canonical / "project.json";
    std::error_code ec;
    const auto status = fs::symlink_status(target, ec);
    if (ec && ec != std::errc::no_such_file_or_directory)
        return fail(error, "Cannot inspect project.json: " + ec.message());
    if (fs::exists(status) && !fs::is_regular_file(status))
        return fail(error, "project.json must be a regular file, not a symbolic link");
    return true;
}

// Created exclusively via create_directory: never follow a pre-existing temp
// file or directory. The scope guard removes only the directory we created.
struct TemporaryDirectory {
    fs::path path;
    ~TemporaryDirectory() {
        if (!path.empty()) {
            std::error_code ignored;
            fs::remove(path / "project.json", ignored);
            fs::remove(path, ignored);
        }
    }
};

bool createTemporaryDirectory(const fs::path& root, TemporaryDirectory& temporary,
                              std::string& error) {
    for (int attempt = 0; attempt < 100; ++attempt) {
        const auto candidate = root / (".project-save-" + std::to_string(attempt));
        std::error_code ec;
        if (fs::create_directory(candidate, ec)) { temporary.path = candidate; return true; }
        if (ec && ec != std::errc::file_exists)
            return fail(error, "Cannot create temporary save directory: " + ec.message());
    }
    return fail(error, "No available temporary save directory");
}
} // namespace

bool SoundImport::valid() const noexcept {
    return std::isfinite(gainDb) && gainDb >= minGainDb && gainDb <= maxGainDb;
}

bool isSoundPath(const std::string& path) {
    const auto lower = asciiLower(path);
    const auto ends = [&](const char* suffix) {
        const std::string tail = suffix;
        return lower.size() >= tail.size() && lower.compare(lower.size() - tail.size(), tail.size(), tail) == 0;
    };
    return ends(".wav") || ends(".ogg") || ends(".sound.json");
}

bool MeshSettings::valid() const noexcept {
    const auto in = [](double v, double lo, double hi) { return std::isfinite(v) && v >= lo && v <= hi; };
    return percent >= minPercent && percent <= 100 && in(scale, minScale, maxScale) && in(yaw, -360.0, 360.0) && in(stride, 0.0, maxStride) &&
           (!marks || (marks->size() <= ModelMark::maxPerModel && std::all_of(marks->begin(), marks->end(), [](const auto& mark) { return mark.valid(); }))) &&
           animation.size() <= 256 && (animation.empty() || !file.empty()) &&
           in(tint[0], 0.0, maxTint) && in(tint[1], 0.0, maxTint) && in(tint[2], 0.0, maxTint);
}

bool isMeshPath(const std::string& path) {
    const auto lower = asciiLower(path);
    const auto ends = [&](const std::string& tail) {
        return lower.size() > tail.size() && lower.compare(lower.size() - tail.size(), tail.size(), tail) == 0; };
    return ends(".glb") || ends(".gltf");
}

bool validateManifest(const Manifest& manifest, std::string& error) {
    error.clear();
    if (manifest.formatVersion != Manifest::currentFormatVersion)
        return fail(error, "Unsupported project format version");
    if (!validId(manifest.projectId)) return fail(error, "Invalid projectId");
    if (!validText(manifest.name, 256)) return fail(error, "Invalid project name");
    if (!validText(manifest.engineVersion, 64)) return fail(error, "Invalid engineVersion");
    if (!manifest.startLevel.empty() && !validPath(manifest.startLevel))
        return fail(error, "Invalid startLevel path");
    std::set<std::string> moduleIds;
    for (const auto& module : manifest.modules) {
        if (!validId(module) || !moduleIds.insert(module).second)
            return fail(error, "Invalid or duplicate module ID: " + module);
    }
    if (!manifest.game.empty() && !validPath(manifest.game)) return fail(error, "Invalid game document path");
    if (!manifest.audio.empty() && !validPath(manifest.audio)) return fail(error, "Invalid audio document path");
    if (manifest.levels.size() > 256) return fail(error, "At most 256 levels");
    std::set<std::string> levelPaths{asciiLower(manifest.startLevel)};
    for (const auto& level : manifest.levels)
        if (!validPath(level) || !levelPaths.insert(asciiLower(level)).second)
            return fail(error, "Invalid or duplicate level path (the start level is listed already): " + level);
    if (!manifest.levels.empty() && manifest.startLevel.empty()) return fail(error, "Levels need a startLevel");
    std::set<std::string> assetIds;
    std::set<std::string> assetPaths;
    for (const auto& asset : manifest.assets) {
        if (!validId(asset.id) || !assetIds.insert(asset.id).second)
            return fail(error, "Invalid or duplicate asset ID: " + asset.id);
        if (!validPath(asset.path) || !assetPaths.insert(asciiLower(asset.path)).second)
            return fail(error, "Invalid or duplicate asset path: " + asset.path);
        if (!asset.category.empty() && (!validId(asset.category) || asset.category.size() > 32))
            return fail(error, "Invalid category of asset " + asset.id + " (use a short lowercase ID)");
        if (asset.tags.size() > 12) return fail(error, "Asset " + asset.id + " has more than 12 tags");
        std::set<std::string> tags;
        for (const auto& tag : asset.tags)
            if (!validId(tag) || tag.size() > 32 || !tags.insert(tag).second)
                return fail(error, "Invalid or duplicate tag of asset " + asset.id + ": " + tag);
        if (asset.sound) {
            if (!isSoundPath(asset.path)) return fail(error, "Import settings only fit sound assets (.wav, .ogg, .sound.json): " + asset.id);
            if (!asset.sound->valid()) return fail(error, "Sound import of " + asset.id + ": gainDb must be -24 .. 12");
        }
    }
    if (manifest.meshes.size() > 512) return fail(error, "At most 512 meshes");
    std::set<std::string> meshIds;
    for (const auto& mesh : manifest.meshes) {
        if (!validId(mesh.id) || !meshIds.insert(mesh.id).second) return fail(error, "Invalid or duplicate mesh ID: " + mesh.id);
        if (!mesh.file.empty() && (!validPath(mesh.file) || !isMeshPath(mesh.file)))
            return fail(error, "Mesh " + mesh.id + ": file must be a .glb or .gltf path in the project");
        if (!mesh.valid()) return fail(error, "Mesh " + mesh.id + ": percent 1..100, scale 0.001..1000, yaw -360..360, stride 0..100, tint 0..4; animation needs a file");
    }
    return true;
}

bool decodeManifest(const std::string& json, Manifest& output, std::string& error) {
    error.clear();
    if (json.size() > maxManifestBytes) return fail(error, "Project manifest exceeds 1 MiB");
    Json root;
    if (!fuhglgraphics::io::parseJson(json, root, &error) || !uniqueObjectKeys(json, error)) return false;
    if (!root.isObject()) return fail(error, "Expected a project JSON object");
    const auto& version = root.at("formatVersion");
    if (!version.isNumber() || (version.asNumber() != 1 && version.asNumber() != Manifest::currentFormatVersion))
        return fail(error, "Unsupported project format version");
    const bool legacy = version.asNumber() == 1;
    for (const char* name : {"formatVersion", "projectId", "name", "engineVersion", "startLevel", "modules", "assets"})
        if (!root.contains(name)) return fail(error, "Missing or unknown project manifest fields");
    for (const auto& field : root.obj)
        if (field.first != "formatVersion" && field.first != "projectId" && field.first != "name" &&
            field.first != "engineVersion" && field.first != "startLevel" && field.first != "modules" &&
            field.first != "assets" && (legacy || (field.first != "game" && field.first != "audio" && field.first != "levels" && field.first != "meshes")))
            return fail(error, "Missing or unknown project manifest fields");
    if (!root.at("projectId").isString() || !root.at("name").isString() ||
        !root.at("engineVersion").isString() || !root.at("modules").isArray() ||
        !root.at("assets").isArray() ||
        (!root.at("startLevel").isNull() && !root.at("startLevel").isString()))
        return fail(error, "Unexpected project manifest field type");
    Manifest candidate; // formatVersion is already the current one: v1 is migrated
    candidate.projectId = root.at("projectId").str;
    candidate.name = root.at("name").str;
    candidate.engineVersion = root.at("engineVersion").str;
    candidate.startLevel = root.at("startLevel").asString();
    if (root.contains("game")) {
        if (!root.at("game").isString() || root.at("game").str.empty())
            return fail(error, "game must be the path of the game document");
        candidate.game = root.at("game").str;
    }
    if (root.contains("audio")) {
        if (!root.at("audio").isString() || root.at("audio").str.empty())
            return fail(error, "audio must be the path of the audio document");
        candidate.audio = root.at("audio").str;
    }
    if (root.contains("levels")) {
        if (!root.at("levels").isArray()) return fail(error, "levels must be a list of level paths");
        for (const auto& level : root.at("levels").arr) {
            if (!level.isString()) return fail(error, "levels must be a list of level paths");
            candidate.levels.push_back(level.str);
        }
    }
    if (root.contains("meshes")) {
        if (!root.at("meshes").isArray()) return fail(error, "meshes must be a list of mesh settings");
        for (const auto& value : root.at("meshes").arr) {
            if (!value.isObject() || !value.at("id").isString()) return fail(error, "Expected mesh settings with an id");
            MeshSettings mesh;
            for (const auto& field : value.obj) {
                const auto& v = field.second;
                if (field.first == "id") mesh.id = v.str;
                else if (field.first == "file" && v.isString() && !v.str.empty()) mesh.file = v.str;
                else if (field.first == "percent" && v.isNumber() && v.number >= 0 && v.number <= 100 && std::trunc(v.number) == v.number)
                    mesh.percent = int(v.number);
                else if (field.first == "scale" && v.isNumber()) mesh.scale = v.number;
                else if (field.first == "yaw" && v.isNumber()) mesh.yaw = v.number;
                else if (field.first == "animation" && v.isString() && !v.str.empty()) mesh.animation = v.str;
                else if (field.first == "stride" && v.isNumber()) mesh.stride = v.number;
                else if (field.first == "tint" && v.isArray() && v.size() == 3 && v[0].isNumber() && v[1].isNumber() && v[2].isNumber())
                    mesh.tint = {{v[0].number, v[1].number, v[2].number}};
                else if (field.first == "marks") {
                    std::vector<ModelMark> marks;
                    if (!decodeModelMarks(v, marks, error)) return false;
                    mesh.marks = std::move(marks);
                } else return fail(error, "Mesh settings take id, file, animation, percent, scale, yaw, stride, tint and marks");
            }
            candidate.meshes.push_back(std::move(mesh));
        }
    }
    if (root.at("startLevel").isString() && candidate.startLevel.empty())
        return fail(error, "Use null for an unset startLevel");
    for (const auto& module : root.at("modules").arr) {
        if (!module.isString()) return fail(error, "Expected a module ID string");
        candidate.modules.push_back(module.str);
    }
    for (const auto& asset : root.at("assets").arr) {
        if (!asset.isObject()) return fail(error, "Expected asset object with id and path strings");
        for (const auto& field : asset.obj)
            if (field.first != "id" && field.first != "path" &&
                (legacy || (field.first != "category" && field.first != "tags" && field.first != "sound")))
                return fail(error, "Expected asset object with id and path strings");
        if (!asset.at("id").isString() || !asset.at("path").isString() ||
            (asset.contains("category") && !asset.at("category").isString()) ||
            (asset.contains("tags") && !asset.at("tags").isArray()))
            return fail(error, "Expected asset object with id and path strings");
        AssetReference reference{asset.at("id").str, asset.at("path").str, {}, {}, {}};
        if (asset.contains("category")) reference.category = asset.at("category").str;
        if (asset.contains("tags"))
            for (const auto& tag : asset.at("tags").arr) {
                if (!tag.isString()) return fail(error, "Expected tag strings");
                reference.tags.push_back(tag.str);
            }
        if (asset.contains("sound")) {
            const auto& sound = asset.at("sound");
            if (!sound.isObject()) return fail(error, "Expected sound import settings as an object");
            SoundImport import;
            for (const auto& field : sound.obj) {
                if (field.first == "gainDb" && field.second.isNumber()) import.gainDb = field.second.number;
                else if (field.first == "normalize" && field.second.isBool()) import.normalize = field.second.asBool(false);
                else if (field.first == "mono" && field.second.isBool()) import.mono = field.second.asBool(false);
                else return fail(error, "Sound import takes gainDb (number), normalize and mono (booleans)");
            }
            reference.sound = import;
        }
        candidate.assets.push_back(std::move(reference));
    }
    if (!validateManifest(candidate, error)) return false;
    output = std::move(candidate);
    return true;
}

bool encodeManifest(const Manifest& manifest, std::string& output, std::string& error) {
    if (!validateManifest(manifest, error)) return false;
    Json root = objectValue();
    root.obj["formatVersion"].type = Json::Type::Number;
    root.obj["formatVersion"].number = manifest.formatVersion;
    root.obj["projectId"] = stringValue(manifest.projectId);
    root.obj["name"] = stringValue(manifest.name);
    root.obj["engineVersion"] = stringValue(manifest.engineVersion);
    root.obj["startLevel"] = manifest.startLevel.empty() ? Json{} : stringValue(manifest.startLevel);
    if (!manifest.game.empty()) root.obj["game"] = stringValue(manifest.game);
    if (!manifest.audio.empty()) root.obj["audio"] = stringValue(manifest.audio);
    if (!manifest.levels.empty()) {
        root.obj["levels"] = arrayValue();
        for (const auto& level : manifest.levels) root.obj["levels"].arr.push_back(stringValue(level));
    }
    root.obj["modules"] = arrayValue();
    for (const auto& module : manifest.modules)
        root.obj["modules"].arr.push_back(stringValue(module));
    root.obj["assets"] = arrayValue();
    for (const auto& asset : manifest.assets) {
        Json reference = objectValue();
        reference.obj["id"] = stringValue(asset.id);
        reference.obj["path"] = stringValue(asset.path);
        if (!asset.category.empty()) reference.obj["category"] = stringValue(asset.category);
        if (!asset.tags.empty()) {
            reference.obj["tags"] = arrayValue();
            for (const auto& tag : asset.tags) reference.obj["tags"].arr.push_back(stringValue(tag));
        }
        if (asset.sound) {
            Json sound = objectValue();
            sound.obj["gainDb"] = numberValue(asset.sound->gainDb);
            sound.obj["normalize"] = boolValue(asset.sound->normalize);
            sound.obj["mono"] = boolValue(asset.sound->mono);
            reference.obj["sound"] = std::move(sound);
        }
        root.obj["assets"].arr.push_back(std::move(reference));
    }
    if (!manifest.meshes.empty()) root.obj["meshes"] = arrayValue();
    for (const auto& mesh : manifest.meshes) {
        Json value = objectValue();
        value.obj["id"] = stringValue(mesh.id);
        if (!mesh.file.empty()) value.obj["file"] = stringValue(mesh.file);
        if (mesh.percent != 100) value.obj["percent"] = numberValue(mesh.percent);
        if (mesh.scale != 1.0) value.obj["scale"] = numberValue(mesh.scale);
        if (mesh.yaw != 0.0) value.obj["yaw"] = numberValue(mesh.yaw);
        if (!mesh.animation.empty()) value.obj["animation"] = stringValue(mesh.animation);
        if (mesh.stride != 0.0) value.obj["stride"] = numberValue(mesh.stride);
        if (mesh.tint != MeshSettings{}.tint) {
            value.obj["tint"] = arrayValue();
            for (double part : mesh.tint) value.obj["tint"].arr.push_back(numberValue(part));
        }
        if (mesh.marks) value.obj["marks"] = encodeModelMarks(*mesh.marks);
        root.obj["meshes"].arr.push_back(std::move(value));
    }
    auto encoded = fuhglgraphics::io::writeJson(root) + "\n";
    if (encoded.size() > maxManifestBytes) return fail(error, "Project manifest exceeds 1 MiB");
    output = std::move(encoded);
    return true;
}

std::string assetCategory(const AssetReference& asset) {
    if (!asset.category.empty()) return asset.category;
    const auto lower = asciiLower(asset.path);
    const auto ends = [&](const char* suffix) {
        const std::string tail = suffix;
        return lower.size() >= tail.size() && lower.compare(lower.size() - tail.size(), tail.size(), tail) == 0;
    };
    const auto starts = [&](const char* prefix) { return lower.rfind(prefix, 0) == 0; };
    if (ends(".wav") || ends(".ogg") || ends(".sound.json")) return "ton";
    if (ends(".vfx.json")) return "effekte";
    if (ends(".quest.json")) return "quests";
    if (starts("prefabs/game/")) return "physik";
    if (starts("prefabs/props/")) return "props";
    if (starts("prefabs/")) return "bausteine";
    if (ends(".png") || ends(".jpg") || ends(".jpeg")) return "bild";
    if (ends("_osm.json")) return "karte";
    return "sonstiges";
}

bool resolveProjectFile(const fs::path& projectRoot, const std::string& relativePath,
                        fs::path& output, std::string& error) {
    error.clear();
    if (!validPath(relativePath)) return fail(error, "Invalid project-relative path: " + relativePath);
    fs::path root;
    if (!canonicalRoot(projectRoot, root, error)) return false;
    std::error_code ec;
    auto file = fs::canonical(root / fs::u8path(relativePath), ec);
    if (ec) return fail(error, "Missing or inaccessible project file: " + relativePath);
    if (!isDescendant(root, file)) return fail(error, "Project path escapes root: " + relativePath);
    if (!fs::is_regular_file(file, ec) || ec)
        return fail(error, "Expected a regular project file: " + relativePath);
    output = std::move(file);
    return true;
}

bool validateReferences(const fs::path& projectRoot, const Manifest& manifest, std::string& error) {
    if (!validateManifest(manifest, error)) return false;
    fs::path root;
    if (!canonicalRoot(projectRoot, root, error)) return false;
    fs::path resolved;
    if (!manifest.startLevel.empty() &&
        !resolveProjectFile(root, manifest.startLevel, resolved, error)) return false;
    for (const auto& asset : manifest.assets)
        if (!resolveProjectFile(root, asset.path, resolved, error)) return false;
    for (const auto& level : manifest.levels)
        if (!resolveProjectFile(root, level, resolved, error)) return false;
    if (!manifest.game.empty() && !resolveProjectFile(root, manifest.game, resolved, error)) return false;
    if (!manifest.audio.empty() && !resolveProjectFile(root, manifest.audio, resolved, error)) return false;
    return true;
}

std::vector<std::string> playableLevels(const Manifest& manifest) {
    std::vector<std::string> out;
    if (!manifest.startLevel.empty()) out.push_back(manifest.startLevel);
    for (const auto& level : manifest.levels)
        if (std::find(out.begin(), out.end(), level) == out.end()) out.push_back(level);
    return out;
}

bool loadManifest(const fs::path& projectRoot, Manifest& output, std::string& error) {
    error.clear();
    fs::path target;
    if (!manifestTarget(projectRoot, target, error)) return false;
    std::ifstream input(target, std::ios::binary);
    if (!input) return fail(error, "Cannot open project.json");
    std::string json;
    char buffer[8192];
    while (input.read(buffer, sizeof buffer) || input.gcount() > 0) {
        json.append(buffer, static_cast<std::size_t>(input.gcount()));
        if (json.size() > maxManifestBytes) return fail(error, "Project manifest exceeds 1 MiB");
    }
    if (input.bad() || !input.eof()) return fail(error, "Cannot read project.json");
    return decodeManifest(json, output, error);
}

bool saveManifest(const fs::path& projectRoot, const Manifest& manifest, std::string& error) {
    std::string json;
    if (!encodeManifest(manifest, json, error)) return false;
    fs::path target;
    if (!manifestTarget(projectRoot, target, error)) return false;
    TemporaryDirectory temporary;
    if (!createTemporaryDirectory(target.parent_path(), temporary, error)) return false;
    const auto pending = temporary.path / "project.json";
    {
        std::ofstream output(pending, std::ios::binary | std::ios::trunc);
        if (!output) return fail(error, "Cannot open temporary project manifest");
        output.write(json.data(), static_cast<std::streamsize>(json.size()));
        output.close();
        if (!output) return fail(error, "Cannot write temporary project manifest");
    }
    std::error_code ec;
    fs::rename(pending, target, ec);
    if (ec) return fail(error, "Cannot replace project.json: " + ec.message());
    return true;
}


namespace detail {

bool readProjectDocument(const fs::path& root, const std::string& relativePath,
                         std::size_t limit, std::string& output, std::string& error) {
    fs::path file;
    if (!resolveProjectFile(root, relativePath, file, error)) return false;
    std::ifstream input(file, std::ios::binary);
    if (!input) return fail(error, "Cannot open project document: " + relativePath);
    std::string candidate;
    char buffer[8192];
    while (input.read(buffer, sizeof buffer) || input.gcount() > 0) {
        candidate.append(buffer, static_cast<std::size_t>(input.gcount()));
        if (candidate.size() > limit) return fail(error, "Project document exceeds byte limit: " + relativePath);
    }
    if (input.bad() || !input.eof()) return fail(error, "Cannot read project document: " + relativePath);
    output = std::move(candidate);
    return true;
}

namespace {
bool publishProjectDocument(const fs::path& projectRoot, const std::string& relativePath,
                            const std::string& text, bool replace, std::string& error) {
    if (!validPath(relativePath)) return fail(error, "Invalid project-relative path: " + relativePath);
    fs::path root;
    if (!canonicalRoot(projectRoot, root, error)) return false;
    const auto requested = root / fs::u8path(relativePath);
    std::error_code ec;
    const auto parent = fs::canonical(requested.parent_path(), ec);
    if (ec || !fs::is_directory(parent, ec) || ec || (parent != root && !isDescendant(root, parent)))
        return fail(error, "Project document parent missing or outside root: " + relativePath);
    const auto target = parent / requested.filename();
    const auto status = fs::symlink_status(target, ec);
    if (ec && ec != std::errc::no_such_file_or_directory)
        return fail(error, "Cannot inspect project document: " + relativePath);
    if (fs::exists(status) && (!replace || !fs::is_regular_file(status)))
        return fail(error, replace ? "Project document target must be a regular file, not a symbolic link"
                                   : "Project document already exists: " + relativePath);
    // Prevent an alias through a symlinked parent from targeting project.json
    // or another path. Read APIs allow internal links; writes are stricter.
    if (parent != requested.parent_path())
        return fail(error, "Project document write through linked parent is not allowed");
    TemporaryDirectory temporary;
    if (!createTemporaryDirectory(parent, temporary, error)) return false;
    const auto pending = temporary.path / "project.json";
    {
        std::ofstream output(pending, std::ios::binary | std::ios::trunc);
        if (!output) return fail(error, "Cannot open temporary project document");
        output.write(text.data(), static_cast<std::streamsize>(text.size()));
        output.close();
        if (!output) return fail(error, "Cannot write temporary project document");
    }
    ec.clear();
    // A hard link publishes a fully written file, atomically failing if any
    // entry was created at the target after our earlier existence check.
    // Atomic replacement remains the behavior of ordinary document saves.
    if (replace) fs::rename(pending, target, ec);
    else fs::create_hard_link(pending, target, ec);
    if (ec) return fail(error, std::string(replace ? "Cannot replace project document: " :
                                                      "Cannot create new project document: ") + ec.message());
    error.clear();
    return true;
}
} // namespace

bool writeProjectDocument(const fs::path& root, const std::string& relativePath,
                          const std::string& text, std::string& error) {
    return publishProjectDocument(root, relativePath, text, true, error);
}
bool createProjectDocument(const fs::path& root, const std::string& relativePath,
                           const std::string& text, std::string& error) {
    return publishProjectDocument(root, relativePath, text, false, error);
}

} // namespace detail

} // namespace fuhgame::project

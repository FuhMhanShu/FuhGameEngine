#include <fuhgame/project/manifest.hpp>
#include <fuhglgraphics/io/json.hpp>

#include <fstream>
#include <initializer_list>
#include <set>
#include <string_view>
#include <system_error>
#include <utility>

namespace fuhgame::project {
namespace {
using fuhglgraphics::io::Json;
namespace fs = std::filesystem;
constexpr std::size_t maxManifestBytes = 1024 * 1024;

bool fail(std::string& error, const std::string& message) {
    error = message;
    return false;
}

// Lowercase ASCII identifiers deliberately avoid platform-dependent case folding.
bool validId(std::string_view value) {
    if (value.empty() || value.size() > 128) return false;
    for (const char c : value) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
              c == '-' || c == '_' || c == '.')) return false;
    }
    return value != "." && value != "..";
}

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

bool validText(const std::string& value, std::size_t limit) {
    if (value.empty() || value.size() > limit) return false;
    bool visible = false;
    for (std::size_t index = 0; index < value.size();) {
        const auto first = static_cast<unsigned char>(value[index++]);
        if (first < 32 || first == 127) return false;
        if (first != ' ') visible = true;
        if (first < 128) continue;
        // Reject malformed UTF-8, overlong encodings, surrogates and
        // values outside the Unicode scalar range.
        int continuationCount = 0;
        unsigned char lower = 0x80, upper = 0xbf;
        if (first >= 0xc2 && first <= 0xdf) continuationCount = 1;
        else if (first >= 0xe0 && first <= 0xef) {
            continuationCount = 2;
            if (first == 0xe0) lower = 0xa0;
            if (first == 0xed) upper = 0x9f;
        } else if (first >= 0xf0 && first <= 0xf4) {
            continuationCount = 3;
            if (first == 0xf0) lower = 0x90;
            if (first == 0xf4) upper = 0x8f;
        } else return false;
        for (int count = 0; count < continuationCount; ++count) {
            if (index == value.size()) return false;
            const auto next = static_cast<unsigned char>(value[index++]);
            if (next < lower || next > upper) return false;
            lower = 0x80;
            upper = 0xbf;
        }
    }
    return visible;
}

Json stringValue(const std::string& value) {
    Json result;
    result.type = Json::Type::String;
    result.str = value;
    return result;
}

Json objectValue() { Json result; result.type = Json::Type::Object; return result; }
Json arrayValue() { Json result; result.type = Json::Type::Array; return result; }

bool exactFields(const Json& value, std::initializer_list<const char*> fields) {
    if (!value.isObject() || value.size() != fields.size()) return false;
    for (const auto* field : fields) if (!value.contains(field)) return false;
    return true;
}

// The upstream JSON parser accepts duplicate object keys (last value wins).
// On already parsed, syntactically valid JSON, examine only quoted member
// names and object boundaries. Decode escapes with the same parser so e.g.
// "name" and "\u006eame" cannot silently overwrite one another.
bool uniqueObjectKeys(const std::string& json, std::string& error) {
    std::vector<std::set<std::string>> objects;
    for (std::size_t index = 0; index < json.size(); ++index) {
        if (json[index] == '{') objects.emplace_back();
        else if (json[index] == '}') objects.pop_back();
        else if (json[index] == '"') {
            const auto begin = index++;
            while (index < json.size() && json[index] != '"') {
                if (json[index] == '\\') ++index;
                ++index;
            }
            auto next = index + 1;
            while (next < json.size() && (json[next] == ' ' || json[next] == '\t' ||
                   json[next] == '\r' || json[next] == '\n')) ++next;
            if (next < json.size() && json[next] == ':') {
                Json key;
                if (objects.empty() ||
                    !fuhglgraphics::io::parseJson(json.substr(begin, index - begin + 1), key, &error))
                    return fail(error, "Invalid project JSON member name");
                if (!objects.back().insert(key.str).second)
                    return fail(error, "Duplicate project JSON member: " + key.str);
            }
        }
    }
    return true;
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
    std::set<std::string> assetIds;
    std::set<std::string> assetPaths;
    for (const auto& asset : manifest.assets) {
        if (!validId(asset.id) || !assetIds.insert(asset.id).second)
            return fail(error, "Invalid or duplicate asset ID: " + asset.id);
        if (!validPath(asset.path) || !assetPaths.insert(asciiLower(asset.path)).second)
            return fail(error, "Invalid or duplicate asset path: " + asset.path);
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
    if (!version.isNumber() || version.asNumber() != Manifest::currentFormatVersion)
        return fail(error, "Unsupported project format version");
    if (!exactFields(root, {"formatVersion", "projectId", "name", "engineVersion",
                            "startLevel", "modules", "assets"}))
        return fail(error, "Missing or unknown project manifest fields");
    if (!root.at("projectId").isString() || !root.at("name").isString() ||
        !root.at("engineVersion").isString() || !root.at("modules").isArray() ||
        !root.at("assets").isArray() ||
        (!root.at("startLevel").isNull() && !root.at("startLevel").isString()))
        return fail(error, "Unexpected project manifest field type");
    Manifest candidate;
    candidate.projectId = root.at("projectId").str;
    candidate.name = root.at("name").str;
    candidate.engineVersion = root.at("engineVersion").str;
    candidate.startLevel = root.at("startLevel").asString();
    if (root.at("startLevel").isString() && candidate.startLevel.empty())
        return fail(error, "Use null for an unset startLevel");
    for (const auto& module : root.at("modules").arr) {
        if (!module.isString()) return fail(error, "Expected a module ID string");
        candidate.modules.push_back(module.str);
    }
    for (const auto& asset : root.at("assets").arr) {
        if (!exactFields(asset, {"id", "path"}) || !asset.at("id").isString() ||
            !asset.at("path").isString())
            return fail(error, "Expected asset object with id and path strings");
        candidate.assets.push_back({asset.at("id").str, asset.at("path").str});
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
    root.obj["modules"] = arrayValue();
    for (const auto& module : manifest.modules)
        root.obj["modules"].arr.push_back(stringValue(module));
    root.obj["assets"] = arrayValue();
    for (const auto& asset : manifest.assets) {
        Json reference = objectValue();
        reference.obj["id"] = stringValue(asset.id);
        reference.obj["path"] = stringValue(asset.path);
        root.obj["assets"].arr.push_back(std::move(reference));
    }
    auto encoded = fuhglgraphics::io::writeJson(root) + "\n";
    if (encoded.size() > maxManifestBytes) return fail(error, "Project manifest exceeds 1 MiB");
    output = std::move(encoded);
    return true;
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
    return true;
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

} // namespace fuhgame::project

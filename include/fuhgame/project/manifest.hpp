#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace fuhgame::project {

/// A stable asset identifier and a project-relative portable file reference.
/// `category` and `tags` (v2) are optional editor metadata for finding assets:
/// stable lowercase IDs, at most 12 unique tags. An empty category means
/// "derive it from the path" (see assetCategory).
struct AssetReference {
    std::string id;
    std::string path;
    std::string category;
    std::vector<std::string> tags;
};

/// The category shown for an asset: the explicit one, else by file kind:
/// "ton" (.wav, .ogg, .sound.json), "physik" (prefabs/game/), "props"
/// (prefabs/props/), "bausteine" (other prefabs), "bild" (.png/.jpg),
/// "karte" (.json beside a world) or "sonstiges".
std::string assetCategory(const AssetReference& asset);

/// Shared editor/player project metadata. IDs are persistent strings, never ECS
/// handles. An empty startLevel represents a new project without a level.
/// Module IDs are data only; loading a manifest never loads executable code.
struct Manifest {
    static constexpr int currentFormatVersion = 2; ///< v1 projects load and migrate; saving writes v2
    int formatVersion = currentFormatVersion;
    std::string projectId;
    std::string name;
    std::string engineVersion;
    std::string startLevel;
    std::vector<std::string> modules;
    std::vector<AssetReference> assets;
};

/// Validate the v2 schema, including portable paths and unique IDs. Does not
/// touch the filesystem. On success error is empty.
bool validateManifest(const Manifest& manifest, std::string& error);

/// Decode/encode JSON. A failure leaves the output unchanged, including on an
/// unsupported format version. Unknown fields are rejected, not discarded. A v1 manifest is accepted
/// and migrated in memory (formatVersion becomes 2, no categories or tags).
bool decodeManifest(const std::string& json, Manifest& output, std::string& error);
bool encodeManifest(const Manifest& manifest, std::string& output, std::string& error);

/// Resolve an existing regular file below the canonical project root. Rejects
/// absolute paths, traversal, platform-specific paths and links escaping root.
/// Not a sandbox against concurrent changes by another process.
bool resolveProjectFile(const std::filesystem::path& projectRoot,
                        const std::string& relativePath,
                        std::filesystem::path& output, std::string& error);

/// Check the referenced start level and assets separately from schema loading.
/// This lets the editor open a valid project with missing assets and diagnose
/// them rather than losing the project. Module availability is a later concern.
bool validateReferences(const std::filesystem::path& projectRoot,
                        const Manifest& manifest, std::string& error);

/// Read/write project.json in an existing project directory. Save validates
/// before writing and replaces the file only after a successful temporary
/// write. A symbolic-link manifest is rejected. No asset files are modified.
bool loadManifest(const std::filesystem::path& projectRoot, Manifest& output, std::string& error);
bool saveManifest(const std::filesystem::path& projectRoot, const Manifest& manifest, std::string& error);

} // namespace fuhgame::project

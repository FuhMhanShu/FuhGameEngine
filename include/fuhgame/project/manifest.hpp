#pragma once

#include <fuhgame/project/model_mark.hpp>

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace fuhgame::project {

/// Import settings of a sound asset (AUD-7), applied after decoding every time the sound loads, also on a
/// hot reload. Order: mono, normalize, gain. Only sound files (.wav, .ogg, .sound.json) may carry them.
struct SoundImport {
    static constexpr double minGainDb = -24.0, maxGainDb = 12.0;
    double gainDb = 0.0;      ///< louder or softer, -24..+12 dB
    bool normalize = false;   ///< scale the loudest peak to 0.9 before the gain
    bool mono = false;        ///< mix all channels down to one (smaller, and 3D sources are mono anyway)
    bool valid() const noexcept;
    bool isDefault() const noexcept { return gainDb == 0.0 && !normalize && !mono; }
    bool operator==(const SoundImport& other) const noexcept {
        return gainDb == other.gainDb && normalize == other.normalize && mono == other.mono;
    }
};
/// True for the paths of sound assets: .wav, .ogg and .sound.json (any case).
bool isSoundPath(const std::string& path);

/// A stable asset identifier and a project-relative portable file reference.
/// `category` and `tags` (v2) are optional editor metadata for finding assets:
/// stable lowercase IDs, at most 12 unique tags. An empty category means
/// "derive it from the path" (see assetCategory).
struct AssetReference {
    std::string id;
    std::string path;
    std::string category;
    std::vector<std::string> tags;
    std::optional<SoundImport> sound; ///< import settings of a sound asset; absent = as decoded
};

/// Changes to one mesh of the project (see mesh_library.hpp). Without `file` it
/// belongs to a linked game module; with `file` (.glb or .gltf) it is imported,
/// replacing a module mesh of the same ID.
struct MeshSettings {
    static constexpr int minPercent = 1;
    static constexpr double minScale = 0.001, maxScale = 1000.0, maxTint = 4.0, maxStride = 100.0;
    std::string id;
    std::string file;
    int percent = 100;   ///< share of triangles kept
    double scale = 1.0;
    double yaw = 0.0;    ///< degrees about +Y, -360..360
    std::array<double, 3> tint{{1.0, 1.0, 1.0}}; ///< multiplies the colours, 0..maxTint
    std::string animation;  ///< clip of `file`: empty = the first, "none" = stand still
    double stride = 0.0;    ///< metres walked per cycle, 0 = automatic
    std::optional<std::vector<ModelMark>> marks; ///< instead of the marks of the module; absent = keep them
    bool unchanged() const { return !marks && stride == 0.0 && percent == 100 && scale == 1.0 && yaw == 0.0 && tint == std::array<double, 3>{{1.0, 1.0, 1.0}}; }
    bool valid() const noexcept;
};
/// True for .glb and .gltf (any case).
bool isMeshPath(const std::string& path);

/// The category shown for an asset: the explicit one, else by file kind:
/// "ton" (.wav, .ogg, .sound.json), "effekte" (.vfx.json), "quests" (.quest.json), "physik" (prefabs/game/), "props"
/// (prefabs/props/), "bausteine" (other prefabs), "bild" (.png/.jpg),
/// "karte" (.json beside a world) or "sonstiges".
std::string assetCategory(const AssetReference& asset);

/// Shared editor/player project metadata. IDs are persistent strings, never ECS
/// handles. An empty startLevel represents a new project without a level.
/// Module IDs are data only; loading a manifest never loads executable code.
/// The native.* namespace opts into explicitly linked modules of a host.
struct Manifest {
    static constexpr int currentFormatVersion = 2; ///< v1 projects load and migrate; saving writes v2
    int formatVersion = currentFormatVersion;
    std::string projectId;
    std::string name;
    std::string engineVersion;
    std::string startLevel;
    std::vector<std::string> modules;
    std::vector<AssetReference> assets;
    /// Optional (v2): the game document (game.json: game-wide values, items and
    /// rules that last across levels) and further playable levels beside the
    /// start level, as project-relative paths. Absent fields stay absent.
    std::string game;
    std::vector<std::string> levels;
    /// Optional (v2): the audio document (audio.json: sounds and music), see audio_definition.hpp.
    std::string audio;
    /// Optional (v2): imported meshes and changes to module meshes, unique by ID, at most 512.
    std::vector<MeshSettings> meshes;
};

/// startLevel followed by `levels` (each once): every level a game can load.
std::vector<std::string> playableLevels(const Manifest& manifest);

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
/// them rather than losing the project. Native module availability is checked
/// separately by NativeModuleCatalog, not by this document/asset validator.
bool validateReferences(const std::filesystem::path& projectRoot,
                        const Manifest& manifest, std::string& error);

/// Read/write project.json in an existing project directory. Save validates
/// before writing and replaces the file only after a successful temporary
/// write. A symbolic-link manifest is rejected. No asset files are modified.
bool loadManifest(const std::filesystem::path& projectRoot, Manifest& output, std::string& error);
bool saveManifest(const std::filesystem::path& projectRoot, const Manifest& manifest, std::string& error);

} // namespace fuhgame::project

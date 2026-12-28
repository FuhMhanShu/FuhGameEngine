#pragma once

/// @file mesh_library.hpp
/// @brief The meshes of a project: models built by the linked native modules
/// and imported glTF files, plus the changes the editor stores for them in the
/// manifest (`meshes`). Editor, play run and player share this one path.

#include <fuhgame/project/model_mesh.hpp>
#include <fuhgame/project/native_modules.hpp>
#include <fuhgame/project/period_prop.hpp>

#include <filesystem>
#include <map>
#include <mutex>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace fuhgame::project {

/// What the importer could not take over (for a message to the user).
struct MeshImportNotes {
    std::vector<std::string> animations; ///< names of all clips in the file
    std::string animation;      ///< the imported clip, empty when the mesh stands still
    bool tooManyBones = false;  ///< more than 256 joints: that part does not move
    bool tooLargeToAnimate = false; ///< see maxImportFrameVertices
    std::size_t textures = 0;   ///< baked into vertex colours
    std::size_t undecodedTextures = 0; ///< unsupported picture format, only the base colour is used
};

/// Read a .glb or .gltf file into one mesh: node transforms applied,
/// base colours (factor and texture) baked into vertex colours, moved so that
/// it stands centred on y = 0, and turned to face -Z. At most maxImportTriangles. Pure CPU.
constexpr std::size_t maxImportTriangles = 2000000;
///
/// Skeletal and node animations become 12..24 frames (fewer beyond maxImportFrameVertices).
/// `animation` names the clip; empty or unknown = the first one, noAnimation = rest pose.
/// A walk cycle that moves forward is put in place, its way becomes the stride.
/// Morph targets are not supported.
constexpr std::size_t maxImportFrameVertices = 4000000; ///< vertices of all frames together
constexpr const char* noAnimation = "none";
bool importGltfModel(const std::filesystem::path& file, const std::string& animation, ModelMesh& output, std::string& error,
                     MeshImportNotes* notes = nullptr);
/// The rest pose only.
bool importGltfMesh(const std::filesystem::path& file, fuhgl::render::MeshData& output, std::string& error,
                    MeshImportNotes* notes = nullptr);

/// Apply percent, scale, yaw and tint of `settings` to every frame and the `surface` part.
void applyMeshSettings(const MeshSettings& settings, ModelMesh& model);

/// One frame together with the textured `surface` part, whose texture is replaced by its average
/// colour. For viewers without textures, such as the editor.
fuhgl::render::MeshData wholeFrame(const ModelMesh& model, std::size_t frame = 0);

/// Loads and caches meshes. One instance per editor session, play run or player.
class MeshLibrary {
public:
    explicit MeshLibrary(NativeModuleCatalog modules = {}) : modules_(std::move(modules)) {}

    struct Entry {
        MeshSettings settings;              ///< id only when nothing was changed
        bool fromModule = false;            ///< a native module builds a mesh of this name
        std::shared_ptr<const ModelMesh> source; ///< unchanged mesh; null on a problem
        std::string problem;                ///< e.g. a missing file
        MeshImportNotes notes;              ///< for meshes with a file: its clips
    };
    /// Module meshes in module order, then imported ones in manifest order.
    bool list(const std::filesystem::path& root, const Manifest& manifest, std::vector<Entry>& output, std::string& error);
    /// The mesh as the game shows it, with all changes. Null and `error` when it is unknown or unreadable.
    std::shared_ptr<const ModelMesh> find(const std::filesystem::path& root, const Manifest& manifest,
                                          const std::string& id, std::string& error);
    /// Apply the project's changes to a model a module created at run time (same name = same mesh).
    bool apply(const std::filesystem::path& root, const Manifest& manifest, ModelMesh& model, std::string& error);

private:
    /// find() and apply() may be called from two threads.
    struct Guard { std::recursive_mutex mutex; Guard() = default; Guard(const Guard&) {} Guard& operator=(const Guard&) { return *this; } } guard_;
    bool loadModules(const Manifest& manifest, std::string& error);
    std::shared_ptr<const ModelMesh> import(const std::filesystem::path& root, const MeshSettings& settings, std::string& error,
                                            MeshImportNotes* notes = nullptr);

    NativeModuleCatalog modules_;
    std::vector<std::string> loadedFor_; ///< module selection of `moduleMeshes_`
    bool modulesLoaded_ = false;
    std::vector<std::shared_ptr<const ModelMesh>> moduleMeshes_;
    struct Imported { std::filesystem::file_time_type time; std::uintmax_t size = 0; MeshImportNotes notes; std::shared_ptr<const ModelMesh> mesh; };
    std::map<std::string, Imported> imported_;                              ///< by canonical path and clip
    std::map<std::string, std::pair<std::string, std::shared_ptr<const ModelMesh>>> changed_; ///< id -> (key, mesh)
};

/// ECS value of the "mesh.model" v1 component: draws a mesh of the library.
struct MeshModel {
    std::string mesh; ///< ID in the mesh library
};
/// Register "mesh.model" (field mesh). Called by registerGameComponents().
bool registerMeshModel(ComponentSchemas& schemas, std::string& error);

/// Append every "mesh.model" of a materialized level to `output`; they are drawn
/// and block as boxes like period props. A mesh that cannot be loaded is left
/// out and named in `warnings`, so a project with a missing file still opens.
bool bakeLevelMeshes(MeshLibrary& library, const std::filesystem::path& root, const Manifest& manifest,
                     const entity::Registry& registry, const LevelInstance& level,
                     std::vector<PlacedPeriodProp>& output, std::vector<std::string>& warnings, std::string& error);

} // namespace fuhgame::project

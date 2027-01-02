#pragma once

#include <fuhgame/project/effect_definition.hpp>
#include <fuhglgraphics/assets/asset_database.hpp>
#include <fuhglgraphics/assets/gltf_pack.hpp>

#include <fuhgl/render/mesh.hpp>

#include <map>
#include <optional>
#include <memory>
#include <string>
#include <vector>

namespace fuhgame::project {

/// Shared source-type filter for the read-only import catalog and authored
/// reference selection. This checks only the registered source extension,
/// not file existence, cache freshness or decoded content.
bool isImportedEffectReferenceCompatible(EffectLayerKind kind,
                                         const AssetReference& reference);

/// Bounded, immutable material data decoded by the existing Graphics reader.
/// Geometry and material arrays use the same primitive order. -1 selects
/// the default material; images retain the imported top-down RGBA8 bytes.
/// This snapshot owns CPU data only, not GPU objects or animation clips.
struct ImportedEffectMeshMaterials {
    std::vector<fuhglgraphics::assets::PackedImage> images;
    std::vector<fuhglgraphics::assets::PackedMaterial> materials;
    std::vector<int> primitiveMaterials;
    std::size_t decodedBytes = 0;
    static constexpr std::size_t maxMaterials = 64;
    static constexpr std::size_t maxImages = 32;
    static constexpr int maxImageExtent = 1024;
    static constexpr std::size_t maxNameBytes = 256;
};

/// Validated static triangle geometry and optional materials, owned by a
/// catalog snapshot. Skinning and animation are not retained.
struct ImportedEffectMesh {
    std::vector<fuhgl::render::MeshData> primitives;
    std::size_t geometryBytes = 0;
    std::optional<ImportedEffectMeshMaterials> materials;
    static constexpr std::size_t maxPackedBytes = 2 * 1024 * 1024;
    static constexpr std::size_t maxPrimitives = 64;
    static constexpr std::size_t maxVertices = 65536;
    static constexpr std::size_t maxIndices = 196608;
};

/// Extent of a verified Graphics FGGT RGBA8 pack. Pixels remain in the
/// immutable asset's original bytes; no duplicate CPU image or GL object.
struct ImportedEffectTexture {
    int width = 0;
    int height = 0;
    static constexpr int maxExtent = 2048;
    static constexpr std::size_t maxPackedBytes =
        16 + std::size_t(maxExtent) * maxExtent * 4;
};

/// Derived bytes and stable Graphics ID of a referenced source. No GL/audio
/// resources or file handles are created; audio adapters must still validate
/// their respective decoded formats.
struct ImportedEffectAsset {
    fuhglgraphics::assets::AssetRecord record;
    std::vector<unsigned char> bytes;
    std::optional<ImportedEffectMesh> mesh;
    std::optional<ImportedEffectTexture> texture;
};
/// Decode once at catalog load, using Graphics' existing bounded mesh-pack
/// reader. Only finite, bounded triangle geometry and materials are accepted. Failure leaves
/// output unchanged. No importer, GPU access or file writes.
bool decodeImportedEffectMesh(const ImportedEffectAsset& asset, ImportedEffectMesh& output,
                              std::string& error);

/// Validate a bounded top-down RGBA8 pack using Graphics' existing reader.
/// Failure leaves the previous extent unchanged.
bool validateImportedEffectTexture(const ImportedEffectAsset& asset, ImportedEffectTexture& output,
                                   std::string& error);

using ImportedEffectAssets = std::map<std::string, ImportedEffectAsset, std::less<>>;

/// A read-only catalog snapshot. Assets are deduplicated by manifest ID;
/// multiple layers and effect instances may borrow the same immutable bytes.
struct ImportedEffectCatalog {
    std::map<std::string, EffectDefinition, std::less<>> recipes;
    ImportedEffectAssets assets;
    static constexpr std::uintmax_t maxAssetBytes = 64 * 1024 * 1024;
    static constexpr std::uintmax_t maxCatalogBytes = 128 * 1024 * 1024;
    static constexpr std::size_t maxDecodedMeshBytes = 16 * 1024 * 1024;
    static constexpr std::size_t maxDecodedMaterialBytes = 8 * 1024 * 1024;
};

/// Resolve the registered effects using an already opened, scanned/imported
/// Graphics AssetDatabase for this root. Checks source paths, freshness,
/// unique stable IDs, typed layer references and bounded derived bytes.
/// Failure leaves output unchanged. No scan, importer or file write occurs.
/// The database must not be changed concurrently. The cache is disposable
/// trusted local derived data, not an authenticity/security boundary.
bool loadImportedEffectCatalog(const std::filesystem::path& root, const Manifest& manifest,
                               const fuhglgraphics::assets::AssetDatabase& database,
                               ImportedEffectCatalog& output, std::string& error);

/// Opt-in to an existing project cache/assetdb.json and cache/derived.
/// Never creates a missing cache, scans a project or writes source sidecars.
/// A stale/missing cache is an explicit error, not a silent fallback.
bool loadImportedEffectCatalog(const std::filesystem::path& root, const Manifest& manifest,
                               ImportedEffectCatalog& output, std::string& error);

/// Resolve only the references of a validated in-memory draft from the same
/// existing read-only cache. No derived recipe is needed (the draft may be
/// unsaved); all source/dependency/type and byte limits still apply.
bool loadImportedEffectAssets(const std::filesystem::path& root, const Manifest& manifest,
                              const EffectDefinition& definition, ImportedEffectAssets& output,
                              std::string& error);

/// The normal way of a game: decode the pictures (PNG, JPEG) and models
/// (glTF, GLB) of all recipes straight from the project files, without a cache
/// and without writing anything. Same formats, limits and budgets as above.
/// An asset that cannot be used is left out and named in `notes`; its layer
/// then shows no picture (particles, bands) or nothing (meshes, decals), the
/// game goes on. Sounds stay with the audio side. False only for a broken recipe.
bool loadSourceEffectCatalog(const std::filesystem::path& root, const Manifest& manifest, ImportedEffectCatalog& output,
                             std::vector<std::string>& notes, std::string& error);
/// The same for one recipe that may be unsaved.
bool loadSourceEffectAssets(const std::filesystem::path& root, const Manifest& manifest, const EffectDefinition& definition,
                            ImportedEffectAssets& output, std::vector<std::string>& notes, std::string& error);
/// Check one picture or model file of the project the way an effect of `kind` reads it.
bool checkSourceEffectAsset(const std::filesystem::path& root, const AssetReference& reference, EffectLayerKind kind, std::string& error);

} // namespace fuhgame::project

#include <fuhgame/project/effect_assets.hpp>
#include "document_files.hpp"
#include <fuhglgraphics/assets/mesh_pack.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <set>
#include <utility>

namespace fuhgame::project {
bool isImportedEffectReferenceCompatible(EffectLayerKind kind, const AssetReference& reference) {
    const auto type = fuhglgraphics::assets::assetTypeFromPath(reference.path);
    switch (kind) {
        case EffectLayerKind::Particles:
        case EffectLayerKind::Trail:
        case EffectLayerKind::Decal: return type == fuhglgraphics::assets::AssetType::Texture;
        case EffectLayerKind::Mesh: return type == fuhglgraphics::assets::AssetType::Gltf;
        case EffectLayerKind::Sound: return isSoundPath(reference.path);
        case EffectLayerKind::Light: return false;
    }
    return false;
}

namespace {
namespace fs = std::filesystem;
namespace assets = fuhglgraphics::assets;

bool fail(std::string& error, const std::string& message) {
    error = message; return false;
}


/// A short-lived read-only adapter, not a second asset database. Snapshot the
/// existing index once so a duplicated stable ID cannot alias other records.
class CatalogReader {
public:
    CatalogReader(const fs::path& root, const assets::AssetDatabase& database)
        : root_(root), database_(database) {
        for (auto record : database.records()) {
            ++idCounts_[record.id];
            const auto path = record.path;
            records_.emplace(path, std::move(record));
        }
    }

    bool read(const std::string& path, std::uintmax_t limit, ImportedEffectAsset& output,
              std::string& error) {
        const auto found = records_.find(path);
        if (found == records_.end()) return fail(error, "Not indexed: " + path);
        const auto& record = found->second;
        assets::AssetRecord byId;
        if (!record.id.valid() || idCounts_.at(record.id) != 1 ||
            !database_.find(record.id, byId) || byId.path != path)
            return fail(error, "Ambiguous database asset ID: " + path);
        if (!record.error.empty()) return fail(error, "Import failed: " + path + ": " + record.error);
        if (!record.derivedKey) return fail(error, "Not imported: " + path);
        if (!fresh(path, error)) return false;
        for (const auto& dependency : record.dependencies)
            if (!fresh(dependency, error)) return false;

        const auto derived = fs::u8path(database_.derivedPath(record.derivedKey));
        std::error_code ec;
        // A prebuilt cache is optional and disposable. Refuse symlink
        // redirection and oversized/absent cache entries before loading.
        if (fs::is_symlink(fs::symlink_status(derived, ec)) || ec ||
            !fs::is_regular_file(derived, ec) || ec)
            return fail(error, "Missing or redirected derived file: " + path);
        const auto bytes = fs::file_size(derived, ec);
        if (ec || bytes > limit || bytes > ImportedEffectCatalog::maxCatalogBytes - loadedBytes_)
            return fail(error, "Imported effect asset exceeds byte budget: " + path);
        ImportedEffectAsset candidate;
        candidate.record = record;
        if (!database_.load(record.id, candidate.bytes) || candidate.bytes.size() != bytes)
            return fail(error, "Cannot read derived data: " + path);
        loadedBytes_ += bytes;
        output = std::move(candidate);
        return true;
    }

private:
    bool fresh(const std::string& path, std::string& error) {
        if (checked_.count(path)) return true;
        fs::path resolved;
        if (!resolveProjectFile(root_, path, resolved, error)) return false;
        const auto found = records_.find(path);
        if (found == records_.end()) return fail(error, "Dependency not indexed: " + path);
        std::error_code ec;
        const auto bytes = fs::file_size(resolved, ec);
        if (ec || bytes > ImportedEffectCatalog::maxAssetBytes ||
            bytes > ImportedEffectCatalog::maxCatalogBytes - checkedBytes_)
            return fail(error, "Effect source exceeds byte budget: " + path);
        if (bytes != found->second.size) return fail(error, "Stale import: " + path);
        // Graphics' pinned AssetDatabase uses this FNV-1a variant. Hashing
        // the actual source detects edits even with unchanged size/mtime.
        // This is freshness detection, not a cryptographic signature.
        std::uint64_t hash = 1469598103934665603ull, count = 0;
        std::ifstream stream(resolved, std::ios::binary);
        std::array<char, 8192> block{};
        while (stream.read(block.data(), block.size()) || stream.gcount()) {
            const auto amount = static_cast<std::size_t>(stream.gcount());
            count += amount;
            if (count > bytes) return fail(error, "Source changed while reading: " + path);
            for (std::size_t i = 0; i < amount; ++i) {
                hash ^= static_cast<unsigned char>(block[i]);
                hash *= 1099511628211ull;
            }
        }
        if (!stream.eof() || stream.bad() || count != bytes || hash != found->second.contentHash)
            return fail(error, "Stale or unreadable import: " + path);
        checkedBytes_ += bytes;
        checked_.insert(path);
        return true;
    }

    const fs::path& root_;
    const assets::AssetDatabase& database_;
    std::map<std::string, assets::AssetRecord> records_;
    std::map<assets::AssetId, std::size_t> idCounts_;
    std::set<std::string> checked_;
    std::uintmax_t loadedBytes_ = 0, checkedBytes_ = 0;
};
bool readReferences(CatalogReader& reader, const Manifest& manifest, const EffectDefinition& definition,
                    ImportedEffectAssets& output, std::size_t& decodedMeshBytes,
                    std::size_t& decodedMaterialBytes, std::string& error) {
    for (const auto& layer : definition.layers) {
        if (layer.assetId.empty()) continue;
        const auto dependency = std::find_if(manifest.assets.begin(), manifest.assets.end(),
            [&](const auto& asset) { return asset.id == layer.assetId; });
        if (dependency == manifest.assets.end() || !isImportedEffectReferenceCompatible(layer.kind, *dependency))
            return fail(error, "Effect layer " + layer.id +
                               ": incompatible imported asset " + layer.assetId);
        if (output.count(layer.assetId)) continue;
        ImportedEffectAsset asset;
        const bool isMesh = layer.kind == EffectLayerKind::Mesh;
        const bool isTexture = assets::assetTypeFromPath(dependency->path) == assets::AssetType::Texture;
        const auto byteLimit = isMesh ? ImportedEffectMesh::maxPackedBytes :
            (isTexture ? ImportedEffectTexture::maxPackedBytes : ImportedEffectCatalog::maxAssetBytes);
        if (!reader.read(dependency->path, byteLimit, asset, error))
            return false;
        if (isMesh) {
            ImportedEffectMesh mesh;
            if (!decodeImportedEffectMesh(asset, mesh, error))
                return fail(error, dependency->path + ": " + error);
            if (mesh.geometryBytes > ImportedEffectCatalog::maxDecodedMeshBytes - decodedMeshBytes)
                return fail(error, "Effect catalog exceeds decoded mesh byte budget");
            const auto materialBytes = mesh.materials ? mesh.materials->decodedBytes : 0;
            if (materialBytes > ImportedEffectCatalog::maxDecodedMaterialBytes - decodedMaterialBytes)
                return fail(error, "Effect catalog exceeds decoded material byte budget");
            decodedMeshBytes += mesh.geometryBytes;
            decodedMaterialBytes += materialBytes;
            asset.mesh = std::move(mesh);
        } else if (isTexture) {
            ImportedEffectTexture texture;
            if (!validateImportedEffectTexture(asset, texture, error))
                return fail(error, dependency->path + ": " + error);
            asset.texture = texture;
        }
        output.emplace(layer.assetId, std::move(asset));
    }
    return true;
}
// Mesh-pack v1 contains three u32 header fields per pack and primitive.
// The mesh reader deliberately ignores trailing bytes; require any actual
// tail to be exactly the FGGX trailer, not arbitrary padding or a second pack.
bool decodeMeshMaterials(const ImportedEffectAsset& asset, ImportedEffectMesh& mesh,
                         std::string& error) {
    const auto geometryEnd = 3 * sizeof(std::uint32_t) * (1 + mesh.primitives.size()) +
                             mesh.geometryBytes;
    if (asset.bytes.size() == geometryEnd) return true; // legacy geometry-only pack
    if (asset.bytes.size() < geometryEnd || asset.bytes.size() - geometryEnd < 8)
        return fail(error, "Invalid effect mesh extras length");
    std::uint32_t payloadSize = 0;
    std::memcpy(&payloadSize, asset.bytes.data() + asset.bytes.size() - 8, sizeof(payloadSize));
    if (payloadSize != asset.bytes.size() - geometryEnd - 8)
        return fail(error, "Effect mesh extras do not immediately follow geometry");
    assets::GltfExtras extras;
    if (!assets::readGltfExtras(asset.bytes, extras, &error)) return false;
    using Materials = ImportedEffectMeshMaterials;
    if (extras.materials.size() > Materials::maxMaterials ||
        extras.images.size() > Materials::maxImages ||
        extras.primitiveMaterials.size() != mesh.primitives.size())
        return fail(error, "Effect mesh material counts or primitive mapping outside budget");
    const auto inRange = [](float value, float maximum) {
        return std::isfinite(value) && value >= 0.f && value <= maximum;
    };
    Materials candidate;
    // Count retained payload and fixed element storage, not allocator overhead.
    candidate.decodedBytes = extras.materials.size() * sizeof(assets::PackedMaterial) +
                             extras.images.size() * sizeof(assets::PackedImage) +
                             extras.primitiveMaterials.size() * sizeof(int);
    for (const auto& image : extras.images) {
        if (image.width > Materials::maxImageExtent || image.height > Materials::maxImageExtent)
            return fail(error, "Effect mesh material image extent outside budget");
        candidate.decodedBytes += image.rgba.size();
    }
    for (const auto& material : extras.materials) {
        if (material.name.size() > Materials::maxNameBytes ||
            material.alphaMode < 0 || material.alphaMode > 2 ||
            !inRange(material.baseColor.x, 1.f) || !inRange(material.baseColor.y, 1.f) ||
            !inRange(material.baseColor.z, 1.f) || !inRange(material.baseColor.w, 1.f) ||
            !inRange(material.emissive.x, 1.f) || !inRange(material.emissive.y, 1.f) ||
            !inRange(material.emissive.z, 1.f) || !inRange(material.metallic, 1.f) ||
            !inRange(material.roughness, 1.f) || !inRange(material.normalScale, 16.f) ||
            !inRange(material.alphaCutoff, 1.f))
            return fail(error, "Effect mesh material contains invalid or unsupported factors");
        candidate.decodedBytes += material.name.size();
    }
    // Graphics already validates all material/image indices and exact RGBA8
    // lengths. Move, rather than duplicate, those bounded decoded arrays.
    candidate.images = std::move(extras.images);
    candidate.materials = std::move(extras.materials);
    candidate.primitiveMaterials = std::move(extras.primitiveMaterials);
    mesh.materials = std::move(candidate);
    return true;
}
} // namespace

bool validateImportedEffectTexture(const ImportedEffectAsset& asset, ImportedEffectTexture& output,
                                   std::string& error) {
    if (asset.record.type != assets::AssetType::Texture)
        return fail(error, "Effect texture requires a texture import");
    if (asset.bytes.size() > ImportedEffectTexture::maxPackedBytes)
        return fail(error, "Effect texture exceeds packed byte budget");
    ImportedEffectTexture candidate;
    if (!assets::textureHeaderFromDerived(asset.bytes, candidate.width, candidate.height, &error))
        return false;
    if (candidate.width > ImportedEffectTexture::maxExtent ||
        candidate.height > ImportedEffectTexture::maxExtent)
        return fail(error, "Effect texture extent outside budget");
    output = candidate;
    error.clear();
    return true;
}

bool decodeImportedEffectMesh(const ImportedEffectAsset& asset, ImportedEffectMesh& output,
                              std::string& error) {
    if (asset.record.type != assets::AssetType::Gltf)
        return fail(error, "Effect mesh requires a glTF/GLB import");
    // Bound the input before the shared decoder allocates; its per-count
    // checks prevent corrupt length fields from exceeding the actual bytes.
    if (asset.bytes.size() > ImportedEffectMesh::maxPackedBytes)
        return fail(error, "Effect mesh exceeds packed byte budget");
    ImportedEffectMesh candidate;
    if (!assets::unpackMeshDataList(asset.bytes, candidate.primitives, &error))
        return false;
    if (candidate.primitives.empty() || candidate.primitives.size() > ImportedEffectMesh::maxPrimitives)
        return fail(error, "Effect mesh primitive count outside budget");
    std::size_t totalVertices = 0, totalIndices = 0;
    for (const auto& primitive : candidate.primitives) {
        const auto vertexCount = primitive.vertexCount();
        const auto indexCount = primitive.indices.size();
        if (!vertexCount || (indexCount ? indexCount : vertexCount) % 3 != 0)
            return fail(error, "Effect mesh requires nonempty triangles");
        if (vertexCount > ImportedEffectMesh::maxVertices - totalVertices ||
            indexCount > ImportedEffectMesh::maxIndices - totalIndices)
            return fail(error, "Effect mesh exceeds geometry budget");
        // The standard MeshData layout starts with three position components.
        // Bound positions before a later transform/bounding-sphere calculation.
        for (std::size_t i = 0; i < primitive.vertices.size(); ++i) {
            const float value = primitive.vertices[i];
            if (!std::isfinite(value) ||
                (i % fuhgl::render::MeshData::kFloatsPerVertex < 3 && std::abs(value) > 10000.f))
                return fail(error, "Effect mesh contains invalid vertex values");
        }
        totalVertices += vertexCount;
        totalIndices += indexCount;
        candidate.geometryBytes += primitive.vertices.size() * sizeof(float) +
                                   primitive.indices.size() * sizeof(unsigned int);
    }
    if (!decodeMeshMaterials(asset, candidate, error)) return false;
    output = std::move(candidate);
    error.clear();
    return true;
}

bool loadImportedEffectCatalog(const fs::path& root, const Manifest& manifest,
                               const assets::AssetDatabase& database,
                               ImportedEffectCatalog& output, std::string& error) {
    if (!validateManifest(manifest, error)) return false;
    if (!database.isOpen()) return fail(error, "Effect asset database is not open");
    CatalogReader reader(root, database);
    ImportedEffectCatalog candidate;
    std::size_t decodedMeshBytes = 0, decodedMaterialBytes = 0;
    for (const auto& reference : manifest.assets) {
        if (!isEffectPath(reference.path)) continue;
        EffectDefinition authored;
        if (!loadEffectDefinition(root, manifest, reference.id, authored, error)) return false;
        ImportedEffectAsset imported;
        if (!reader.read(reference.path, EffectDefinition::maxDocumentBytes, imported, error)) return false;
        // Recipes use the existing pass-through JSON importer. Do not accept
        // modified/stale derived recipes as a substitute for authored data.
        std::string source;
        if (!detail::readProjectDocument(root, reference.path, EffectDefinition::maxDocumentBytes, source, error))
            return false;
        if (source != std::string(imported.bytes.begin(), imported.bytes.end()))
            return fail(error, "Derived effect recipe differs from source: " + reference.path);
        if (!readReferences(reader, manifest, authored, candidate.assets, decodedMeshBytes, decodedMaterialBytes, error)) return false;
        candidate.recipes.emplace(reference.id, std::move(authored));
    }
    output = std::move(candidate);
    error.clear();
    return true;
}

namespace {
bool openExistingCache(const fs::path& root, assets::AssetDatabase& database, std::string& error) {
    // Both directories must already exist and must not be symlinks. The
    // Graphics open() call then only reads the index (create_directories is
    // a no-op). The index itself is bounded and may not be redirected.
    std::error_code ec;
    const auto cache = root / "cache", derived = cache / "derived", index = cache / "assetdb.json";
    for (const auto& directory : {cache, derived}) {
        if (fs::is_symlink(fs::symlink_status(directory, ec)) || ec ||
            !fs::is_directory(directory, ec) || ec)
            return fail(error, "Expected existing effect asset cache directory: " + directory.u8string());
    }
    fs::path safeIndex;
    if (fs::is_symlink(fs::symlink_status(index, ec)) || ec ||
        !resolveProjectFile(root, "cache/assetdb.json", safeIndex, error))
        return fail(error, "Expected existing effect asset cache index");
    const auto indexBytes = fs::file_size(safeIndex, ec);
    if (ec || indexBytes > 16 * 1024 * 1024)
        return fail(error, "Effect asset cache index exceeds byte budget");
    return database.open(root.u8string(), cache.u8string(), &error);
}
} // namespace

bool loadImportedEffectCatalog(const fs::path& root, const Manifest& manifest,
                               ImportedEffectCatalog& output, std::string& error) {
    assets::AssetDatabase database;
    return openExistingCache(root, database, error) &&
           loadImportedEffectCatalog(root, manifest, database, output, error);
}

bool loadImportedEffectAssets(const fs::path& root, const Manifest& manifest,
                              const EffectDefinition& definition, ImportedEffectAssets& output,
                              std::string& error) {
    if (!validateManifest(manifest, error) || !validateEffectDefinition(definition, error)) return false;
    assets::AssetDatabase database;
    if (!openExistingCache(root, database, error)) return false;
    CatalogReader reader(root, database);
    ImportedEffectAssets candidate;
    std::size_t decodedMeshBytes = 0, decodedMaterialBytes = 0;
    if (!readReferences(reader, manifest, definition, candidate, decodedMeshBytes, decodedMaterialBytes, error)) return false;
    output = std::move(candidate);
    error.clear();
    return true;
}
} // namespace fuhgame::project

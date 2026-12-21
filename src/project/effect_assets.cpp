#include <fuhgame/project/effect_assets.hpp>
#include "document_files.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <set>
#include <utility>

namespace fuhgame::project {
namespace {
namespace fs = std::filesystem;
namespace assets = fuhglgraphics::assets;

bool fail(std::string& error, const std::string& message) {
    error = message; return false;
}

bool compatible(EffectLayerKind kind, const AssetReference& reference) {
    const auto type = assets::assetTypeFromPath(reference.path);
    switch (kind) {
        case EffectLayerKind::Particles:
        case EffectLayerKind::Trail:
        case EffectLayerKind::Decal: return type == assets::AssetType::Texture;
        case EffectLayerKind::Mesh: return type == assets::AssetType::Gltf;
        case EffectLayerKind::Sound: return isSoundPath(reference.path);
        case EffectLayerKind::Light: return false;
    }
    return false;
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
} // namespace

bool loadImportedEffectCatalog(const fs::path& root, const Manifest& manifest,
                               const assets::AssetDatabase& database,
                               ImportedEffectCatalog& output, std::string& error) {
    if (!validateManifest(manifest, error)) return false;
    if (!database.isOpen()) return fail(error, "Effect asset database is not open");
    CatalogReader reader(root, database);
    ImportedEffectCatalog candidate;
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
        for (const auto& layer : authored.layers) {
            if (layer.assetId.empty()) continue;
            const auto dependency = std::find_if(manifest.assets.begin(), manifest.assets.end(),
                [&](const auto& asset) { return asset.id == layer.assetId; });
            if (dependency == manifest.assets.end() || !compatible(layer.kind, *dependency))
                return fail(error, "Effect " + reference.id + ", layer " + layer.id +
                                   ": incompatible imported asset " + layer.assetId);
            if (candidate.assets.count(layer.assetId)) continue;
            ImportedEffectAsset asset;
            if (!reader.read(dependency->path, ImportedEffectCatalog::maxAssetBytes, asset, error))
                return false;
            candidate.assets.emplace(layer.assetId, std::move(asset));
        }
        candidate.recipes.emplace(reference.id, std::move(authored));
    }
    output = std::move(candidate);
    error.clear();
    return true;
}

bool loadImportedEffectCatalog(const fs::path& root, const Manifest& manifest,
                               ImportedEffectCatalog& output, std::string& error) {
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
    assets::AssetDatabase database;
    if (!database.open(root.u8string(), cache.u8string(), &error)) return false;
    return loadImportedEffectCatalog(root, manifest, database, output, error);
}
} // namespace fuhgame::project

#pragma once

#include <fuhgame/project/effect_definition.hpp>
#include <fuhglgraphics/assets/asset_database.hpp>

#include <map>
#include <memory>

namespace fuhgame::project {

/// Derived bytes and stable Graphics ID of a referenced source. No GL/audio
/// resources or file handles are created; future presentation adapters must
/// still validate their respective decoded formats.
struct ImportedEffectAsset {
    fuhglgraphics::assets::AssetRecord record;
    std::vector<unsigned char> bytes;
};
using ImportedEffectAssets = std::map<std::string, ImportedEffectAsset, std::less<>>;

/// A read-only catalog snapshot. Assets are deduplicated by manifest ID;
/// multiple layers and effect instances may borrow the same immutable bytes.
struct ImportedEffectCatalog {
    std::map<std::string, EffectDefinition, std::less<>> recipes;
    ImportedEffectAssets assets;
    static constexpr std::uintmax_t maxAssetBytes = 64 * 1024 * 1024;
    static constexpr std::uintmax_t maxCatalogBytes = 128 * 1024 * 1024;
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

} // namespace fuhgame::project

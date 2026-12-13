#include <fuhgame/project/level_world.hpp>
#include "document_validation.hpp"

#include <fuhglgraphics/procedural/geo_features.hpp>
#include <fuhglgraphics/procedural/heightmap_import.hpp>

#include <algorithm>
#include <exception>
#include <memory>

namespace fuhgame::project {
namespace {
using namespace detail;
namespace procedural = fuhglgraphics::procedural;
constexpr std::uintmax_t maxGeoFileBytes = 256ull * 1024 * 1024;
constexpr double maxWorldUnits = 100000.0;

bool assetFile(const std::filesystem::path& root, const Manifest& manifest, const std::string& id,
               std::filesystem::path& output, std::string& error) {
    const auto asset = std::find_if(manifest.assets.begin(), manifest.assets.end(),
        [&](const auto& item) { return item.id == id; });
    if (asset == manifest.assets.end()) return fail(error, "Unknown world asset: " + id);
    if (!resolveProjectFile(root, asset->path, output, error)) return false;
    std::error_code ec;
    const auto size = std::filesystem::file_size(output, ec);
    if (ec || size == 0 || size > maxGeoFileBytes) return fail(error, "World asset missing or larger than 256 MiB: " + id);
    return true;
}
} // namespace

bool generateLevelWorld(const std::filesystem::path& root, const Manifest& manifest, const LevelWorld& world,
                        procedural::GeneratedWorld& output, std::string& error) {
    error.clear();
    std::filesystem::path heightmapPath, featuresPath;
    if (!assetFile(root, manifest, world.heightmapAssetId, heightmapPath, error) ||
        (!world.featuresAssetId.empty() && !assetFile(root, manifest, world.featuresAssetId, featuresPath, error)))
        return false;
    auto heightmap = std::make_shared<procedural::ImportedHeightmap>();
    if (!procedural::loadHeightmapFile(heightmapPath.string(), {}, *heightmap, &error))
        return fail(error, "Cannot load world heightmap: " + error);
    auto params = procedural::importedTerrainParams(heightmap, world.seed);
    const int side = std::min(heightmap->width, heightmap->height);
    double size = world.worldSize;
    if (size <= 0) {
        // 1 world unit = 1 m, the scale buildings, roads and trees are modeled in.
        if (heightmap->metersPerPixel <= 0) return fail(error, "Heightmap has no metersPerPixel; set a world size");
        size = double(heightmap->metersPerPixel) * (side - 1);
    }
    if (!(size >= 1 && size <= maxWorldUnits)) return fail(error, "World size out of range (1..100000 units)");
    params.worldSize = static_cast<float>(size);
    params.terrainGrid = world.grid;
    params.settlementCount = 0; // Real places get their buildings from OSM only.
    if (!featuresPath.empty()) {
        auto features = std::make_shared<procedural::GeoFeatures>();
        if (!procedural::loadGeoFeatures(featuresPath.string(), *features, &error))
            return fail(error, "Cannot load world features: " + error);
        params.geoFeatures = std::move(features);
    }
    try {
        output = procedural::generateWorld(params);
    } catch (const std::exception& exception) {
        return fail(error, std::string("World generation failed: ") + exception.what());
    }
    return true;
}

bool generateFlatWorld(float size, procedural::GeneratedWorld& output, std::string& error) {
    error.clear();
    if (!(size >= 8.f && size <= 4096.f)) return fail(error, "Flat world size out of range (8..4096)");
    constexpr int samples = 65;
    auto heightmap = std::make_shared<procedural::ImportedHeightmap>();
    heightmap->width = heightmap->height = samples;
    heightmap->metersPerPixel = size / float(samples - 1);
    heightmap->meters.assign(std::size_t(samples) * samples, 0.f);
    auto params = procedural::importedTerrainParams(heightmap, 1);
    params.worldSize = size;
    params.terrainGrid = samples;
    params.settlementCount = 0;
    params.treeCount = 0;
    try {
        output = procedural::generateWorld(params);
    } catch (const std::exception& exception) {
        return fail(error, std::string("Flat world generation failed: ") + exception.what());
    }
    return true;
}

} // namespace fuhgame::project

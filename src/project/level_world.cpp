#include <fuhgame/project/level_world.hpp>
#include "document_validation.hpp"

#include <fuhglgraphics/procedural/era.hpp>
#include <fuhglgraphics/procedural/geo_features.hpp>
#include <fuhglgraphics/procedural/heightmap_import.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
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
/// Trees at chosen places: copies of generated ones, so they share meshes, distant pictures and batches.
void plantTrees(procedural::GeneratedWorld& world, const std::vector<LevelPlant>& plants, const std::vector<float>& heights) {
    std::vector<procedural::PlacedMesh> kinds;
    std::vector<int> seen;
    for (const auto& tree : world.trees)
        if (tree.prototype >= 0 && std::size_t(tree.prototype) < heights.size() && heights[std::size_t(tree.prototype)] > 1.f &&
            std::find(seen.begin(), seen.end(), tree.prototype) == seen.end()) {
            seen.push_back(tree.prototype);
            kinds.push_back(tree);
        }
    if (kinds.empty()) return;
    unsigned number = 0;
    for (const auto& plant : plants) {
        auto tree = kinds[(number * 2654435761u >> 16) % kinds.size()];
        const float x = float(plant.x), z = float(plant.z);
        tree.position = {x, world.heightAt(x, z), z};
        tree.rotY = float(number++) * 2.4f;
        tree.scale = float(plant.height) / heights[std::size_t(tree.prototype)];
        world.trees.push_back(std::move(tree));
    }
}
} // namespace

bool generateLevelWorld(const std::filesystem::path& root, const Manifest& manifest, const LevelWorld& world,
                        procedural::GeneratedWorld& output, std::string& error) {
    error.clear();
    if (world.kind != LevelWorldKind::Geo) { error = "Not a geo world"; return false; }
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
    if (world.landscape) {
        const auto& landscape = *world.landscape;
        if (!landscape.valid()) return fail(error, "Invalid world landscape");
        procedural::eraFromName(landscape.era.c_str(), params.era);
        params.climateMaps = landscape.climate != "temperate";
        params.flatBeams = true; // about half the triangles, the picture "high" adds the relief
        params.treeCount = landscape.trees;
        params.bushCount = landscape.bushes;
        params.treeMinDist = static_cast<float>(landscape.treeSpacing);
        params.vegetationVariants = landscape.variants;
        const float angle = static_cast<float>(landscape.windDirection) * 0.01745329f;
        params.wind.baseDir = {std::sin(angle), 0.f, std::cos(angle)};
        params.wind.baseSpeed = static_cast<float>(landscape.wind);
    }
    if (!featuresPath.empty()) {
        auto features = std::make_shared<procedural::GeoFeatures>();
        if (!procedural::loadGeoFeatures(featuresPath.string(), *features, &error))
            return fail(error, "Cannot load world features: " + error);
        params.geoFeatures = std::move(features);
    }
    try {
        output = procedural::generateWorld(params);
        if (world.landscape && (world.landscape->treeSize > 1 || !world.landscape->plants.empty())) {
            constexpr float tallest = 20.f;
            std::vector<float> heights;
            for (const auto& mesh : output.vegetationPrototypes) {
                float top = 0.f;
                for (std::size_t v = 0; v < mesh.vertexCount(); ++v)
                    top = std::max(top, mesh.vertices[v * fuhgl::render::MeshData::kFloatsPerVertex + 1]);
                heights.push_back(top);
            }
            for (auto& tree : output.trees) {
                if (tree.prototype < 0 || std::size_t(tree.prototype) >= heights.size()) continue;
                const float height = std::max(heights[std::size_t(tree.prototype)] * tree.scale, 0.1f);
                tree.scale *= std::clamp(tallest / height, 1.f, static_cast<float>(world.landscape->treeSize));
            }
            plantTrees(output, world.landscape->plants, heights);
        }
    } catch (const std::exception& exception) {
        return fail(error, std::string("World generation failed: ") + exception.what());
    }
    return true;
}

void clearLandscape(procedural::GeneratedWorld& world, const std::vector<fuhgl::math::Vec3>& places, float radius) {
    const auto near = [&](const auto& item) {
        return std::any_of(places.begin(), places.end(), [&](const auto& place) {
            return std::hypot(item.position.x - place.x, item.position.z - place.z) < radius;
        });
    };
    const auto clear = [&](auto& items) { items.erase(std::remove_if(items.begin(), items.end(), near), items.end()); };
    clear(world.trees);
    clear(world.bushes);
    clear(world.rocks);
    clear(world.clutter);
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

bool generateLevelDungeon(const LevelWorld& world, LevelDungeonContent& output, std::string& error) {
    namespace pg = fuhglgraphics::procedural;
    if (world.kind != LevelWorldKind::Dungeon) { error = "Not a dungeon world"; return false; }
    const auto& d = world.dungeon;
    pg::DungeonLevelParams params;
    params.seed = world.seed;
    if (!pg::eraFromName(d.era.c_str(), params.era)) { error = "Unknown dungeon era: " + d.era; return false; }
    params.gridWidth = d.gridWidth; params.gridDepth = d.gridDepth;
    params.roomCount = d.roomCount; params.loops = d.loops;
    params.largeRoomChance = float(d.largeRoomChance); params.cellSize = float(d.cellSize);
    params.doorChance = float(d.doorChance);
    params.furnish = d.furnish; params.ornate = d.ornate;
    params.ceilings = false;
    LevelDungeonContent content;
    for (const auto& change : d.roomOverrides) {
        if (change.type.empty()) continue;
        int type = 0;
        while (type < pg::kDungeonRoomTypeCount && change.type != pg::dungeonRoomTypeName(static_cast<pg::DungeonRoomType>(type))) ++type;
        if (type == pg::kDungeonRoomTypeCount) { error = "Unknown dungeon room type: " + change.type; return false; }
        params.roomTypes.push_back({change.room, static_cast<pg::DungeonRoomType>(type)});
    }
    std::string detail;
    if (!pg::generateDungeonLevel(params, content.level, &detail)) {
        // A type override can fail on a foreign layout first: report the mismatch then.
        auto plain = params; plain.roomTypes.clear();
        pg::DungeonLevel probe;
        if (!params.roomTypes.empty() && pg::generateDungeonLevel(plain, probe) &&
            d.overridesTopology != std::to_string(probe.topologyHash))
            error = "Dungeon room overrides belong to another layout (topology " + d.overridesTopology + ", generated " +
                    std::to_string(probe.topologyHash) + ")";
        else error = "Dungeon generation failed: " + detail;
        return false;
    }
    if (!d.roomOverrides.empty() && d.overridesTopology != std::to_string(content.level.topologyHash)) {
        error = "Dungeon room overrides belong to another layout (topology " + d.overridesTopology + ", generated " +
                std::to_string(content.level.topologyHash) + ")";
        return false;
    }
    std::vector<bool> cleared(content.level.rooms.size(), false);
    content.roomTags.assign(content.level.rooms.size(), std::string{});
    for (const auto& change : d.roomOverrides) {
        if (change.room >= content.level.rooms.size()) { error = "Dungeon room override for a missing room"; return false; }
        cleared[change.room] = change.clearProps;
        content.roomTags[change.room] = change.tag;
    }
    auto keep = [&](unsigned room, int portal) { return portal >= 0 || room >= cleared.size() || !cleared[room]; };
    content.level.lights.erase(std::remove_if(content.level.lights.begin(), content.level.lights.end(),
        [&](const auto& light) { return !keep(light.room, -1); }), content.level.lights.end());
    content.props.reserve(content.level.props.size());
    for (const auto& placement : content.level.props) {
        if (!keep(placement.room, placement.portal)) continue; // doors stay with their portals
        pg::PropAsset prop;
        DungeonPropMesh baked;
        if (!pg::generatePlacedProp(placement, prop, 1, &detail) || !pg::bakeProp(prop, 0, baked.mesh)) {
            error = "Dungeon prop " + placement.assetId + " failed: " + detail;
            return false;
        }
        baked.position = placement.position; baked.yaw = placement.yaw;
        baked.footprint = placement.footprint; baked.door = placement.portal >= 0;
        content.props.push_back(std::move(baked));
    }
    // Spawn rules: matching rooms in id order, sockets in generator order.
    std::vector<std::vector<fuhgl::math::Vec3>> sockets(content.level.rooms.size());
    for (const auto& socket : content.level.sockets) {
        unsigned room = 0; int index = -1; char tail = 0;
        if (std::sscanf(socket.name.c_str(), "room/%u/spawn_%d%c", &room, &index, &tail) == 2 &&
            room < sockets.size() && index == int(sockets[room].size()))
            sockets[room].push_back(socket.position);
    }
    std::vector<std::size_t> used(content.level.rooms.size(), 0);
    for (const auto& rule : d.spawnRules)
        for (const auto& room : content.level.rooms) {
            const bool matches = !rule.tag.empty() ? content.roomTags[room.id] == rule.tag :
                                 !rule.roomType.empty() ? rule.roomType == pg::dungeonRoomTypeName(room.type) :
                                 room.id != content.level.entrance;
            if (!matches || (!rule.tag.empty() && !rule.roomType.empty() && rule.roomType != pg::dungeonRoomTypeName(room.type)))
                continue;
            for (int n = 0; n < rule.count && used[room.id] < sockets[room.id].size(); ++n) {
                const auto at = sockets[room.id][used[room.id]];
                LevelPlacement spawn;
                spawn.id = "dungeon-r" + std::to_string(room.id) + "-s" + std::to_string(used[room.id]);
                spawn.prefabAssetId = rule.prefabAssetId;
                spawn.transform.translation = {at.x, at.y, at.z};
                const double yaw = std::atan2(double(room.center.x - at.x), double(room.center.z - at.z));
                spawn.transform.rotationDegrees = {0, yaw * 180.0 / 3.14159265358979323846, 0};
                content.spawns.push_back(std::move(spawn));
                content.spawnRooms.push_back(room.id);
                ++used[room.id];
            }
        }
    output = std::move(content);
    return true;
}

bool appendDungeonSpawns(LevelDocument& level, const LevelDungeonContent& dungeon, std::string& error) {
    for (const auto& spawn : dungeon.spawns) {
        for (const auto& placement : level.authored)
            if (placement.id == spawn.id) { error = "Placement ID " + spawn.id + " is reserved for a dungeon spawn"; return false; }
        level.authored.push_back(spawn);
    }
    return true;
}

} // namespace fuhgame::project

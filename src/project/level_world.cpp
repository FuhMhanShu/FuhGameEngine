#include <fuhgame/project/level_world.hpp>
#include "document_validation.hpp"

#include <fuhglgraphics/procedural/cave_level.hpp>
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
/// A height raster of `width` samples a row; sample (x, y) lies at world ((x - left) * pixel - size / 2, ...).
struct Raster { std::vector<float>& heights; int width, height; double left, top, pixel, size; };

/// Levels the ground below every pad to its mean height. Where pads overlap, their heights blend, so
/// neighbours on a slope become terraces without cliffs. Cells of `road` stay, and a pad beside a road takes its height.
void levelPads(Raster map, const std::vector<LevelPad>& pads, double cell, const std::vector<float>* road = nullptr) {
    const auto onRoad = [&](std::size_t at) { return road && (*road)[at] > 0.6f; };
    const auto before = map.heights;
    std::vector<float> most(before.size(), 0.f), sum(before.size(), 0.f), height(before.size(), 0.f);
    for (const auto& pad : pads) {
        const double flat = pad.radius + cell, whole = flat + std::max(2.0, pad.radius * 0.75); // the world grid is coarser: one cell more
        const double cx = (pad.x + map.size * 0.5) / map.pixel + map.left, cz = (pad.z + map.size * 0.5) / map.pixel + map.top;
        const auto each = [&](double radius, const auto& visit) {
            const int reach = int(std::ceil(radius / map.pixel));
            for (int y = std::max(0, int(cz) - reach); y <= std::min(map.height - 1, int(cz) + reach + 1); ++y)
                for (int x = std::max(0, int(cx) - reach); x <= std::min(map.width - 1, int(cx) + reach + 1); ++x)
                    if (const double away = std::hypot(x - cx, y - cz) * map.pixel; away <= radius)
                        visit(std::size_t(x) + std::size_t(map.width) * std::size_t(y), away);
        };
        double total[2] = {0.0, 0.0};
        int count[2] = {0, 0};
        each(std::max(pad.radius, map.pixel), [&](std::size_t at, double) { const bool r = onRoad(at); total[r] += before[at]; ++count[r]; });
        const bool beside = count[1] * 5 > count[0];
        if (count[beside] == 0) continue;
        const float mean = float(total[beside] / count[beside]);
        each(whole, [&](std::size_t at, double away) {
            const float t = float(std::clamp((whole - away) / (whole - flat), 0.0, 1.0)), weight = t * t * (3.f - 2.f * t);
            most[at] = std::max(most[at], weight);
            sum[at] += weight;
            height[at] += weight * mean;
        });
    }
    for (std::size_t i = 0; i < before.size(); ++i)
        if (sum[i] > 0.f && !onRoad(i)) map.heights[i] = before[i] + (height[i] / sum[i] - before[i]) * most[i];
}
bool onRoad(const procedural::GeneratedWorld& world, float x, float z) {
    if (world.roadMask.empty() || world.roadMask.size() != world.heightmap.size() || world.gridW < 2 || world.gridH < 2) return false;
    const int i = std::clamp(int(std::lround((x / world.sizeX + 0.5f) * float(world.gridW - 1))), 0, world.gridW - 1);
    const int k = std::clamp(int(std::lround((z / world.sizeZ + 0.5f) * float(world.gridH - 1))), 0, world.gridH - 1);
    return world.roadMask[std::size_t(i) + std::size_t(world.gridW) * std::size_t(k)] > 0.3f;
}
} // namespace

void settlePlacements(LevelDocument& level, const procedural::GeneratedWorld& ground) {
    if (!level.world || !level.world->landscape || level.world->landscape->settle <= 0) return;
    for (auto& placement : level.authored) {
        auto& at = placement.transform.translation;
        const double height = ground.heightAt(float(at[0]), float(at[2]));
        if (std::abs(at[1] - height) > level.world->landscape->settle) continue;
        at[1] = height;
        // On a pad beside or on a road: a little higher, so that the paving does not show through.
        for (const auto& pad : level.world->landscape->pads) {
            if (std::hypot(pad.x - at[0], pad.z - at[2]) > 0.5) continue;
            double top = height;
            for (int i = 0; i < 16; ++i) {
                const float reach = float(pad.radius) * (i % 2 ? 0.8f : 0.4f), a = float(i) * 0.3926991f;
                const float x = float(at[0]) + reach * std::cos(a), z = float(at[2]) + reach * std::sin(a);
                top = std::max(top, double(ground.heightAt(x, z)) + (onRoad(ground, x, z) ? 0.1 : 0.0));
            }
            at[1] = std::min(top, height + 0.2);
            break;
        }
    }
}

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
    const double cell = size / std::max(1, world.grid - 1);
    if (world.landscape && !world.landscape->pads.empty()) // before anything is built; the middle square, as fitImportedTerrain
        levelPads({heightmap->meters, heightmap->width, heightmap->height, (heightmap->width - side) * 0.5, (heightmap->height - side) * 0.5, size / (side - 1), size},
                  world.landscape->pads, cell);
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
        params.smoothLimbs = true;
        params.coniferShare = static_cast<float>(landscape.conifers);
        const float angle = static_cast<float>(landscape.windDirection) * 0.01745329f;
        params.wind.baseDir = {std::sin(angle), 0.f, std::cos(angle)};
        params.wind.baseSpeed = static_cast<float>(landscape.wind);
        if (landscape.roadWear > 0 && params.era != procedural::Era::Modern) {
            params.roads.wornEdge = 1.f;
            params.roads.potholes = static_cast<float>(landscape.roadWear);
            params.roads.bridges.rustic = true;
        }
    }
    if (!featuresPath.empty()) {
        auto features = std::make_shared<procedural::GeoFeatures>();
        if (!procedural::loadGeoFeatures(featuresPath.string(), *features, &error))
            return fail(error, "Cannot load world features: " + error);
        params.geoFeatures = std::move(features);
    }
    try {
        output = procedural::generateWorld(params);
        if (world.landscape && !world.landscape->pads.empty() && output.roadMask.size() == output.heightmap.size() && output.gridW > 1) // roads cut into slopes: once more beside them
            levelPads({output.heightmap, output.gridW, output.gridH, 0, 0, size / (output.gridW - 1), size}, world.landscape->pads, 0, &output.roadMask);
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

namespace {
void append(fuhgl::render::MeshData& to, const fuhgl::render::MeshData& from) {
    const auto base = std::uint32_t(to.vertexCount());
    to.vertices.insert(to.vertices.end(), from.vertices.begin(), from.vertices.end());
    for (const auto index : from.indices) to.indices.push_back(base + index);
}

/// A natural cave told as rooms and portals, so that spawns, lamps, props and collision treat it like any other dungeon.
bool growCave(const LevelWorld& world, fuhglgraphics::procedural::Era era, LevelDungeonContent& content, std::string& error) {
    namespace pg = fuhglgraphics::procedural;
    const auto& d = world.dungeon;
    pg::CaveLevelParams params;
    params.seed = world.seed; params.era = era;
    params.chamberCount = std::clamp(d.roomCount, 2, 32);
    params.loops = std::min(d.loops, 16);
    params.spacing = std::clamp(float(d.cellSize) * 2.f, 14.f, 40.f);
    params.minRadius = 4.5f;
    params.maxRadius = 6.5f + 5.f * float(d.largeRoomChance);
    params.heightVariation = 3.f * float(d.relief);
    params.terraceChance = 0.6f * float(d.relief);
    params.wetness = std::max(0.25f, float(d.water));
    params.river = d.water >= 0.5;
    params.lakes = float(d.water);
    params.bridges = float(d.water);
    params.crystals = float(d.crystals); params.mushrooms = float(d.fungi);
    params.greatHalls = std::min({d.grandRooms, 4, params.chamberCount - 1});
    params.greatRadius = 15.f + 6.f * float(d.largeRoomChance);
    params.lakeSize = 0.8f + 0.6f * float(d.water);
    params.rugged = float(d.rugged);
    params.mineShare = float(d.mines);
    params.detail = float(d.decay);
    params.furnish = d.furnish;
    params.cutawayHeight = 3.2f; // seen from above
    pg::CaveLevel cave;
    // Fine rock while it fits, coarser rock for wide halls.
    while (!pg::generateCaveLevel(params, cave, &error)) {
        if (error.find("voxel") == std::string::npos || params.voxelSize > 0.55f) return false;
        params.voxelSize += 0.06f;
    }
    error.clear();
    auto& level = content.level;
    level.entrance = cave.entrance; level.exit = cave.exit;
    for (const auto& chamber : cave.chambers) {
        pg::DungeonLevelRoom room;
        room.id = chamber.id;
        room.type = chamber.type == pg::CaveChamberType::Entrance ? pg::DungeonRoomType::Entrance
                  : chamber.type == pg::CaveChamberType::Exit ? pg::DungeonRoomType::Exit
                  : chamber.type == pg::CaveChamberType::Hall ? pg::DungeonRoomType::Hall : pg::DungeonRoomType::Chamber;
        room.generatedType = room.type;
        room.center = chamber.center;
        room.halfInterior = {chamber.radius, params.cutawayHeight, chamber.radius};
        room.depth = chamber.depth;
        room.portals = chamber.tunnels;
        level.rooms.push_back(std::move(room));
    }
    for (const auto& tunnel : cave.tunnels) {
        pg::DungeonLevelPortal portal;
        portal.id = tunnel.id; portal.roomA = tunnel.chamberA; portal.roomB = tunnel.chamberB;
        portal.position = tunnel.path.empty() ? fuhgl::math::Vec3{} : tunnel.path[tunnel.path.size() / 2];
        const auto way = cave.chambers[tunnel.chamberB].center - cave.chambers[tunnel.chamberA].center;
        portal.direction = fuhgl::math::normalize(way);
        portal.width = tunnel.width; portal.height = params.cutawayHeight; portal.length = fuhgl::math::length(way);
        level.portals.push_back(portal);
    }
    level.props = std::move(cave.props);
    level.lights = std::move(cave.lights);
    level.floors = std::move(cave.floor);
    level.walls = std::move(cave.rock);
    level.trim = std::move(cave.stones);
    append(level.trim, cave.formations);
    append(level.trim, cave.timber);
    level.decor = std::move(cave.iron);
    content.water = std::move(cave.water);
    append(content.water, cave.flow);
    content.glow = std::move(cave.crystals);
    append(content.glow, cave.fungi);
    for (auto socket : cave.sockets) {
        if (socket.name.rfind("chamber/", 0) == 0) socket.name = "room/" + socket.name.substr(8);
        level.sockets.push_back(std::move(socket));
    }
    level.bounds = cave.bounds;
    level.topologyHash = cave.topologyHash; level.contentHash = cave.contentHash;
    return true;
}
} // namespace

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
    params.grandRooms = d.grandRooms;
    params.decay = float(d.decay); params.crooked = float(d.crooked);
    params.roomMix.chapel = float(d.chapels); params.roomMix.prison = float(d.prisons); params.roomMix.kitchen = float(d.kitchens);
    params.roomMix.armory = float(d.armories); params.roomMix.library = float(d.libraries); params.roomMix.crypt = float(d.crypts);
    LevelDungeonContent content;
    for (const auto& change : d.roomOverrides) {
        if (change.type.empty()) continue;
        int type = 0;
        while (type < pg::kDungeonRoomTypeCount && change.type != pg::dungeonRoomTypeName(static_cast<pg::DungeonRoomType>(type))) ++type;
        if (type == pg::kDungeonRoomTypeCount) { error = "Unknown dungeon room type: " + change.type; return false; }
        params.roomTypes.push_back({change.room, static_cast<pg::DungeonRoomType>(type)});
    }
    std::string detail;
    if (d.cave > 0) {
        for (const auto& change : d.roomOverrides)
            if (!change.type.empty()) { error = "The chambers of a cave have no room type"; return false; }
        if (!growCave(world, params.era, content, detail)) { error = "Cave generation failed: " + detail; return false; }
    } else if (!pg::generateDungeonLevel(params, content.level, &detail)) {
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

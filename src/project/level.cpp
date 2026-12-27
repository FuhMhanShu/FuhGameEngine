#include <fuhgame/project/level.hpp>
#include "document_files.hpp"
#include "document_validation.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <utility>
#include <tuple>

namespace fuhgame::project {
namespace {
using namespace detail;
constexpr std::size_t maxLevelBytes = 1024 * 1024;
constexpr std::size_t maxPlacements = 1024;
constexpr std::size_t maxParameters = 4096;

const char* modeName(LevelMode mode) {
    switch (mode) {
    case LevelMode::Authored: return "authored";
    case LevelMode::Procedural: return "procedural";
    case LevelMode::Hybrid: return "hybrid";
    }
    return nullptr;
}

bool parseMode(const Json& value, LevelMode& output) {
    if (!value.isString()) return false;
    for (auto mode : {LevelMode::Authored, LevelMode::Procedural, LevelMode::Hybrid}) {
        if (value.str == modeName(mode)) { output = mode; return true; }
    }
    return false;
}

bool integer(const Json& value, double minimum, double maximum) {
    return value.isNumber() && std::isfinite(value.number) && value.number >= minimum &&
        value.number <= maximum && std::trunc(value.number) == value.number;
}

bool boundedVector(const std::array<double, 3>& vector, double minimum, double maximum) {
    for (double value : vector)
        if (!std::isfinite(value) || value < minimum || value > maximum) return false;
    return true;
}

bool validTransform(const LevelTransform& transform) {
    return boundedVector(transform.translation, -1000000.0, 1000000.0) &&
        boundedVector(transform.rotationDegrees, -360.0, 360.0) &&
        boundedVector(transform.scale, 0.0001, 10000.0);
}

std::set<std::string> assetIds(const Manifest& manifest) {
    std::set<std::string> ids;
    for (const auto& asset : manifest.assets) ids.insert(asset.id);
    return ids;
}

// Structural validation is independent of the host. The registered schema
// subsequently validates the exact type, bounds and asset references.
bool validNativeValue(const Json& value) {
    if (value.type == Json::Type::Bool) return true;
    if (value.isNumber()) return std::isfinite(value.number);
    if (value.isString()) return value.str.empty() || validText(value.str, 4096);
    if (!value.isArray() || value.size() != 3) return false;
    return std::all_of(value.arr.begin(), value.arr.end(), [](const auto& coordinate) {
        return coordinate.isNumber() && std::isfinite(coordinate.number);
    });
}

bool validPlacement(const LevelPlacement& placement, const std::set<std::string>& assets,
                    std::string& error) {
    if (!validId(placement.id)) return fail(error, "Invalid placement ID: " + placement.id);
    if (!assets.count(placement.prefabAssetId))
        return fail(error, "Unknown prefab asset: " + placement.prefabAssetId);
    if (!placement.variantAssetId.empty() &&
        (!assets.count(placement.variantAssetId) || placement.variantAssetId == placement.prefabAssetId))
        return fail(error, "Invalid variant asset: " + placement.variantAssetId);
    if (!validTransform(placement.transform)) return fail(error, "Invalid placement transform: " + placement.id);
    if (placement.bodyProperties.size() > 256) return fail(error, "Too many body property overrides");
    for (const auto& entry : placement.bodyProperties)
        if (!validId(entry.first) || !entry.second.valid())
            return fail(error, "Invalid body properties on placement: " + placement.id);
    if (placement.bodyMaterials.size() > 256) return fail(error, "Too many body material overrides");
    for (const auto& entry : placement.bodyMaterials)
        if (!validId(entry.first) || !entry.second.valid())
            return fail(error, "Invalid contact material on placement: " + placement.id);
    if (placement.colliders.size() > 256) return fail(error, "Too many collider overrides");
    for (const auto& entry : placement.colliders)
        if (!validId(entry.first) || !entry.second.valid())
            return fail(error, "Invalid collider on placement: " + placement.id);
    if (placement.meshDetail < LevelPlacement::minMeshDetail || placement.meshDetail > 100)
        return fail(error, "Mesh detail must be 5..100 percent on placement: " + placement.id);
    if (placement.nativeFields.size() > 256) return fail(error, "Too many native field overrides");
    std::set<std::tuple<std::string, std::string, std::string>> nativeTargets;
    for (const auto& field : placement.nativeFields)
        if (!validId(field.entityId) || !validId(field.componentType) || !validId(field.fieldId) ||
            !validNativeValue(field.value) ||
            !nativeTargets.emplace(field.entityId, field.componentType, field.fieldId).second)
            return fail(error, "Invalid or duplicate native field override on placement: " + placement.id);
    return true;
}

// Keep generator configuration finite and bounded even for C++-constructed
// documents. Semantics (recognized fields and ranges) belong to the generator.
bool validParameters(const Json& value, std::size_t depth, std::size_t& count) {
    if (++count > maxParameters || depth > 16) return false;
    switch (value.type) {
    case Json::Type::Null: case Json::Type::Bool: return true;
    case Json::Type::Number: return std::isfinite(value.number);
    case Json::Type::String: return value.str.empty() || validText(value.str, 4096);
    case Json::Type::Array:
        for (const auto& item : value.arr)
            if (!validParameters(item, depth + 1, count)) return false;
        return true;
    case Json::Type::Object:
        for (const auto& item : value.obj)
            if (!validText(item.first, 128) || !validParameters(item.second, depth + 1, count)) return false;
        return true;
    }
    return false;
}

bool parseVector(const Json& value, std::array<double, 3>& output) {
    if (!value.isArray() || value.arr.size() != 3) return false;
    for (std::size_t i = 0; i < 3; ++i) {
        if (!value.arr[i].isNumber()) return false;
        output[i] = value.arr[i].number;
    }
    return true;
}
Json vectorJson(const std::array<double, 3>& vector) {
    Json result = arrayValue();
    for (double value : vector) result.arr.push_back(numberValue(value));
    return result;
}

bool parsePlacement(const Json& value, LevelPlacement& output) {
    auto required = value;
    required.obj.erase("bodyProperties");
    required.obj.erase("colliders");
    required.obj.erase("bodyMaterials");
    required.obj.erase("nativeFields");
    required.obj.erase("meshDetail");
    if (!exactFields(required, {"id", "prefabAsset", "variantAsset", "transform"}) ||
        !value.at("id").isString() || !value.at("prefabAsset").isString() ||
        (!value.at("variantAsset").isNull() && !value.at("variantAsset").isString())) return false;
    const auto& transform = value.at("transform");
    if (!exactFields(transform, {"translation", "rotation-degrees", "scale"}) ||
        !parseVector(transform.at("translation"), output.transform.translation) ||
        !parseVector(transform.at("rotation-degrees"), output.transform.rotationDegrees) ||
        !parseVector(transform.at("scale"), output.transform.scale)) return false;
    output.id = value.at("id").str;
    output.prefabAssetId = value.at("prefabAsset").str;
    output.variantAssetId = value.at("variantAsset").asString();
    if (value.contains("meshDetail")) {
        const auto& detail = value.at("meshDetail");
        if (!detail.isNumber() || std::trunc(detail.number) != detail.number ||
            detail.number < LevelPlacement::minMeshDetail || detail.number > 100) return false;
        output.meshDetail = int(detail.number);
    }
    if (value.contains("nativeFields")) {
        const auto& fields = value.at("nativeFields");
        if (!fields.isArray() || fields.size() > 256) return false;
        for (const auto& field : fields.arr) {
            if (!exactFields(field, {"entity", "component", "field", "value"}) ||
                !field.at("entity").isString() || !field.at("component").isString() ||
                !field.at("field").isString() || !validNativeValue(field.at("value"))) return false;
            output.nativeFields.push_back({field.at("entity").str, field.at("component").str,
                field.at("field").str, field.at("value")});
        }
    }
    if (value.contains("bodyProperties")) {
        const auto& properties = value.at("bodyProperties");
        if (!properties.isObject() || properties.size() > 256) return false;
        for (const auto& entry : properties.obj) {
            LevelBodyProperties settings;
            std::string error;
            if (!validId(entry.first) || !parseLevelBodyProperties(entry.second, settings, error)) return false;
            output.bodyProperties.emplace(entry.first, settings);
        }
    }
    if (value.contains("bodyMaterials")) {
        const auto& materials = value.at("bodyMaterials");
        if (!materials.isObject() || materials.size() > 256) return false;
        for (const auto& entry : materials.obj) {
            LevelContactMaterial material;
            std::string error;
            if (!validId(entry.first) || !parseLevelContactMaterial(entry.second, material, error)) return false;
            output.bodyMaterials.emplace(entry.first, material);
        }
    }
    if (value.contains("colliders")) {
        const auto& colliders = value.at("colliders");
        if (!colliders.isObject() || colliders.size() > 256) return false;
        for (const auto& entry : colliders.obj) {
            LevelCollider collider;
            std::string error;
            if (!validId(entry.first) || !parseLevelCollider(entry.second, collider, error)) return false;
            output.colliders.emplace(entry.first, collider);
        }
    }
    return value.at("variantAsset").isNull() || !output.variantAssetId.empty();
}

Json placementJson(const LevelPlacement& placement) {
    Json result = objectValue(), transform = objectValue();
    result.obj["id"] = stringValue(placement.id);
    result.obj["prefabAsset"] = stringValue(placement.prefabAssetId);
    result.obj["variantAsset"] = placement.variantAssetId.empty() ? Json{} : stringValue(placement.variantAssetId);
    transform.obj["translation"] = vectorJson(placement.transform.translation);
    transform.obj["rotation-degrees"] = vectorJson(placement.transform.rotationDegrees);
    transform.obj["scale"] = vectorJson(placement.transform.scale);
    result.obj["transform"] = std::move(transform);
    if (placement.meshDetail != 100) result.obj["meshDetail"] = numberValue(placement.meshDetail);
    if (!placement.nativeFields.empty()) {
        auto fields = arrayValue();
        for (const auto& field : placement.nativeFields) {
            auto entry = objectValue();
            entry.obj["entity"] = stringValue(field.entityId);
            entry.obj["component"] = stringValue(field.componentType);
            entry.obj["field"] = stringValue(field.fieldId);
            entry.obj["value"] = field.value;
            fields.arr.push_back(std::move(entry));
        }
        result.obj["nativeFields"] = std::move(fields);
    }
    if (!placement.bodyProperties.empty()) {
        auto properties = objectValue();
        for (const auto& entry : placement.bodyProperties)
            properties.obj[entry.first] = levelBodyPropertiesJson(entry.second);
        result.obj["bodyProperties"] = std::move(properties);
    }
    if (!placement.bodyMaterials.empty()) {
        auto materials = objectValue();
        for (const auto& entry : placement.bodyMaterials)
            materials.obj[entry.first] = levelContactMaterialJson(entry.second);
        result.obj["bodyMaterials"] = std::move(materials);
    }
    if (!placement.colliders.empty()) {
        auto colliders = objectValue();
        for (const auto& entry : placement.colliders)
            colliders.obj[entry.first] = levelColliderJson(entry.second);
        result.obj["colliders"] = std::move(colliders);
    }
    return result;
}

bool inRange(double value, double minimum, double maximum) {
    return std::isfinite(value) && value >= minimum && value <= maximum;
}

bool overridableRoomType(const std::string& type) {
    for (const char* name : {"hall", "chamber", "storage", "vault", "workshop", "chapel", "prison", "kitchen", "refectory", "armory", "library", "crypt"})
        if (type == name) return true;
    return false;
}

bool knownRoomType(const std::string& type) {
    for (const char* name : {"entrance", "exit", "hall", "chamber", "storage", "vault", "workshop", "chapel", "prison", "kitchen", "refectory", "armory", "library", "crypt"})
        if (type == name) return true;
    return false;
}

bool validDungeon(const LevelDungeon& d, const std::set<std::string>& assets, std::string& error) {
    if (d.era != "medieval" && d.era != "antique" && d.era != "modern") return fail(error, "Unknown dungeon era: " + d.era);
    if (d.gridWidth < 2 || d.gridWidth > 24 || d.gridDepth < 2 || d.gridDepth > 24 || d.roomCount < 2 || d.roomCount > 64 ||
        d.roomCount > d.gridWidth * d.gridDepth || d.loops < 0 || d.loops > 64 || !inRange(d.largeRoomChance, 0, 1) ||
        !inRange(d.cellSize, 6, 20) || !inRange(d.doorChance, 0, 1) || d.grandRooms < 0 || d.grandRooms > 8 ||
        std::any_of(std::begin(dungeonShares), std::end(dungeonShares), [&](const DungeonShare& share) { return !inRange(d.*share.value, 0, 1); }))
        return fail(error, "Invalid dungeon parameters (grid 2..24, rooms 2..64 within the grid, loops 0..64, cellSize 6..20, chances 0..1)");
    if (d.roomOverrides.size() > 64) return fail(error, "Too many dungeon room overrides");
    if (d.roomOverrides.empty() != d.overridesTopology.empty() || d.overridesTopology.size() > 20 ||
        d.overridesTopology.find_first_not_of("0123456789") != std::string::npos)
        return fail(error, "Dungeon room overrides need the topology hash of their layout");
    for (std::size_t i = 0; i < d.roomOverrides.size(); ++i) {
        const auto& o = d.roomOverrides[i];
        if (o.room >= unsigned(d.roomCount) || (i > 0 && o.room <= d.roomOverrides[i-1].room) ||
            (!o.tag.empty() && !validId(o.tag)) || (!o.type.empty() && !overridableRoomType(o.type)) ||
            (o.room == 0 && !o.type.empty()) || (o.tag.empty() && !o.clearProps && o.type.empty()))
            return fail(error, "Invalid dungeon room override for room " + std::to_string(o.room));
    }
    if (d.spawnRules.size() > 32) return fail(error, "Too many dungeon spawn rules");
    for (const auto& rule : d.spawnRules) {
        if (!assets.count(rule.prefabAssetId)) return fail(error, "Unknown dungeon spawn prefab: " + rule.prefabAssetId);
        if ((!rule.tag.empty() && !validId(rule.tag)) || (!rule.roomType.empty() && !knownRoomType(rule.roomType)) ||
            rule.count < 1 || rule.count > 4)
            return fail(error, "Invalid dungeon spawn rule for " + rule.prefabAssetId + " (tag ID, known room type, count 1..4)");
    }
    return true;
}

bool validWorld(const LevelWorld& world, const std::set<std::string>& assets, std::string& error) {
    if (world.kind == LevelWorldKind::Dungeon) {
        if (!world.heightmapAssetId.empty() || !world.featuresAssetId.empty()) return fail(error, "A dungeon world references no geo assets");
        if (world.landscape) return fail(error, "A dungeon world has no landscape");
        return validDungeon(world.dungeon, assets, error);
    }
    if (!assets.count(world.heightmapAssetId)) return fail(error, "Unknown world heightmap asset: " + world.heightmapAssetId);
    if (!world.featuresAssetId.empty() &&
        (!assets.count(world.featuresAssetId) || world.featuresAssetId == world.heightmapAssetId))
        return fail(error, "Invalid world features asset: " + world.featuresAssetId);
    if (world.grid < LevelWorld::minGrid || world.grid > LevelWorld::maxGrid ||
        !std::isfinite(world.worldSize) || world.worldSize < 0 || world.worldSize > 100000 ||
        (world.worldSize > 0 && world.worldSize < 1)) return fail(error, "Invalid world grid or size");
    if (world.landscape && !world.landscape->valid()) return fail(error, "Invalid world landscape");
    return true;
}

bool parseDungeon(const Json& value, LevelWorld& output) {
    // Optional members: "grandRooms", dungeonShares, "roomOverrides" and "spawnRules".
    if (!value.isObject()) return false;
    const bool hasOverrides = value.contains("roomOverrides"), hasRules = value.contains("spawnRules");
    std::vector<std::string> fields{"kind", "seed", "era", "gridWidth", "gridDepth", "roomCount", "loops", "largeRoomChance",
                                    "cellSize", "doorChance", "furnish", "ornate"};
    if (value.contains("grandRooms")) {
        fields.push_back("grandRooms");
        if (!integer(value.at("grandRooms"), 0, 8)) return false;
    }
    for (const auto& share : dungeonShares)
        if (value.contains(share.name)) {
            fields.push_back(share.name);
            if (!value.at(share.name).isNumber()) return false;
        }
    if (hasOverrides) fields.push_back("roomOverrides");
    if (hasRules) fields.push_back("spawnRules");
    if (value.size() != fields.size()) return false;
    for (const auto& field : fields) if (!value.contains(field)) return false;
    if (
        !integer(value.at("seed"), 0, std::numeric_limits<std::uint32_t>::max()) || !value.at("era").isString() ||
        !integer(value.at("gridWidth"), 2, 24) || !integer(value.at("gridDepth"), 2, 24) ||
        !integer(value.at("roomCount"), 2, 64) || !integer(value.at("loops"), 0, 64) ||
        !value.at("largeRoomChance").isNumber() || !value.at("cellSize").isNumber() || !value.at("doorChance").isNumber() ||
        !value.at("furnish").isBool() || !value.at("ornate").isBool()) return false;
    output = LevelWorld{};
    output.kind = LevelWorldKind::Dungeon;
    output.seed = static_cast<std::uint32_t>(value.at("seed").number);
    auto& d = output.dungeon;
    d.era = value.at("era").str;
    d.gridWidth = static_cast<int>(value.at("gridWidth").number);
    d.gridDepth = static_cast<int>(value.at("gridDepth").number);
    d.roomCount = static_cast<int>(value.at("roomCount").number);
    d.loops = static_cast<int>(value.at("loops").number);
    d.largeRoomChance = value.at("largeRoomChance").number;
    d.cellSize = value.at("cellSize").number;
    d.doorChance = value.at("doorChance").number;
    d.furnish = value.at("furnish").boolean;
    d.ornate = value.at("ornate").boolean;
    if (value.contains("grandRooms")) d.grandRooms = static_cast<int>(value.at("grandRooms").number);
    for (const auto& share : dungeonShares) if (value.contains(share.name)) d.*share.value = value.at(share.name).number;
    if (hasOverrides) {
        const auto& o = value.at("roomOverrides");
        if (!exactFields(o, {"topologyHash", "rooms"}) || !o.at("topologyHash").isString() || !o.at("rooms").isArray() ||
            o.at("rooms").size() > 64) return false;
        d.overridesTopology = o.at("topologyHash").str;
        for (const auto& room : o.at("rooms").arr) {
            const bool typed = room.isObject() && room.contains("type"); // optional, newer documents
            if (!(typed ? exactFields(room, {"room", "tag", "clearProps", "type"}) : exactFields(room, {"room", "tag", "clearProps"})) ||
                !integer(room.at("room"), 0, 63) ||
                (!room.at("tag").isNull() && !room.at("tag").isString()) || !room.at("clearProps").isBool() ||
                (typed && !room.at("type").isNull() && !room.at("type").isString())) return false;
            d.roomOverrides.push_back({static_cast<unsigned>(room.at("room").number), room.at("tag").asString(),
                                       room.at("clearProps").boolean, typed ? room.at("type").asString() : std::string{}});
        }
    }
    if (hasRules) {
        const auto& rules = value.at("spawnRules");
        if (!rules.isArray() || rules.size() > 32) return false;
        for (const auto& rule : rules.arr) {
            if (!exactFields(rule, {"tag", "roomType", "prefabAsset", "count"}) ||
                (!rule.at("tag").isNull() && !rule.at("tag").isString()) ||
                (!rule.at("roomType").isNull() && !rule.at("roomType").isString()) ||
                !rule.at("prefabAsset").isString() || !integer(rule.at("count"), 1, 4)) return false;
            d.spawnRules.push_back({rule.at("tag").asString(), rule.at("roomType").asString(), rule.at("prefabAsset").str,
                                    static_cast<int>(rule.at("count").number)});
        }
    }
    return true;
}

bool parseWorld(const Json& value, LevelWorld& output) {
    if (value.isObject() && value.contains("kind") && value.at("kind").asString() == "dungeon") return parseDungeon(value, output);
    if (!value.isObject()) return false;
    Json required = value; // "landscape" is optional
    if (required.obj.erase("landscape")) {
        LevelLandscape landscape;
        std::string ignored;
        if (!parseLevelLandscape(value.at("landscape"), landscape, ignored)) return false;
        output.landscape = landscape;
    }
    if (!exactFields(required, {"kind", "heightmapAsset", "featuresAsset", "seed", "grid", "worldSize"}) ||
        value.at("kind").asString() != "geo" || !value.at("heightmapAsset").isString() ||
        (!value.at("featuresAsset").isNull() && !value.at("featuresAsset").isString()) ||
        !integer(value.at("seed"), 0, std::numeric_limits<std::uint32_t>::max()) ||
        !integer(value.at("grid"), LevelWorld::minGrid, LevelWorld::maxGrid) ||
        (!value.at("worldSize").isNull() && !value.at("worldSize").isNumber())) return false;
    output.heightmapAssetId = value.at("heightmapAsset").str;
    output.featuresAssetId = value.at("featuresAsset").asString();
    output.seed = static_cast<std::uint32_t>(value.at("seed").number);
    output.grid = static_cast<int>(value.at("grid").number);
    output.worldSize = value.at("worldSize").isNull() ? 0 : value.at("worldSize").number;
    return value.at("featuresAsset").isNull() || !output.featuresAssetId.empty();
}

Json boolValue(bool value) { Json j; j.type = Json::Type::Bool; j.boolean = value; return j; }

Json worldJson(const LevelWorld& world) {
    Json result = objectValue();
    if (world.kind == LevelWorldKind::Dungeon) {
        const auto& d = world.dungeon;
        result.obj["kind"] = stringValue("dungeon");
        result.obj["seed"] = numberValue(world.seed);
        result.obj["era"] = stringValue(d.era);
        result.obj["gridWidth"] = numberValue(d.gridWidth);
        result.obj["gridDepth"] = numberValue(d.gridDepth);
        result.obj["roomCount"] = numberValue(d.roomCount);
        result.obj["loops"] = numberValue(d.loops);
        result.obj["largeRoomChance"] = numberValue(d.largeRoomChance);
        result.obj["cellSize"] = numberValue(d.cellSize);
        result.obj["doorChance"] = numberValue(d.doorChance);
        result.obj["furnish"] = boolValue(d.furnish);
        result.obj["ornate"] = boolValue(d.ornate);
        if (d.grandRooms > 0) result.obj["grandRooms"] = numberValue(d.grandRooms); // left out = as before
        for (const auto& share : dungeonShares) if (d.*share.value > 0) result.obj[share.name] = numberValue(d.*share.value);
        if (!d.roomOverrides.empty()) {
            Json rooms; rooms.type = Json::Type::Array;
            for (const auto& o : d.roomOverrides) {
                Json room = objectValue();
                room.obj["room"] = numberValue(o.room);
                room.obj["tag"] = o.tag.empty() ? Json{} : stringValue(o.tag);
                room.obj["clearProps"] = boolValue(o.clearProps);
                if (!o.type.empty()) room.obj["type"] = stringValue(o.type);
                rooms.arr.push_back(std::move(room));
            }
            Json overrides = objectValue();
            overrides.obj["topologyHash"] = stringValue(d.overridesTopology);
            overrides.obj["rooms"] = std::move(rooms);
            result.obj["roomOverrides"] = std::move(overrides);
        }
        if (!d.spawnRules.empty()) {
            Json rules; rules.type = Json::Type::Array;
            for (const auto& rule : d.spawnRules) {
                Json item = objectValue();
                item.obj["tag"] = rule.tag.empty() ? Json{} : stringValue(rule.tag);
                item.obj["roomType"] = rule.roomType.empty() ? Json{} : stringValue(rule.roomType);
                item.obj["prefabAsset"] = stringValue(rule.prefabAssetId);
                item.obj["count"] = numberValue(rule.count);
                rules.arr.push_back(std::move(item));
            }
            result.obj["spawnRules"] = std::move(rules);
        }
        return result;
    }
    result.obj["kind"] = stringValue("geo");
    result.obj["heightmapAsset"] = stringValue(world.heightmapAssetId);
    result.obj["featuresAsset"] = world.featuresAssetId.empty() ? Json{} : stringValue(world.featuresAssetId);
    result.obj["seed"] = numberValue(world.seed);
    result.obj["grid"] = numberValue(world.grid);
    result.obj["worldSize"] = world.worldSize > 0 ? numberValue(world.worldSize) : Json{};
    if (world.landscape) result.obj["landscape"] = levelLandscapeJson(*world.landscape);
    return result;
}

std::string asciiLower(std::string text) {
    for (char& c : text) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return text;
}
} // namespace

bool LevelContactMaterial::valid() const noexcept {
    return inRange(friction, 0., 1.) && inRange(bounce, 0., 1.);
}
Json levelContactMaterialJson(const LevelContactMaterial& material) {
    auto result = objectValue();
    result.obj["friction"] = numberValue(material.friction);
    result.obj["bounce"] = numberValue(material.bounce);
    return result;
}
bool parseLevelContactMaterial(const Json& value, LevelContactMaterial& output, std::string& error) {
    if (!exactFields(value, {"friction", "bounce"}) || !value.at("friction").isNumber() || !value.at("bounce").isNumber())
        return fail(error, "Material requires numeric friction and bounce");
    const LevelContactMaterial candidate{value.at("friction").number, value.at("bounce").number};
    if (!candidate.valid()) return fail(error, "Material coefficients must be finite and between 0 and 1");
    output = candidate;
    error.clear();
    return true;
}
const std::map<std::string, LevelContactMaterial>& builtinContactMaterials() {
    static const std::map<std::string, LevelContactMaterial> materials{
        {"wood",{.55,.3}}, {"metal",{.4,.15}}, {"rubber",{.9,.8}}, {"ice",{.025,.05}}};
    return materials;
}

bool LevelCollider::valid() const noexcept {
    if (!boundedVector(size, .1, 100.) || !boundedVector(offset, -100., 100.)) return false;
    if (shape == "box") return true;
    if (shape == "ball") return size[0] == size[1] && size[0] == size[2];
    if (shape == "cylinder") return size[0] == size[2];
    return shape == "capsule" && size[0] == size[2] && size[1] >= size[0];
}
Json levelColliderJson(const LevelCollider& collider) {
    auto result = objectValue();
    result.obj["shape"] = stringValue(collider.shape);
    result.obj["size"] = vectorJson(collider.size);
    result.obj["offset"] = vectorJson(collider.offset);
    return result;
}
bool parseLevelCollider(const Json& value, LevelCollider& output, std::string& error) {
    LevelCollider candidate;
    if (!exactFields(value, {"shape", "size", "offset"}) || !value.at("shape").isString() ||
        !parseVector(value.at("size"), candidate.size) || !parseVector(value.at("offset"), candidate.offset))
        return fail(error, "Collider requires shape, size and offset (three metres each)");
    candidate.shape = value.at("shape").str;
    if (!candidate.valid()) return fail(error, "Collider: box/ball/capsule/cylinder, size 0.1..100 m, offset -100..100 m; round X=Z, ball X=Y=Z, capsule Y>=X");
    output = candidate;
    error.clear();
    return true;
}

bool LevelBodyProperties::valid() const noexcept {
    return inRange(mass, .05, 1000.) && inRange(bounce, 0., 1.) && inRange(friction, 0., 1.);
}
Json levelBodyPropertiesJson(const LevelBodyProperties& properties) {
    auto result = objectValue();
    result.obj["mass"] = numberValue(properties.mass);
    result.obj["bounce"] = numberValue(properties.bounce);
    result.obj["friction"] = numberValue(properties.friction);
    Json ccd; ccd.type = Json::Type::Bool; ccd.boolean = properties.continuousCollision;
    result.obj["ccd"] = ccd;
    return result;
}
bool parseLevelBodyProperties(const Json& value, LevelBodyProperties& output, std::string& error) {
    if (!exactFields(value, {"mass", "bounce", "friction", "ccd"}) ||
        !value.at("mass").isNumber() || !value.at("bounce").isNumber() ||
        !value.at("friction").isNumber() || !value.at("ccd").isBool())
        return fail(error, "Body properties require mass, bounce, friction and boolean ccd");
    LevelBodyProperties candidate{value.at("mass").number, value.at("bounce").number,
        value.at("friction").number, value.at("ccd").boolean};
    if (!candidate.valid()) return fail(error, "Body properties: mass 0.05..1000 kg, bounce and friction 0..1");
    output = candidate;
    error.clear();
    return true;
}

bool LevelGenerators::add(std::string id, int version, LevelGenerator generator, std::string& error) {
    error.clear();
    if (!validId(id) || version < 1 || !generator) return fail(error, "Invalid level generator registration");
    if (entries_.count(id)) return fail(error, "Duplicate level generator: " + id);
    entries_.emplace(std::move(id), Entry{version, std::move(generator)});
    return true;
}
const LevelGenerator* LevelGenerators::find(const std::string& id, int version) const noexcept {
    const auto found = entries_.find(id);
    return found == entries_.end() || found->second.version != version ? nullptr : &found->second.generator;
}

bool LevelMotor::valid() const noexcept {
    return std::isfinite(speedDegreesPerSecond) && speedDegreesPerSecond >= -360. && speedDegreesPerSecond <= 360.
        && std::isfinite(maxTorque) && maxTorque >= .01 && maxTorque <= 100000.;
}

Json levelMotorJson(const std::optional<LevelMotor>& motor) {
    if (!motor) return {};
    auto value = objectValue();
    value.obj["speedDegreesPerSecond"] = numberValue(motor->speedDegreesPerSecond);
    value.obj["maxTorque"] = numberValue(motor->maxTorque);
    return value;
}

bool parseLevelMotor(const Json& value, std::optional<LevelMotor>& output, std::string& error) {
    error.clear();
    if (value.isNull()) { output.reset(); return true; }
    if (!exactFields(value, {"speedDegreesPerSecond","maxTorque"}) ||
        !value.at("speedDegreesPerSecond").isNumber() || !value.at("maxTorque").isNumber())
        return fail(error, "Motor must be null or contain speedDegreesPerSecond and maxTorque");
    LevelMotor candidate{value.at("speedDegreesPerSecond").number, value.at("maxTorque").number};
    if (!candidate.valid()) return fail(error, "Motor speed must be -360..360 degrees/s and maxTorque .01..100000 N*m");
    output = candidate;
    return true;
}

bool LevelSliderMotor::valid() const noexcept {
    return std::isfinite(speedMetersPerSecond) && speedMetersPerSecond >= -20. && speedMetersPerSecond <= 20.
        && std::isfinite(maxForce) && maxForce >= .01 && maxForce <= 100000.;
}

Json levelSliderMotorJson(const std::optional<LevelSliderMotor>& motor) {
    if (!motor) return {};
    auto value = objectValue();
    value.obj["speedMetersPerSecond"] = numberValue(motor->speedMetersPerSecond);
    value.obj["maxForce"] = numberValue(motor->maxForce);
    return value;
}

bool parseLevelSliderMotor(const Json& value, std::optional<LevelSliderMotor>& output, std::string& error) {
    error.clear();
    if (value.isNull()) { output.reset(); return true; }
    if (!exactFields(value, {"speedMetersPerSecond","maxForce"}) ||
        !value.at("speedMetersPerSecond").isNumber() || !value.at("maxForce").isNumber())
        return fail(error, "Slider motor must be null or contain speedMetersPerSecond and maxForce");
    LevelSliderMotor candidate{value.at("speedMetersPerSecond").number, value.at("maxForce").number};
    if (!candidate.valid()) return fail(error, "Slider speed must be -20..20 m/s and maxForce .01..100000 N");
    output = candidate;
    return true;
}

Json levelServoJson(const std::optional<LevelServo>& servo) {
    if (!servo) return {};
    auto value = objectValue();
    value.obj["target"] = numberValue(servo->target);
    value.obj["maxSpeed"] = numberValue(servo->maxSpeed);
    value.obj["maxEffort"] = numberValue(servo->maxEffort);
    Json actions; actions.type = Json::Type::Array;
    for (const auto& action : servo->actions) {
        auto item = objectValue();
        item.obj["trigger"] = stringValue(action.trigger);
        item.obj["phase"] = stringValue(action.phase);
        item.obj["target"] = numberValue(action.target);
        actions.arr.push_back(std::move(item));
    }
    value.obj["actions"] = std::move(actions);
    return value;
}

bool parseLevelServo(const Json& value, std::optional<LevelServo>& output, std::string& error) {
    error.clear();
    if (value.isNull()) { output.reset(); return true; }
    if (!value.isObject()) return fail(error, "Servo must be an object or null");
    auto required = value; required.obj.erase("actions");
    if (!exactFields(required, {"target","maxSpeed","maxEffort"}) ||
        !value.at("target").isNumber() || !value.at("maxSpeed").isNumber() || !value.at("maxEffort").isNumber())
        return fail(error, "Servo requires target, maxSpeed and maxEffort");
    LevelServo candidate{value.at("target").number,value.at("maxSpeed").number,value.at("maxEffort").number,{}};
    if (!inRange(candidate.target,-1000.,1000.) || !inRange(candidate.maxSpeed,.01,360.) ||
        !inRange(candidate.maxEffort,.01,100000.)) return fail(error, "Invalid servo values");
    if (value.contains("actions")) {
        const auto& actions = value.at("actions");
        if (!actions.isArray() || actions.size() > maxServoActions) return fail(error, "Servo actions must be an array of at most 32 rules");
        for (const auto& item : actions.arr) {
            if (!exactFields(item,{"trigger","phase","target"}) || !item.at("trigger").isString() ||
                !item.at("phase").isString() || !item.at("target").isNumber() ||
                !validId(item.at("trigger").str) || (item.at("phase").str!="enter" && item.at("phase").str!="exit") ||
                !inRange(item.at("target").number,-1000.,1000.)) return fail(error, "Invalid servo action");
            candidate.actions.push_back({item.at("trigger").str,item.at("phase").str,item.at("target").number});
        }
    }
    output = std::move(candidate);
    return true;
}

bool validateServo(const LevelJoint& joint, const LevelServo& servo, std::string& error) {
    if (joint.kind != "hinge" && joint.kind != "slider") return fail(error, "Only hinge and slider connections accept servos");
    const bool linear = joint.kind == "slider";
    double lower = linear ? -1000. : -179., upper = linear ? 1000. : 179.;
    if (linear && joint.travelMeters) { lower=(*joint.travelMeters)[0]; upper=(*joint.travelMeters)[1]; }
    if (!linear && joint.limitDegrees) { lower=-*joint.limitDegrees; upper=*joint.limitDegrees; }
    if (!inRange(servo.target,lower,upper) || !inRange(servo.maxSpeed,.01,linear ? 20. : 360.) ||
        !inRange(servo.maxEffort,.01,100000.) || servo.actions.size() > maxServoActions)
        return fail(error, "Servo target, speed or effort outside joint limits");
    std::set<std::pair<std::string,std::string>> rules;
    for (const auto& action : servo.actions)
        if (!validId(action.trigger) || (action.phase!="enter" && action.phase!="exit") ||
            !inRange(action.target,lower,upper) || !rules.emplace(action.trigger,action.phase).second)
            return fail(error, "Invalid or duplicate servo action");
    return true;
}

bool LevelSpring::valid() const noexcept {
    return inRange(stiffnessNewtonsPerMeter,0.,100000.) && inRange(dampingNewtonSecondsPerMeter,0.,100000.)
        // Reject a positive double that would underflow to a zero solver coefficient.
        && (float(stiffnessNewtonsPerMeter)>0.f || float(dampingNewtonSecondsPerMeter)>0.f)
        && inRange(equilibriumMeters,-1000.,1000.);
}

Json levelSpringJson(const LevelSpring& spring) {
    auto result = objectValue();
    result.obj["stiffnessNewtonsPerMeter"] = numberValue(spring.stiffnessNewtonsPerMeter);
    result.obj["dampingNewtonSecondsPerMeter"] = numberValue(spring.dampingNewtonSecondsPerMeter);
    result.obj["equilibriumMeters"] = numberValue(spring.equilibriumMeters);
    return result;
}

bool parseLevelSpring(const Json& value, LevelSpring& output, std::string& error) {
    if (!exactFields(value, {"stiffnessNewtonsPerMeter","dampingNewtonSecondsPerMeter","equilibriumMeters"})
        || !value.at("stiffnessNewtonsPerMeter").isNumber() || !value.at("dampingNewtonSecondsPerMeter").isNumber()
        || !value.at("equilibriumMeters").isNumber()) return fail(error, "Spring requires stiffness, damping and equilibrium in SI units");
    LevelSpring candidate{value.at("stiffnessNewtonsPerMeter").number,value.at("dampingNewtonSecondsPerMeter").number,value.at("equilibriumMeters").number};
    if (!candidate.valid()) return fail(error, "Spring coefficients 0..100000 (at least one positive), equilibrium -1000..1000 m");
    output = candidate;
    return true;
}

bool LevelBreakLimits::valid() const noexcept {
    return (forceNewtons || torqueNewtonMeters)
        && (!forceNewtons || inRange(*forceNewtons,.01,100000000.))
        && (!torqueNewtonMeters || inRange(*torqueNewtonMeters,.01,100000000.));
}
Json levelBreakLimitsJson(const std::optional<LevelBreakLimits>& limits) {
    if (!limits) return Json{};
    auto result=objectValue();
    if (limits->forceNewtons) result.obj["forceNewtons"]=numberValue(*limits->forceNewtons);
    if (limits->torqueNewtonMeters) result.obj["torqueNewtonMeters"]=numberValue(*limits->torqueNewtonMeters);
    return result;
}
bool parseLevelBreakLimits(const Json& value, std::optional<LevelBreakLimits>& output, std::string& error) {
    if (value.isNull()) { output.reset(); return true; }
    if (!value.isObject() || value.size()>2) return fail(error,"Invalid breakLimits object");
    LevelBreakLimits limits;
    for (const auto& member:value.obj) {
        if (!member.second.isNumber()) return fail(error,"Break thresholds must be numbers");
        if (member.first=="forceNewtons") limits.forceNewtons=member.second.number;
        else if (member.first=="torqueNewtonMeters") limits.torqueNewtonMeters=member.second.number;
        else return fail(error,"Unknown break threshold");
    }
    if (!limits.valid()) return fail(error,"Break needs at least one threshold in 0.01..100000000 N or Nm");
    output=limits;
    return true;
}

namespace {
bool validJoint(const LevelJoint& joint, std::string& error) {
    if (!validId(joint.id) || !validId(joint.a) || !validId(joint.b) || joint.a == joint.b)
        return fail(error, "Invalid joint identity or endpoints");
    if (joint.pivotOffset && !boundedVector(*joint.pivotOffset, -1000000.0, 1000000.0))
        return fail(error, "Joint pivotOffset must contain three finite numbers within +/-1000000 metres");
    if (joint.breakLimits && !joint.breakLimits->valid()) return fail(error,"Invalid break thresholds");
    if (joint.spring && joint.kind != "spring") return fail(error, "Only spring joints accept spring settings");
    if (joint.kind == "fixed" || joint.kind == "ball") {
        if (joint.axis != "z" || joint.limitDegrees || joint.motor || joint.travelMeters || joint.sliderMotor || joint.servo)
            return fail(error, "Fixed and ball joints cannot specify an axis, limit, motor or servo");
    } else if (joint.kind == "hinge") {
        if (joint.travelMeters || joint.sliderMotor) return fail(error, "Hinges cannot specify slider settings");
        if (joint.axis != "x" && joint.axis != "y" && joint.axis != "z")
            return fail(error, "Hinge axis must be x, y or z");
        if (joint.motor && !joint.motor->valid()) return fail(error, "Invalid hinge motor settings");
        if (joint.limitDegrees && !inRange(*joint.limitDegrees, 1, 179))
            return fail(error, "Hinge limit must be between 1 and 179 degrees");
    } else if (joint.kind == "slider" || joint.kind == "spring") {
        if (joint.axis != "x" && joint.axis != "y" && joint.axis != "z")
            return fail(error, "Slider/spring axis must be x, y or z");
        if (joint.limitDegrees || joint.motor) return fail(error, "Sliders/springs cannot specify hinge settings");
        if (joint.sliderMotor && !joint.sliderMotor->valid()) return fail(error, "Invalid slider motor settings");
        if (joint.kind == "spring" && (!joint.spring || !joint.spring->valid() || joint.sliderMotor || joint.servo))
            return fail(error, "Spring requires valid passive spring settings, no motor or servo");
        if (joint.travelMeters) {
            const auto& travel = *joint.travelMeters;
            if (!inRange(travel[0], -1000., 0.) || !inRange(travel[1], 0., 1000.) || travel[1]-travel[0] < .01)
                return fail(error, "Slider/spring travel must include zero within +/-1000 m, with at least .01 m of travel");
            if (joint.spring && (joint.spring->equilibriumMeters<travel[0] || joint.spring->equilibriumMeters>travel[1]))
                return fail(error, "Spring equilibrium must be within travel");
        }
    } else return fail(error, "Joint kind must be fixed, hinge, slider, ball or spring");
    if (joint.servo && (joint.motor || joint.sliderMotor || !validateServo(joint,*joint.servo,error))) {
        if (joint.motor || joint.sliderMotor) return fail(error, "A servo and a velocity motor cannot be active simultaneously");
        return false;
    }
    return true;
}
}

Json levelJointJson(const LevelJoint& joint) {
    Json value = objectValue();
    value.obj["id"] = stringValue(joint.id);
    value.obj["a"] = stringValue(joint.a);
    value.obj["b"] = stringValue(joint.b);
    value.obj["kind"] = stringValue(joint.kind);
    value.obj["axis"] = stringValue(joint.axis);
    value.obj["limitDegrees"] = joint.limitDegrees ? numberValue(*joint.limitDegrees) : Json{};
    if (joint.pivotOffset) value.obj["pivotOffset"] = vectorJson(*joint.pivotOffset);
    if (joint.motor) value.obj["motor"] = levelMotorJson(joint.motor);
    if (joint.travelMeters) {
        Json travel; travel.type = Json::Type::Array;
        for (const auto endpoint : *joint.travelMeters) travel.arr.push_back(numberValue(endpoint));
        value.obj["travelMeters"] = std::move(travel);
    }
    if (joint.sliderMotor) value.obj["sliderMotor"] = levelSliderMotorJson(joint.sliderMotor);
    if (joint.servo) value.obj["servo"] = levelServoJson(joint.servo);
    if (joint.spring) value.obj["spring"] = levelSpringJson(*joint.spring);
    if (joint.breakLimits) value.obj["breakLimits"] = levelBreakLimitsJson(joint.breakLimits);
    return value;
}

bool parseLevelJoint(const Json& value, LevelJoint& output, std::string& error) {
    error.clear();
    // Strip only the known optional fields before checking the required
    // keys; this accepts old documents and rejects arbitrary extra keys.
    if (!value.isObject() || value.size() > 13) return fail(error, "Invalid joint document fields");
    auto required = value;
    required.obj.erase("pivotOffset"); required.obj.erase("motor");
    required.obj.erase("travelMeters"); required.obj.erase("sliderMotor"); required.obj.erase("servo"); required.obj.erase("spring"); required.obj.erase("breakLimits");
    if (!exactFields(required, {"id","a","b","kind","axis","limitDegrees"}) ||
        !value.at("id").isString() || !value.at("a").isString() || !value.at("b").isString() ||
        !value.at("kind").isString() || !value.at("axis").isString() ||
        (!value.at("limitDegrees").isNull() && !value.at("limitDegrees").isNumber()))
        return fail(error, "Invalid joint document fields");
    LevelJoint candidate{value.at("id").str, value.at("a").str, value.at("b").str,
        value.at("kind").str, value.at("axis").str, {}, {}, {}, {}, {}, {}, {}, {}};
    if (value.at("limitDegrees").isNumber()) candidate.limitDegrees = value.at("limitDegrees").number;
    if (value.contains("pivotOffset")) {
        std::array<double,3> offset{};
        if (!parseVector(value.at("pivotOffset"), offset)) return fail(error, "Invalid joint pivotOffset");
        candidate.pivotOffset = offset;
    }
    if (value.contains("motor") && !parseLevelMotor(value.at("motor"), candidate.motor, error)) return false;
    if (value.contains("travelMeters") && !value.at("travelMeters").isNull()) {
        const auto& travel = value.at("travelMeters");
        if (!travel.isArray() || travel.size() != 2 || !travel[0].isNumber() || !travel[1].isNumber())
            return fail(error, "travelMeters must be null or [lower, upper]");
        candidate.travelMeters = std::array<double,2>{travel[0].number,travel[1].number};
    }
    if (value.contains("sliderMotor") && !parseLevelSliderMotor(value.at("sliderMotor"), candidate.sliderMotor, error)) return false;
    if (value.contains("servo") && !parseLevelServo(value.at("servo"),candidate.servo,error)) return false;
    if (value.contains("spring")) { LevelSpring spring; if (!parseLevelSpring(value.at("spring"),spring,error)) return false; candidate.spring = spring; }
    if (value.contains("breakLimits") && !parseLevelBreakLimits(value.at("breakLimits"),candidate.breakLimits,error)) return false;
    if (!validJoint(candidate, error)) return false;
    output = std::move(candidate);
    return true;
}

bool validateLevel(const LevelDocument& level, const Manifest& manifest, std::string& error) {
    error.clear();
    if (!validateManifest(manifest, error)) return false;
    if (level.formatVersion != LevelDocument::currentFormatVersion || !validId(level.id) || !modeName(level.mode))
        return fail(error, "Invalid level version, ID or mode");
    if (level.authored.size() > maxPlacements || level.overrides.size() > maxPlacements)
        return fail(error, "Too many level placements or overrides");
    if ((level.mode == LevelMode::Authored && (level.generator || !level.overrides.empty())) ||
        (level.mode != LevelMode::Authored && !level.generator) ||
        (level.mode == LevelMode::Procedural && (!level.authored.empty() || !level.overrides.empty())))
        return fail(error, "Level mode does not match generator/authored/override data");
    if (level.generator) {
        const auto& generator = *level.generator;
        std::size_t count = 0;
        if (!validId(generator.id) || generator.version < 1 || !generator.parameters.isObject() ||
            !validParameters(generator.parameters, 0, count))
            return fail(error, "Invalid level generator specification");
    }
    const auto assets = assetIds(manifest);
    if (level.world && !validWorld(*level.world, assets, error)) return false;
    if (level.ambience && !level.ambience->valid()) return fail(error, "Invalid level ambience");
    std::set<std::string> ids, targets;
    for (const auto& placement : level.authored) {
        if (!validPlacement(placement, assets, error)) return false;
        if (!ids.insert(placement.id).second) return fail(error, "Duplicate authored placement: " + placement.id);
    }
    if (level.materialPresets.size() > 64) return fail(error, "Too many custom material presets");
    for (const auto& entry : level.materialPresets)
        if (!validId(entry.first) || builtinContactMaterials().count(entry.first) || !entry.second.valid())
            return fail(error, "Invalid or reserved material preset ID: " + entry.first);
    if (level.joints.size() > maxLevelJoints) return fail(error, "Too many level joints");
    std::set<std::string> jointIds;
    std::set<std::pair<std::string, std::string>> pairs;
    for (const auto& joint : level.joints) {
        if (!validJoint(joint, error)) return false;
        if (!ids.count(joint.a) || !ids.count(joint.b))
            return fail(error, "Joint endpoints must be authored placements: " + joint.id);
        if (joint.servo) for (const auto& rule : joint.servo->actions)
            if (!ids.count(rule.trigger)) return fail(error, "Servo action trigger must be an authored placement: " + rule.trigger);
        if (!jointIds.insert(joint.id).second ||
            !pairs.insert(std::minmax(joint.a, joint.b)).second)
            return fail(error, "Duplicate joint ID or connection: " + joint.id);
    }
    if (!level.logic.empty() && !validateLevelLogic(level.logic, ids, jointIds, error)) return false;
    for (const auto& change : level.overrides) {
        if (!validId(change.targetId) || !targets.insert(change.targetId).second || ids.count(change.targetId))
            return fail(error, "Invalid or duplicate generated override target: " + change.targetId);
        if (change.replacement) {
            if (change.replacement->id != change.targetId)
                return fail(error, "Generated replacement must preserve its ID: " + change.targetId);
            if (!validPlacement(*change.replacement, assets, error)) return false;
        }
    }
    return true;
}

bool encodeLevel(const LevelDocument& level, const Manifest& manifest,
                 std::string& output, std::string& error) {
    if (!validateLevel(level, manifest, error)) return false;
    Json root = objectValue(), authored = arrayValue(), overrides = arrayValue(), generator;
    for (const auto& placement : level.authored) authored.arr.push_back(placementJson(placement));
    for (const auto& change : level.overrides) {
        Json value = objectValue();
        value.obj["targetId"] = stringValue(change.targetId);
        value.obj["replacement"] = change.replacement ? placementJson(*change.replacement) : Json{};
        overrides.arr.push_back(std::move(value));
    }
    if (level.generator) {
        generator = objectValue();
        generator.obj["id"] = stringValue(level.generator->id);
        generator.obj["version"] = numberValue(level.generator->version);
        generator.obj["seed"] = numberValue(level.generator->seed);
        generator.obj["parameters"] = level.generator->parameters;
    }
    root.obj["formatVersion"] = numberValue(level.formatVersion);
    root.obj["id"] = stringValue(level.id);
    root.obj["mode"] = stringValue(modeName(level.mode));
    root.obj["authored"] = std::move(authored);
    root.obj["generator"] = std::move(generator);
    root.obj["overrides"] = std::move(overrides);
    root.obj["world"] = level.world ? worldJson(*level.world) : Json{};
    if (level.camera != LevelCamera::Behind) root.obj["camera"] = stringValue(levelCameraName(level.camera));
    if (level.ambience) root.obj["ambience"] = levelAmbienceJson(*level.ambience);
    if (!level.materialPresets.empty()) {
        auto presets = objectValue();
        for (const auto& entry : level.materialPresets) presets.obj[entry.first] = levelContactMaterialJson(entry.second);
        root.obj["materialPresets"] = std::move(presets);
    }
    if (!level.joints.empty()) {
        auto joints = arrayValue();
        for (const auto& joint : level.joints) joints.arr.push_back(levelJointJson(joint));
        root.obj["joints"] = std::move(joints);
    }
    if (!level.logic.empty()) root.obj["logic"] = levelLogicJson(level.logic);
    auto candidate = fuhglgraphics::io::writeJson(root) + "\n";
    if (candidate.size() > maxLevelBytes) return fail(error, "Level document exceeds 1 MiB");
    output = std::move(candidate);
    return true;
}

bool validLevelWeather(const std::string& name) noexcept {
    return name == "clear" || name == "cloudy" || name == "rain" || name == "storm";
}

bool LevelAmbience::valid() const noexcept {
    return validLevelWeather(weather) && std::isfinite(timeOfDay) && timeOfDay >= 0 && timeOfDay <= 24 &&
        std::isfinite(wind) && wind >= 0 && wind <= 1;
}

Json levelAmbienceJson(const LevelAmbience& ambience) {
    auto value = objectValue();
    value.obj["weather"] = stringValue(ambience.weather);
    value.obj["timeOfDay"] = numberValue(ambience.timeOfDay);
    value.obj["wind"] = numberValue(ambience.wind);
    return value;
}

bool parseLevelAmbience(const Json& value, LevelAmbience& output, std::string& error) {
    if (!exactFields(value, {"weather", "timeOfDay", "wind"}) || !value.at("weather").isString() ||
        !value.at("timeOfDay").isNumber() || !value.at("wind").isNumber())
        return fail(error, "Ambience requires weather, timeOfDay and wind");
    LevelAmbience candidate;
    candidate.weather = value.at("weather").str;
    candidate.timeOfDay = value.at("timeOfDay").number;
    candidate.wind = value.at("wind").number;
    if (!candidate.valid()) return fail(error, "Ambience: weather clear, cloudy, rain or storm; timeOfDay 0..24 hours; wind 0..1");
    output = candidate;
    return true;
}

const char* levelCameraName(LevelCamera camera) noexcept {
    switch (camera) {
    case LevelCamera::Above: return "above";
    case LevelCamera::Eyes: return "eyes";
    default: return "behind";
    }
}

bool parseLevelCamera(const std::string& name, LevelCamera& camera) noexcept {
    if (name == "behind") camera = LevelCamera::Behind;
    else if (name == "above") camera = LevelCamera::Above;
    else if (name == "eyes") camera = LevelCamera::Eyes;
    else return false;
    return true;
}

bool decodeLevel(const std::string& json, const Manifest& manifest,
                 LevelDocument& output, std::string& error) {
    error.clear();
    if (json.size() > maxLevelBytes) return fail(error, "Level document exceeds 1 MiB");
    Json root;
    if (!fuhglgraphics::io::parseJson(json, root, &error) || !uniqueObjectKeys(json, error)) return false;
    LevelDocument candidate;
    // v1 has no "world" member; it is migrated in memory and saved as v2.
    const bool legacy = integer(root.at("formatVersion"), 1, 1);
    // Optional "camera" (v2 only): validated, then dropped so exactFields sees the base set.
    if (!legacy && root.isObject() && root.contains("camera")) {
        if (!root.at("camera").isString() || !parseLevelCamera(root.at("camera").str, candidate.camera))
            return fail(error, "Invalid level camera (behind, above or eyes)");
        root.obj.erase("camera");
    }
    // Optional "ambience" (v2 only): strict, then dropped like "camera".
    if (!legacy && root.isObject() && root.contains("ambience")) {
        LevelAmbience ambience;
        if (!parseLevelAmbience(root.at("ambience"), ambience, error)) return false;
        candidate.ambience = ambience;
        root.obj.erase("ambience");
    }
    if (!legacy && root.isObject() && root.contains("materialPresets")) {
        const auto& presets = root.at("materialPresets");
        if (!presets.isObject() || presets.size() > 64) return fail(error, "Invalid custom material presets");
        for (const auto& entry : presets.obj) {
            LevelContactMaterial material;
            if (!parseLevelContactMaterial(entry.second, material, error)) return false;
            candidate.materialPresets.emplace(entry.first, material);
        }
        root.obj.erase("materialPresets");
    }
    if (!legacy && root.isObject() && root.contains("joints")) {
        const auto& joints = root.at("joints");
        if (!joints.isArray() || joints.arr.size() > maxLevelJoints)
            return fail(error, "Invalid level joints array");
        for (const auto& value : joints.arr) {
            LevelJoint joint;
            if (!parseLevelJoint(value, joint, error)) return false;
            candidate.joints.push_back(std::move(joint));
        }
        root.obj.erase("joints");
    }
    if (!legacy && root.isObject() && root.contains("logic")) {
        if (!parseLevelLogic(root.at("logic"), candidate.logic, error)) return false;
        root.obj.erase("logic");
    }
    if (!(legacy ? exactFields(root, {"formatVersion", "id", "mode", "authored", "generator", "overrides"})
                 : exactFields(root, {"formatVersion", "id", "mode", "authored", "generator", "overrides", "world"})) ||
        !(legacy || integer(root.at("formatVersion"), LevelDocument::currentFormatVersion, LevelDocument::currentFormatVersion)) ||
        !root.at("id").isString() || !parseMode(root.at("mode"), candidate.mode) ||
        !root.at("authored").isArray() || !root.at("overrides").isArray() ||
        root.at("authored").arr.size() > maxPlacements || root.at("overrides").arr.size() > maxPlacements)
        return fail(error, "Invalid level document fields or version");
    candidate.id = root.at("id").str;
    if (!legacy && !root.at("world").isNull()) {
        LevelWorld world;
        if (!parseWorld(root.at("world"), world)) return fail(error, "Invalid world document");
        candidate.world = std::move(world);
    }
    const auto& generator = root.at("generator");
    if (!generator.isNull()) {
        if (!exactFields(generator, {"id", "version", "seed", "parameters"}) ||
            !generator.at("id").isString() ||
            !integer(generator.at("version"), 1, std::numeric_limits<int>::max()) ||
            !integer(generator.at("seed"), 0, std::numeric_limits<std::uint32_t>::max()) ||
            !generator.at("parameters").isObject()) return fail(error, "Invalid generator document");
        candidate.generator = LevelGeneratorSpec{generator.at("id").str,
            static_cast<int>(generator.at("version").number),
            static_cast<std::uint32_t>(generator.at("seed").number), generator.at("parameters")};
    }
    for (const auto& value : root.at("authored").arr) {
        LevelPlacement placement;
        if (!parsePlacement(value, placement)) return fail(error, "Invalid authored placement");
        candidate.authored.push_back(std::move(placement));
    }
    for (const auto& value : root.at("overrides").arr) {
        if (!exactFields(value, {"targetId", "replacement"}) || !value.at("targetId").isString())
            return fail(error, "Invalid generated override");
        GeneratedOverride change;
        change.targetId = value.at("targetId").str;
        if (!value.at("replacement").isNull()) {
            LevelPlacement placement;
            if (!parsePlacement(value.at("replacement"), placement)) return fail(error, "Invalid generated replacement");
            change.replacement = std::move(placement);
        }
        candidate.overrides.push_back(std::move(change));
    }
    if (!validateLevel(candidate, manifest, error)) return false;
    output = std::move(candidate);
    return true;
}

bool loadLevel(const std::filesystem::path& root, const std::string& relativePath,
               const Manifest& manifest, LevelDocument& output, std::string& error) {
    std::string json;
    return readProjectDocument(root, relativePath, maxLevelBytes, json, error) &&
        decodeLevel(json, manifest, output, error);
}
bool saveLevel(const std::filesystem::path& root, const std::string& relativePath,
               const LevelDocument& level, const Manifest& manifest, std::string& error) {
    std::string json;
    if (!encodeLevel(level, manifest, json, error)) return false;
    const auto lowercase = asciiLower(relativePath);
    if (lowercase == "project.json" || lowercase.size() < 5 ||
        lowercase.compare(lowercase.size() - 5, 5, ".json") != 0)
        return fail(error, "Level save target must be a separate JSON document");
    for (const auto& asset : manifest.assets)
        if (asciiLower(asset.path) == lowercase)
            return fail(error, "Cannot overwrite a manifest asset with a level document");
    return writeProjectDocument(root, relativePath, json, error);
}
bool loadStartLevel(const std::filesystem::path& root, const Manifest& manifest,
                    LevelDocument& output, std::string& error) {
    if (!validateManifest(manifest, error)) return false;
    if (manifest.startLevel.empty()) return fail(error, "Project has no start level");
    return loadLevel(root, manifest.startLevel, manifest, output, error);
}

bool resolveLevel(const LevelDocument& level, const Manifest& manifest,
                  const LevelGenerators& generators, std::vector<LevelPlacement>& output,
                  std::string& error) {
    if (!validateLevel(level, manifest, error)) return false;
    std::vector<LevelPlacement> generated, candidate;
    if (level.generator) {
        const auto* generator = generators.find(level.generator->id, level.generator->version);
        if (!generator) return fail(error, "Unknown level generator or version: " + level.generator->id);
        try {
            if (!(*generator)(*level.generator, generated, error)) {
                if (error.empty()) error = "Level generator failed: " + level.generator->id;
                return false;
            }
        } catch (const std::exception& exception) {
            return fail(error, std::string("Level generator failed: ") + exception.what());
        } catch (...) {
            return fail(error, "Level generator failed");
        }
        if (generated.size() > maxPlacements) return fail(error, "Generator emitted too many placements");
    }
    const auto assets = assetIds(manifest);
    std::map<std::string, const GeneratedOverride*> changes;
    std::set<std::string> ids;
    for (const auto& change : level.overrides) changes.emplace(change.targetId, &change);
    for (auto& placement : generated) {
        if (!validPlacement(placement, assets, error)) return false;
        if (!ids.insert(placement.id).second) return fail(error, "Duplicate generated placement: " + placement.id);
        const auto change = changes.find(placement.id);
        if (change == changes.end()) candidate.push_back(std::move(placement));
        else {
            if (change->second->replacement) candidate.push_back(*change->second->replacement);
            changes.erase(change);
        }
    }
    if (!changes.empty()) return fail(error, "Unknown generated override target: " + changes.begin()->first);
    for (const auto& placement : level.authored) {
        // IDs stay reserved even when a generated placement is suppressed.
        if (!ids.insert(placement.id).second) return fail(error, "Authored/generated placement ID collision: " + placement.id);
        candidate.push_back(placement);
    }
    if (candidate.size() > maxPlacements) return fail(error, "Resolved level exceeds placement limit");
    output = std::move(candidate);
    error.clear();
    return true;
}

} // namespace fuhgame::project

#include <fuhgame/project/field_mesh.hpp>
#include <fuhgame/project/level_scene.hpp>
#include <fuhgame/runtime/level_entity_query.hpp>
#include <fuhgame/project/level_world.hpp>
#include <fuhgame/project/game_components.hpp>
#include <fuhglgraphics/procedural/foliage.hpp>
#include <fuhglgraphics/scene/node.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace fs = std::filesystem;
namespace scene = fuhglgraphics::scene;
using namespace fuhgame;
using namespace fuhgame::project;
using fuhglgraphics::io::Json;

namespace {
struct TemporaryProject {
    fs::path directory;
    ~TemporaryProject() { if (!directory.empty()) { std::error_code ignored; fs::remove_all(directory, ignored); } }
    bool create() {
        for (int attempt = 0; attempt < 100; ++attempt) {
            auto path = fs::temp_directory_path() / ("fuhgame-level-test-" + std::to_string(attempt));
            std::error_code error;
            if (fs::create_directory(path, error)) { directory = path; return true; }
            if (error && error != std::errc::file_exists) return false;
        }
        return false;
    }
};
Json json(const char* text) {
    Json result;
    if (!fuhglgraphics::io::parseJson(text, result)) throw std::runtime_error("Invalid test JSON");
    return result;
}
bool check(bool condition, const char* message, const std::string& error) {
    if (!condition) std::cerr << message << ": " << error << '\n';
    return condition;
}
LevelPlacement placement(std::string id, double x) {
    LevelPlacement value;
    value.id = std::move(id);
    value.prefabAssetId = "marker";
    value.transform.translation[0] = x;
    return value;
}
bool write(const fs::path& path, const std::string& data) {
    std::ofstream out(path, std::ios::binary);
    out << data;
    return bool(out);
}
} // namespace

int main() {
    TemporaryProject temporary;
    if (!temporary.create()) return 1;
    const auto root = temporary.directory / "project";
    fs::create_directories(root / "levels");
    fs::create_directories(root / "prefabs");
    Manifest manifest;
    manifest.projectId = "level-test";
    manifest.name = "Level test";
    manifest.engineVersion = "0.1.0";
    manifest.startLevel = "levels/start.json";
    manifest.assets = {{"marker", "prefabs/marker.json"}, {"large", "prefabs/large.json"},
                       {"fail", "prefabs/fail.json"}, {"missing", "prefabs/missing.json"}};
    std::string error, encoded;
    if (!saveManifest(root, manifest, error)) return 1;
    ComponentSchemas schemas;
    SceneComponentFactories sceneFactories;
    if (!registerSceneTransform(schemas, sceneFactories, error) ||
        !schemas.add({"fail-native", 1, {}}, [](entity::Registry&, entity::Entity, const Json&, std::string&) {
            return false;
        }, error)) return 1;
    Prefab prefab;
    prefab.id = "marker";
    prefab.entities = {{"root", "", {{"scene.transform", 1, json(R"({"translation":[0,1,0]})")}}},
                       {"child", "root", {{"scene.transform", 1, json("{}")}}}};
    PrefabVariant variant;
    variant.id = "large-marker";
    variant.basePrefabId = "marker";
    variant.overrides = {{"root", "scene.transform", "scale", json("[2,2,2]")}};
    if (!encodePrefab(prefab, schemas, manifest, encoded, error) ||
        !write(root / "prefabs/marker.json", encoded) ||
        !encodeVariant(variant, prefab, schemas, manifest, encoded, error) ||
        !write(root / "prefabs/large.json", encoded)) return 1;
    auto badPrefab = prefab;
    badPrefab.id = "bad";
    badPrefab.entities.front().components.push_back({"fail-native", 1, json("{}")});
    if (!encodePrefab(badPrefab, schemas, manifest, encoded, error) ||
        !write(root / "prefabs/fail.json", encoded)) return 1;

    LevelGenerators generators;
    auto generator = [](const LevelGeneratorSpec& spec, std::vector<LevelPlacement>& output, std::string& diagnostic) {
        if (!spec.parameters.at("spacing").isNumber() || spec.parameters.size() != 1) {
            diagnostic = "Expected spacing"; return false;
        }
        const double spacing = spec.parameters.at("spacing").number;
        for (int index = 0; index < 3; ++index)
            output.push_back(placement("generated-" + std::to_string(index), spec.seed % 7 + index * spacing));
        return true;
    };
    if (!check(generators.add("test-row", 1, generator, error) &&
               !generators.add("test-row", 1, generator, error), "Generator registration", error)) return 1;

    LevelDocument authored;
    authored.id = "authored-level";
    authored.authored = {placement("manual", 5)};
    LevelDocument procedural;
    procedural.id = "procedural-level";
    procedural.mode = LevelMode::Procedural;
    procedural.generator = LevelGeneratorSpec{"test-row", 1, 42, json(R"({"spacing":3})")};
    LevelDocument hybrid = procedural;
    hybrid.id = "hybrid-level";
    hybrid.mode = LevelMode::Hybrid;
    hybrid.authored = authored.authored;
    auto replacement = placement("generated-1", 10);
    replacement.variantAssetId = "large";
    replacement.transform.rotationDegrees = {0, 90, 0};
    hybrid.overrides = {{"generated-0", std::nullopt}, {"generated-1", replacement}};

    LevelDocument reopened;
    std::vector<LevelPlacement> resolved;
    std::string roundtrip;
    for (const auto* document : {&authored, &procedural, &hybrid}) {
        if (!check(encodeLevel(*document, manifest, encoded, error) &&
                   decodeLevel(encoded, manifest, reopened, error) &&
                   encodeLevel(reopened, manifest, roundtrip, error) && roundtrip == encoded &&
                   resolveLevel(reopened, manifest, generators, resolved, error),
                   "All three modes roundtrip and resolve", error)) return 1;
    }
    if (!check(resolved.size() == 3 && resolved[0].id == "generated-1" &&
               resolved[0].transform.translation[0] == 10 && resolved[0].variantAssetId == "large" &&
               resolved[1].id == "generated-2" && resolved[1].transform.translation[0] == 6 &&
               resolved[2].id == "manual", "Deterministic override order and suppression", error)) return 1;
    std::vector<LevelPlacement> repeated;
    if (!check(resolveLevel(hybrid, manifest, generators, repeated, error) &&
               repeated.size() == resolved.size() &&
               repeated[0].id == resolved[0].id && repeated[0].transform.translation == resolved[0].transform.translation &&
               repeated[1].id == resolved[1].id && repeated[1].transform.translation == resolved[1].transform.translation,
               "Reproducible generator output", error)) return 1;
    auto differentSeed = procedural;
    differentSeed.generator->seed = 43;
    if (!check(resolveLevel(differentSeed, manifest, generators, repeated, error) &&
               repeated.size() == 3 && repeated[0].transform.translation[0] == 1,
               "Seed changes generated placement", error)) return 1;
    if (!check(saveLevel(root, manifest.startLevel, hybrid, manifest, error) &&
               loadStartLevel(root, manifest, reopened, error) && reopened.id == hybrid.id &&
               saveLevel(root, manifest.startLevel, authored, manifest, error) &&
               loadStartLevel(root, manifest, reopened, error) && reopened.id == authored.id &&
               saveLevel(root, manifest.startLevel, hybrid, manifest, error), "Start level save/reopen/replace", error)) return 1;
    if (!check(!saveLevel(root, "../escape.json", hybrid, manifest, error) &&
               !saveLevel(root, "project.json", hybrid, manifest, error) &&
               !saveLevel(root, "PREFABS/MARKER.JSON", hybrid, manifest, error) &&
               !saveLevel(root, "missing-parent/new.json", hybrid, manifest, error) &&
               loadStartLevel(root, manifest, reopened, error) && reopened.id == hybrid.id,
               "Unsafe save targets rejected", error)) return 1;
    std::error_code linkError;
    fs::create_directory_symlink(temporary.directory, root / "outside", linkError);
    if (!linkError && !check(!saveLevel(root, "outside/escape.json", hybrid, manifest, error),
                             "Reject linked parent outside project", error)) return 1;

    const auto preserved = resolved.front().id;
    auto rejects = [&](const LevelDocument& document) {
        return !resolveLevel(document, manifest, generators, resolved, error) &&
            !error.empty() && resolved.size() == 3 && resolved.front().id == preserved;
    };
    auto invalid = hybrid;
    invalid.generator->version = 2;
    if (!check(rejects(invalid), "Unknown generator version", error)) return 1;
    if (!generators.add("bad-row", 1, [](const LevelGeneratorSpec&, std::vector<LevelPlacement>& output, std::string&) {
        output = {placement("duplicate", 0), placement("duplicate", 1)};
        return true;
    }, error)) return 1;
    invalid = procedural;
    invalid.generator->id = "bad-row";
    if (!check(rejects(invalid), "Duplicate generated IDs", error)) return 1;
    invalid = hybrid;
    invalid.generator->parameters = json("{}");
    if (!check(rejects(invalid), "Generator semantic rejection", error)) return 1;
    invalid = hybrid;
    invalid.overrides.push_back({"unknown", std::nullopt});
    if (!check(rejects(invalid), "Unknown generated target", error)) return 1;
    invalid = hybrid;
    invalid.authored.push_back(placement("generated-2", 0));
    if (!check(rejects(invalid), "Generated/manual collision", error)) return 1;
    invalid = hybrid;
    invalid.authored[0].transform.scale[0] = 0;
    if (!check(rejects(invalid), "Invalid scale", error)) return 1;
    invalid = hybrid;
    invalid.authored[0].transform.translation[0] = std::numeric_limits<double>::infinity();
    if (!check(rejects(invalid), "Nonfinite transform", error)) return 1;
    invalid = hybrid;
    invalid.mode = LevelMode::Procedural;
    if (!check(rejects(invalid), "Mode mismatch", error)) return 1;
    invalid = hybrid;
    invalid.overrides[1].replacement->id = "renamed";
    if (!check(rejects(invalid), "Replacement IDs immutable", error)) return 1;
    if (!encodeLevel(hybrid, manifest, encoded, error)) return 1;
    auto malformed = encoded;
    const auto seedAt = malformed.find("\"seed\": 42");
    if (seedAt == std::string::npos) return 1;
    malformed.replace(seedAt, 10, "\"seed\": 42.5");
    if (!check(!decodeLevel(malformed, manifest, reopened, error) && reopened.id == hybrid.id &&
               !decodeLevel(R"({"formatVersion":1,"formatVersion":1})", manifest, reopened, error) &&
               !decodeLevel(std::string(1024 * 1024 + 1, ' '), manifest, reopened, error),
               "Strict JSON and bounded read", error)) return 1;

    scene::Node graph("scene");
    entity::Registry registry;
    entity::SceneBindings bindings(registry);
    fuhglgraphics::assets::AssetDatabase database; // no imported asset fields in these prefabs
    auto& survivor = graph.createChild("survivor");
    const auto survivorId = registry.create();
    if (!bindings.bind(survivorId, survivor)) return 1;
    LevelInstance instance;
    auto instantiate = [&](const LevelDocument& level) {
        return instantiateLevel(level, manifest, generators, schemas, root, database, sceneFactories,
                                bindings, graph, instance, error);
    };
    if (!check(instantiate(hybrid) && instance.placements.size() == 3 && registry.size() == 11 &&
               graph.childCount() == 2, "Hybrid scene materialization", error)) return 1;
    const auto firstRoot = instance.root;
    // Query through the actual materialized LevelInstance identity map.
    const auto resolver = runtime::levelEntityResolver(registry, instance, hybrid.id, {hybrid.id, "empty"}, error);
    runtime::WorldQueries resolvedQueries;
    if (!check(resolver && resolver->addPresence(resolvedQueries, error), "Register entity world view", error)) return 1;
    const runtime::FactAddress reference{"ecs", "exists", {runtime::FactScopeKind::Entity, "root", hybrid.id, "generated-1"}, "self"};
    if (!check(resolvedQueries.read(reference).status == runtime::FactStatus::Value &&
               resolvedQueries.read(reference).value.boolean, "Resolve materialized prefab member", error)) return 1;
    const auto& item = instance.placements.at("generated-1");
    auto* anchor = registry.get<entity::SceneBinding>(item.anchor)->node();
    auto* prefabRoot = registry.get<entity::SceneBinding>(item.entities.at("root"))->node();
    if (!check(anchor && prefabRoot && prefabRoot->parent() == anchor &&
               anchor->translation.x == 10.f && prefabRoot->translation.y == 1.f &&
               prefabRoot->scale.x == 2.f &&
               std::abs((anchor->rotation * fuhgl::math::Vec3{1, 0, 0}).z + 1.f) < 0.0001f,
               "Independent placement and prefab TRS", error)) return 1;
    invalid = authored;
    invalid.authored.push_back(placement("late-failure", 8));
    invalid.authored.back().prefabAssetId = "fail";
    if (!check(!instantiate(invalid) && instance.root == firstRoot && registry.size() == 11 &&
               graph.childCount() == 2 && registry.alive(survivorId), "Transactional late failure", error)) return 1;
    invalid.authored.back().prefabAssetId = "missing";
    if (!check(!instantiate(invalid) && instance.root == firstRoot && registry.size() == 11 &&
               graph.childCount() == 2, "Missing prefab preflight", error)) return 1;
    if (!check(registry.destroy(instance.root) && bindings.synchronize() && registry.size() == 1 &&
               graph.childCount() == 1 && registry.alive(survivorId), "Unload through root binding", error)) return 1;
    if (!check(resolvedQueries.read(reference).status == runtime::FactStatus::Unloaded,
               "Old entity view retires on root unload", error)) return 1;
    LevelDocument empty;
    empty.id = "empty";
    if (!check(instantiate(empty) && instance.placements.empty() && registry.size() == 2 &&
               registry.destroy(instance.root) && bindings.synchronize() && registry.size() == 1,
               "Empty authored level without generator", error)) return 1;
    // Format v2: v1 documents migrate in memory; the geo world validates references.
    LevelDocument migrated;
    Manifest geoManifest = manifest;
    geoManifest.assets.push_back({"terrain", "assets/geo/terrain.png"});
    geoManifest.assets.push_back({"osm", "assets/geo/terrain_osm.json"});
    if (!check(decodeLevel(R"({"formatVersion":1,"id":"old","mode":"authored","authored":[],"generator":null,"overrides":[]})",
                           geoManifest, migrated, error) && migrated.formatVersion == 2 && !migrated.world, "Read v1 level", error) ||
        !check(!decodeLevel(R"({"formatVersion":2,"id":"new","mode":"authored","authored":[],"generator":null,"overrides":[]})",
                            geoManifest, migrated, error), "v2 requires world member", error) ||
        !check(!decodeLevel(R"({"formatVersion":3,"id":"new","mode":"authored","authored":[],"generator":null,"overrides":[],"world":null})",
                            geoManifest, migrated, error), "Reject future version", error)) return 1;
    migrated.world = LevelWorld{fuhgame::project::LevelWorldKind::Geo, "terrain", "osm", 7, 129, 0};
    LevelDocument geoReloaded;
    if (!check(encodeLevel(migrated, geoManifest, encoded, error) && decodeLevel(encoded, geoManifest, geoReloaded, error) &&
               geoReloaded.world && geoReloaded.world->featuresAssetId == "osm" && geoReloaded.world->seed == 7 &&
               geoReloaded.world->grid == 129 && geoReloaded.world->worldSize == 0, "World roundtrip", error)) return 1;
    // Optional "landscape": roundtrip, defaults for missing members, strict otherwise.
    auto planted = migrated;
    planted.world->landscape = fuhgame::project::LevelLandscape{};
    planted.world->landscape->era = "medieval";
    planted.world->landscape->trees = 6000;
    planted.world->landscape->wind = 7.5;
    planted.world->landscape->colour = 1.2;
    planted.world->landscape->fields = {{"wheat", 10, -20, 30, 50, 45, 3}, {}};
    planted.world->landscape->scenery = {{"barn", 5, 6, 90}, {"cow", 7, 8, 0, 5, 0.6, "cow-walk", true, 1.5}};
    planted.world->landscape->plants = {{12, -4, 9}, {}};
    planted.world->landscape->climate = "temperate";
    planted.world->landscape->flocks = {{3, 4, 30, 20, 9, 1.5}};
    planted.world->landscape->mood = 0.5;
    planted.world->landscape->settle = 1.5;
    planted.world->landscape->pads = {{4, -8, 3.5}, {}};
    planted.world->landscape->paths = {{2.5, {{0, 0}, {10, 4}, {20, -3}}}};
    LevelDocument plantedAgain;
    if (!check(encodeLevel(planted, geoManifest, encoded, error) && decodeLevel(encoded, geoManifest, plantedAgain, error) &&
               plantedAgain.world->landscape && *plantedAgain.world->landscape == *planted.world->landscape,
               "Landscape roundtrip", error)) return 1;
    const auto geoWorld = [](const std::string& landscape) {
        return R"({"formatVersion":2,"id":"g","mode":"authored","authored":[],"generator":null,"overrides":[],"world":{"kind":"geo",)"
               R"("heightmapAsset":"terrain","featuresAsset":null,"seed":1,"grid":65,"worldSize":null,"landscape":)" + landscape + "}}";
    };
    if (!check(decodeLevel(geoWorld(R"({"trees":10})"), geoManifest, plantedAgain, error) &&
               plantedAgain.world->landscape->trees == 10 && plantedAgain.world->landscape->life, "Landscape defaults", error) ||
        !check(!decodeLevel(geoWorld(R"({"tree":10})"), geoManifest, plantedAgain, error) &&
               !decodeLevel(geoWorld(R"({"era":"stone age"})"), geoManifest, plantedAgain, error) &&
               !decodeLevel(geoWorld(R"({"plants":[{"x":1,"height":90}]})"), geoManifest, plantedAgain, error) &&
               !decodeLevel(geoWorld(R"({"climate":"moon"})"), geoManifest, plantedAgain, error) &&
               !decodeLevel(geoWorld(R"({"pads":[{"x":1,"radius":99}]})"), geoManifest, plantedAgain, error) &&
               !decodeLevel(geoWorld(R"({"settle":-1})"), geoManifest, plantedAgain, error) &&
               !decodeLevel(geoWorld(R"({"fields":[{"crop":"rice"}]})"), geoManifest, plantedAgain, error) &&
               !decodeLevel(geoWorld(R"({"fields":[{"width":1}]})"), geoManifest, plantedAgain, error) &&
               !decodeLevel(geoWorld(R"({"scenery":[{"x":1}]})"), geoManifest, plantedAgain, error) &&
               !decodeLevel(geoWorld(R"({"flocks":[{"count":2.5}]})"), geoManifest, plantedAgain, error) &&
               !decodeLevel(geoWorld(R"({"flocks":[{"size":9}]})"), geoManifest, plantedAgain, error) &&
               !decodeLevel(geoWorld(R"({"scenery":[{"model":"cow","roam":99}]})"), geoManifest, plantedAgain, error) &&
               !decodeLevel(geoWorld(R"({"scenery":[{"model":"tree","size":9}]})"), geoManifest, plantedAgain, error) &&
               !decodeLevel(geoWorld(R"({"scenery":[{"model":"cow","day":1}]})"), geoManifest, plantedAgain, error) &&
               !decodeLevel(geoWorld(R"({"paths":[{"points":[[0,0]]}]})"), geoManifest, plantedAgain, error) &&
               !decodeLevel(geoWorld(R"({"paths":[{"points":[[0,0],[1]]}]})"), geoManifest, plantedAgain, error) &&
               !decodeLevel(geoWorld(R"({"wind":99})"), geoManifest, plantedAgain, error), "Reject invalid landscape", error)) return 1;
    { // A pad on a slope is level, the land outside keeps its height.
        const auto folder = std::filesystem::temp_directory_path() / "fuhgame-pads-test";
        std::filesystem::create_directories(folder / "assets");
        {
            std::ofstream raw(folder / "assets/hill.r32", std::ios::binary);
            for (int z = 0; z < 101; ++z)
                for (int x = 0; x < 101; ++x) { const float height = 20.f + 0.3f * float(x); raw.write(reinterpret_cast<const char*>(&height), 4); }
            std::ofstream(folder / "assets/hill.json") << R"({"width":101,"height":101,"metersPerPixel":1})";
        }
        Manifest hills = geoManifest;
        for (auto& asset : hills.assets) if (asset.id == "terrain") asset.path = "assets/hill.r32";
        LevelWorld land;
        land.kind = LevelWorldKind::Geo;
        land.heightmapAssetId = "terrain";
        land.grid = 101;
        land.landscape.emplace();
        land.landscape->trees = land.landscape->bushes = 0;
        fuhglgraphics::procedural::GeneratedWorld bare, level;
        const bool built = generateLevelWorld(folder, hills, land, bare, error);
        land.landscape->pads = {{10, 0, 4}};
        const bool padded = built && generateLevelWorld(folder, hills, land, level, error);
        if (!check(padded, "Build a world with a pad", error)) return 1;
        const float rise = bare.heightAt(13.f, 0.f) - bare.heightAt(7.f, 0.f), left = level.heightAt(13.f, 0.f) - level.heightAt(7.f, 0.f);
        if (!check(rise > 1.f && std::abs(left) < 0.05f && std::abs(level.heightAt(10.f, 0.f) - bare.heightAt(10.f, 0.f)) < 0.1f &&
                   std::abs(level.heightAt(30.f, 0.f) - bare.heightAt(30.f, 0.f)) < 0.05f, "A pad is level", error)) return 1;
        std::filesystem::remove_all(folder);
    }
    {
        fuhglgraphics::procedural::GeneratedWorld garden;
        garden.trees.resize(2);
        garden.trees[1].position = {30.f, 0.f, 0.f};
        fuhgame::project::clearLandscape(garden, {{3.f, 9.f, 0.f}}, 6.f);
        if (!check(garden.trees.size() == 1 && garden.trees[0].position.x == 30.f, "Keep placements free of plants", error)) return 1;
        // A field follows the ground, stays in its rectangle, gets lighter with less detail and keeps trees off.
        const fuhgame::project::GroundHeight slope = [](float x, float z) { return 3.f + 0.1f * x - 0.05f * z; };
        for (const char* crop : {"strips", "wheat", "rye", "plough", "stubble", "cabbage", "flax", "flowers"}) {
            const fuhgame::project::LevelField field{crop, 100, 50, 30, 60, 90, 4};
            const auto fine = fuhgame::project::buildFieldMesh(field, slope), coarse = fuhgame::project::buildFieldMesh(field, slope, .2f);
            bool inside = fine.vertexCount() > 100;
            for (std::size_t v = 0; v < fine.vertexCount(); ++v) {
                const float* p = &fine.vertices[v * fuhgl::render::MeshData::kFloatsPerVertex];
                const float up = p[1] - slope(p[0], p[2]);
                inside &= std::abs(p[0] - 100.f) < 31.5f && std::abs(p[2] - 50.f) < 18.5f && up > 0.f && up < 2.2f;
            }
            if (!check(inside && coarse.indices.size() * 2 < fine.indices.size() && fine.indices.size() / 3 < 40000, "Field mesh", error)) return 1;
        }
        {
            const fuhgame::project::LevelPath way{3, {{0, 0}, {40, 0}, {40, 40}}};
            const auto track = fuhgame::project::buildPathMesh(way, slope);
            bool lies = track.vertexCount() > 200, corner = false;
            for (std::size_t v = 0; v < track.vertexCount(); ++v) {
                const float* p = &track.vertices[v * fuhgl::render::MeshData::kFloatsPerVertex];
                const float up = p[1] - slope(p[0], p[2]);
                lies &= up > 0.f && up < .2f && p[0] > -1.f && p[0] < 43.f && p[2] > -3.f && p[2] < 41.f;
                corner |= std::hypot(p[0] - 40.f, p[2]) < 1.f; // bends are rounded
            }
            if (!check(lies && !corner, "Path mesh", error)) return 1;
            // "high": the same way with textures instead of shapes, u across the track
            const auto relief = fuhgame::project::buildReliefPath(way, slope);
            float left = 1.f, right = 0.f;
            for (std::size_t v = 0; v < relief.vertexCount(); ++v) {
                const float* p = &relief.vertices[v * fuhgl::render::MeshData::kFloatsPerVertex];
                left = std::min(left, p[9]); right = std::max(right, p[9]);
            }
            if (!check(left == 0.f && right == 1.f && relief.indices.size() * 2 < track.indices.size(), "Relief path", error)) return 1;
            // On grey ground the ruts stay earth: the middle is tinted from green, the edge keeps the colour around.
            const auto grey = fuhgame::project::buildReliefPath(way, slope, [](float, float) { return fuhgl::math::Vec3{.4f, .4f, .4f}; });
            const float* edge = &grey.vertices[0];
            const float* rut = edge + 2 * fuhgl::render::MeshData::kFloatsPerVertex;
            if (!check(edge[6] == edge[8] && rut[8] < .6f * rut[7], "Track on grey ground", error)) return 1;
            fuhgame::project::LevelField corn;
            corn.crop = "wheat"; corn.width = 45; corn.length = 75;
            const auto rows = fuhgame::project::buildFieldMesh(corn, slope), flat = fuhgame::project::buildReliefField(corn, slope);
            if (!check(!flat.indices.empty() && flat.indices.size() * 8 < rows.indices.size(), "Relief field", error)) return 1;
        }
        garden.trees.resize(2);
        garden.trees[0].position = {112.f, 0.f, 55.f};
        garden.trees[1].position = {100.f, 0.f, 80.f};
        fuhgame::project::clearLandscape(garden, fuhgame::project::farmedPlaces(*planted.world->landscape), 5.f);
        fuhgame::project::LevelLandscape farmed;
        farmed.fields = {{"wheat", 100, 50, 30, 60, 90, 1}};
        fuhgame::project::clearLandscape(garden, fuhgame::project::farmedPlaces(farmed), 5.f);
        if (!check(garden.trees.size() == 1 && garden.trees[0].position.z == 80.f, "No trees on fields", error)) return 1;
        fuhgl::render::MeshData plant; // a wavy 40 x 40 grid
        for (int z = 0; z <= 40; ++z)
            for (int x = 0; x <= 40; ++x)
                plant.vertices.insert(plant.vertices.end(), {float(x), std::sin(0.4f * float(x)), float(z), 0, 1, 0, 1, 1, 1, 0, 0});
        for (unsigned z = 0; z < 40; ++z)
            for (unsigned x = 0; x < 40; ++x) {
                const unsigned a = z * 41 + x;
                plant.indices.insert(plant.indices.end(), {a, a + 41, a + 1, a + 1, a + 41, a + 42});
            }
        fuhgl::render::MeshData crown; // 500 loose green leaves, two triangles each
        for (unsigned leaf = 0; leaf < 500; ++leaf) {
            const float x = float(leaf % 25), y = float(leaf / 25);
            for (int k = 0; k < 4; ++k)
                crown.vertices.insert(crown.vertices.end(), {x + (k % 2) * .3f, y + float(k / 2) * .5f, 0, 0, 0, 1, .2f, .6f, .1f, 0, 0});
            crown.indices.insert(crown.indices.end(), {leaf * 4, leaf * 4 + 1, leaf * 4 + 3, leaf * 4, leaf * 4 + 3, leaf * 4 + 2});
        }
        garden.vegetationPrototypes = {plant, crown};
        fuhgame::project::simplifyPlants(garden, 400);
        if (!check(garden.vegetationPrototypes[0].indices.size() / 3 <= 400 && garden.vegetationPrototypes[1].indices.size() / 3 == 400,
                   "Plants within their triangle budget", error)) return 1;
        // A crown above a trunk gets closed bodies inside, so nobody looks through it: triangles without a back side.
        auto tree = crown;
        for (std::size_t v = 0; v < tree.vertexCount(); ++v) tree.vertices[v * fuhgl::render::MeshData::kFloatsPerVertex + 1] += 8.f;
        const auto closed = fuhgame::project::simplifiedPlant(tree, 400);
        std::size_t inside = 0; // the corners of leaves carry UVs, those of the bodies do not
        for (std::size_t v = 0; v + 2 < closed.vertexCount(); v += 1) {
            const auto* f = &closed.vertices[v * fuhgl::render::MeshData::kFloatsPerVertex];
            if (f[5] * f[5] < 0.9f && f[9] == 0.f && f[10] == 0.f) ++inside;
        }
        if (!check(closed.indices.size() / 3 <= 400 && inside > 200, "Tree crowns are closed", error)) return 1;
        // The picture "high": leaf cards instead of large leaves, fewer of them in the distance.
        for (const bool needles : {false, true}) {
            const auto leafy = fuhgame::project::leafyPlant(tree, 2300, needles);
            const auto far = fuhgame::project::distantPlant(leafy, 0.16f);
            const auto cards = fuhglgraphics::procedural::leafCardCount(leafy), left = fuhglgraphics::procedural::leafCardCount(far);
            if (!check(leafy.indices.size() / 3 <= 2300 + 180 && cards > 60 && left > 0 && left * 5 < cards && far.indices.size() * 3 < leafy.indices.size(),
                       "Leaf cards fill the crown and thin out", error)) return 1;
        }
    }
    auto badWorld = migrated;
    badWorld.world->heightmapAssetId = "unknown";
    auto badGrid = migrated;
    badGrid.world->grid = 4096;
    auto sameAsset = migrated;
    sameAsset.world->featuresAssetId = "terrain";
    if (!check(!validateLevel(badWorld, geoManifest, error) && !validateLevel(badGrid, geoManifest, error) &&
               !validateLevel(sameAsset, geoManifest, error), "Reject invalid world", error)) return 1;
    // Dungeon worlds store generator parameters only and are validated by range.
    auto dungeon = migrated;
    dungeon.world = LevelWorld{};
    dungeon.world->kind = fuhgame::project::LevelWorldKind::Dungeon;
    dungeon.world->seed = 11;
    dungeon.world->dungeon.era = "antique";
    dungeon.world->dungeon.roomCount = 12;
    dungeon.world->dungeon.furnish = false;
    dungeon.world->dungeon.gloom = 0.75;
    dungeon.world->dungeon.grandRooms = 1; dungeon.world->dungeon.armories = 0.25;
    LevelDocument dungeonReloaded;
    if (!check(encodeLevel(dungeon, geoManifest, encoded, error) && decodeLevel(encoded, geoManifest, dungeonReloaded, error) &&
               dungeonReloaded.world && dungeonReloaded.world->kind == fuhgame::project::LevelWorldKind::Dungeon &&
               dungeonReloaded.world->seed == 11 && dungeonReloaded.world->dungeon.era == "antique" &&
               dungeonReloaded.world->dungeon.roomCount == 12 && !dungeonReloaded.world->dungeon.furnish && dungeonReloaded.world->dungeon.gloom == 0.75 &&
               dungeonReloaded.world->dungeon.grandRooms == 1 && dungeonReloaded.world->dungeon.armories == 0.25 && dungeonReloaded.world->dungeon.decay == 0 &&
               dungeonReloaded.world->heightmapAssetId.empty(), "Dungeon world roundtrip", error)) return 1;
    { // a natural cave from the same document: chambers as rooms, water, the same cave from the same seed
        auto cave = dungeon;
        cave.world->dungeon.cave = 1; cave.world->dungeon.water = 0.8; cave.world->dungeon.crystals = 0.5; cave.world->dungeon.rugged = 1;
        cave.world->dungeon.roomCount = 5; cave.world->dungeon.armories = 0;
        LevelDocument caveReloaded;
        fuhgame::project::LevelDungeonContent first, second;
        if (!check(encodeLevel(cave, geoManifest, encoded, error) && decodeLevel(encoded, geoManifest, caveReloaded, error) &&
                   caveReloaded.world->dungeon.water == 0.8 && fuhgame::project::generateLevelDungeon(*cave.world, first, error) &&
                   fuhgame::project::generateLevelDungeon(*caveReloaded.world, second, error) && first.level.rooms.size() == 5 &&
                   !first.water.vertices.empty() && !first.glow.vertices.empty() && !first.level.floors.vertices.empty() &&
                   first.level.contentHash == second.level.contentHash, "Natural cave", error)) return 1;
        cave.world->dungeon.roomOverrides = {{1, "", false, "vault"}};
        if (!check(!fuhgame::project::generateLevelDungeon(*cave.world, second, error), "A chamber has no room type", error)) return 1;
        error.clear();
    }
    auto overridden = dungeon;
    overridden.world->dungeon.overridesTopology = "123";
    overridden.world->dungeon.roomOverrides = {{1, "boss", true, {}}, {4, "", true, {}}, {5, "", false, "vault"}};
    LevelDocument overriddenReloaded;
    if (!check(encodeLevel(overridden, geoManifest, encoded, error) && decodeLevel(encoded, geoManifest, overriddenReloaded, error) &&
               overriddenReloaded.world->dungeon.roomOverrides.size() == 3 &&
               overriddenReloaded.world->dungeon.roomOverrides[2].type == "vault" && overriddenReloaded.world->dungeon.roomOverrides[0].type.empty() && overriddenReloaded.world->dungeon.overridesTopology == "123" &&
               overriddenReloaded.world->dungeon.roomOverrides[0].tag == "boss" && overriddenReloaded.world->dungeon.roomOverrides[1].clearProps,
               "Room override roundtrip", error)) return 1;
    auto ruled = dungeon;
    ruled.world->dungeon.spawnRules = {{"boss", "", "terrain", 2}, {"", "vault", "terrain", 1}};
    LevelDocument ruledReloaded;
    if (!check(encodeLevel(ruled, geoManifest, encoded, error) && decodeLevel(encoded, geoManifest, ruledReloaded, error) &&
               ruledReloaded.world->dungeon.spawnRules.size() == 2 && ruledReloaded.world->dungeon.spawnRules[0].tag == "boss" &&
               ruledReloaded.world->dungeon.spawnRules[1].roomType == "vault" && ruledReloaded.world->dungeon.spawnRules[0].count == 2,
               "Spawn rule roundtrip", error)) return 1;
    auto ghost = ruled; ghost.world->dungeon.spawnRules[0].prefabAssetId = "ghost";
    auto attic = ruled; attic.world->dungeon.spawnRules[1].roomType = "attic";
    auto crowd = ruled; crowd.world->dungeon.spawnRules[0].count = 5;
    if (!check(!validateLevel(ghost, geoManifest, error) && !validateLevel(attic, geoManifest, error) &&
               !validateLevel(crowd, geoManifest, error), "Reject invalid spawn rules", error)) return 1;
    auto unsorted = overridden; std::swap(unsorted.world->dungeon.roomOverrides[0], unsorted.world->dungeon.roomOverrides[1]);
    auto noHash = overridden; noHash.world->dungeon.overridesTopology.clear();
    auto badTag = overridden; badTag.world->dungeon.roomOverrides[0].tag = "Boss Room!";
    auto noop = overridden; noop.world->dungeon.roomOverrides[1].clearProps = false;
    auto outside = overridden; outside.world->dungeon.roomOverrides[1].room = 12;
    auto entranceType = overridden; entranceType.world->dungeon.roomOverrides[0].room = 0; entranceType.world->dungeon.roomOverrides[0].type = "hall";
    auto exitType = overridden; exitType.world->dungeon.roomOverrides[2].type = "exit";
    auto oddType = overridden; oddType.world->dungeon.roomOverrides[2].type = "attic";
    if (!check(!validateLevel(unsorted, geoManifest, error) && !validateLevel(noHash, geoManifest, error) &&
               !validateLevel(badTag, geoManifest, error) && !validateLevel(noop, geoManifest, error) &&
               !validateLevel(outside, geoManifest, error) && !validateLevel(entranceType, geoManifest, error) &&
               !validateLevel(exitType, geoManifest, error) && !validateLevel(oddType, geoManifest, error),
               "Reject invalid room overrides", error)) return 1;
    auto tooManyRooms = dungeon; tooManyRooms.world->dungeon.roomCount = 40; // 6 x 6 grid
    auto badEra = dungeon; badEra.world->dungeon.era = "future";
    auto badCell = dungeon; badCell.world->dungeon.cellSize = 3;
    auto geoAsset = dungeon; geoAsset.world->heightmapAssetId = "terrain";
    if (!check(!validateLevel(tooManyRooms, geoManifest, error) && !validateLevel(badEra, geoManifest, error) &&
               !validateLevel(badCell, geoManifest, error) && !validateLevel(geoAsset, geoManifest, error), "Reject invalid dungeon", error) ||
        !check(!decodeLevel(R"({"formatVersion":2,"id":"d","mode":"authored","authored":[],"generator":null,"overrides":[],"world":{"kind":"dungeon","seed":1}})",
                            geoManifest, dungeonReloaded, error), "Dungeon needs every parameter", error)) return 1;
    // Optional v2 member: legacy levels retain their exact empty-joint
    // representation, malformed or dangling joint data never replaces output.
    auto connected = authored;
    connected.authored.push_back(placement("other",7));
    connected.joints = {{"link","manual","other","hinge","x",45.}};
    LevelDocument jointReloaded;
    if (!check(encodeLevel(connected, manifest, encoded, error) && decodeLevel(encoded, manifest, jointReloaded, error) &&
               jointReloaded.joints.size()==1 && jointReloaded.joints[0].axis=="x" &&
               jointReloaded.joints[0].limitDegrees==45. && !jointReloaded.joints[0].pivotOffset &&
               encodeLevel(jointReloaded, manifest, roundtrip, error) && encoded==roundtrip,
               "Joint document roundtrip", error)) return 1;
    connected.joints[0].pivotOffset = std::array<double,3>{.5,-1.25,2};
    if (!check(encodeLevel(connected, manifest, encoded, error) && decodeLevel(encoded, manifest, jointReloaded, error) &&
               jointReloaded.joints[0].pivotOffset == connected.joints[0].pivotOffset &&
               encodeLevel(jointReloaded, manifest, roundtrip, error) && encoded==roundtrip,
               "Offset joint roundtrip",error)) return 1;
    auto nonfinitePivot=connected; (*nonfinitePivot.joints[0].pivotOffset)[1]=std::numeric_limits<double>::infinity();
    auto distantPivot=connected; (*distantPivot.joints[0].pivotOffset)[0]=1000001.;
    if (!check(!validateLevel(nonfinitePivot,manifest,error) && !validateLevel(distantPivot,manifest,error),
               "Reject nonfinite and unbounded offsets",error)) return 1;
    connected.joints[0].motor=LevelMotor{-90.,25.};
    if (!check(encodeLevel(connected,manifest,encoded,error) && decodeLevel(encoded,manifest,jointReloaded,error) &&
               jointReloaded.joints[0].motor && jointReloaded.joints[0].motor->speedDegreesPerSecond==-90. &&
               jointReloaded.joints[0].motor->maxTorque==25. && encodeLevel(jointReloaded,manifest,roundtrip,error) && encoded==roundtrip,
               "Motor and pivot roundtrip",error)) return 1;
    auto badMotor=connected; badMotor.joints[0].motor->maxTorque=0.;
    auto fixedMotor=connected; fixedMotor.joints[0].kind="fixed"; fixedMotor.joints[0].axis="z"; fixedMotor.joints[0].limitDegrees.reset();
    auto fastMotor=connected; fastMotor.joints[0].motor->speedDegreesPerSecond=361.;
    if (!check(!validateLevel(badMotor,manifest,error) && !validateLevel(fixedMotor,manifest,error) &&
               !validateLevel(fastMotor,manifest,error), "Reject unsafe motor fields and fixed motor",error)) return 1;
    std::optional<LevelMotor> motor=LevelMotor{90.,10.};
    for (const char* invalid : {R"({"speedDegreesPerSecond":1})",R"({"speedDegreesPerSecond":1,"maxTorque":-1})",R"({"speedDegreesPerSecond":"90","maxTorque":1})",R"({"speedDegreesPerSecond":1,"maxTorque":1,"other":0})"})
        if (!check(!parseLevelMotor(json(invalid),motor,error) && motor && motor->speedDegreesPerSecond==90.,
                   "Invalid motor preserves output",error)) return 1;
    if (!check(parseLevelMotor(json("null"),motor,error) && !motor,"Null disables motor",error)) return 1;
    auto slider = connected;
    auto& slide = slider.joints[0];
    slide.kind="slider"; slide.axis="y"; slide.motor.reset(); slide.limitDegrees.reset();
    slide.travelMeters=std::array<double,2>{0.,3.};
    slide.sliderMotor=LevelSliderMotor{1.5,150.};
    std::string sliderEncoded;
    LevelDocument sliderReloaded;
    if (!check(encodeLevel(slider,manifest,sliderEncoded,error) && decodeLevel(sliderEncoded,manifest,sliderReloaded,error) &&
        sliderReloaded.joints[0].travelMeters == slide.travelMeters && sliderReloaded.joints[0].sliderMotor &&
        sliderReloaded.joints[0].sliderMotor->speedMetersPerSecond==1.5 &&
        sliderReloaded.joints[0].sliderMotor->maxForce==150. &&
        encodeLevel(sliderReloaded,manifest,roundtrip,error) && sliderEncoded==roundtrip, "Slider roundtrip",error)) return 1;
    auto invalidSlide=slider;
    invalidSlide.joints[0].travelMeters=std::array<double,2>{1.,3.};
    if (!check(!validateLevel(invalidSlide,manifest,error),"Travel must include zero",error)) return 1;
    invalidSlide.joints[0].travelMeters=std::array<double,2>{0.,.001};
    if (!check(!validateLevel(invalidSlide,manifest,error),"Reject zero travel",error)) return 1;
    invalidSlide=slider; invalidSlide.joints[0].motor=LevelMotor{1.,10.};
    if (!check(!validateLevel(invalidSlide,manifest,error),"No angular motor on slider",error)) return 1;
    invalidSlide=connected; invalidSlide.joints[0].sliderMotor=LevelSliderMotor{1.,100.};
    if (!check(!validateLevel(invalidSlide,manifest,error),"No linear motor on hinge",error)) return 1;
    std::optional<LevelSliderMotor> linearMotor=LevelSliderMotor{1.,10.};
    for (const char* invalid : {R"({"speedMetersPerSecond":21,"maxForce":100})",R"({"speedMetersPerSecond":1,"maxForce":0})",R"({"speedMetersPerSecond":1,"maxForce":100,"other":0})"})
        if (!check(!parseLevelSliderMotor(json(invalid),linearMotor,error) && linearMotor && linearMotor->maxForce==10.,
                   "Invalid linear motor preserves output",error)) return 1;
    if (!check(parseLevelSliderMotor(json("null"),linearMotor,error) && !linearMotor,"Null disables linear motor",error)) return 1;
    auto servoLevel=slider;
    servoLevel.joints[0].sliderMotor.reset();
    servoLevel.joints[0].servo=LevelServo{1.,2.,100.,{}};
    std::string servoEncoded;
    LevelDocument servoReloaded;
    if (!check(encodeLevel(servoLevel,manifest,servoEncoded,error) && decodeLevel(servoEncoded,manifest,servoReloaded,error) &&
        servoReloaded.joints[0].servo && servoReloaded.joints[0].servo->target==1. &&
        encodeLevel(servoReloaded,manifest,roundtrip,error) && servoEncoded==roundtrip,"Servo roundtrip",error)) return 1;
    servoLevel.joints[0].servo->actions={{"missing","enter",1.}};
    if (!check(!validateLevel(servoLevel,manifest,error),"Reject missing trigger reference",error)) return 1;
    servoLevel.joints[0].servo->actions.clear();
    servoLevel.joints[0].servo->target=4;
    if (!check(!validateLevel(servoLevel,manifest,error),"Reject target outside travel",error)) return 1;
    servoLevel.joints[0].servo->target=1;
    servoLevel.joints[0].sliderMotor=LevelSliderMotor{1.,100.};
    if (!check(!validateLevel(servoLevel,manifest,error),"Reject ambiguous motor mode",error)) return 1;
    auto ballLevel=connected;
    auto& ball=ballLevel.joints[0];
    ball.kind="ball"; ball.axis="z"; ball.limitDegrees.reset(); ball.motor.reset();
    std::string ballEncoded; LevelDocument ballReloaded;
    if (!check(encodeLevel(ballLevel,manifest,ballEncoded,error) &&
        decodeLevel(ballEncoded,manifest,ballReloaded,error) &&
        ballReloaded.joints[0].kind=="ball" && ballReloaded.joints[0].pivotOffset==ball.pivotOffset &&
        encodeLevel(ballReloaded,manifest,roundtrip,error) && roundtrip==ballEncoded,
        "Free ball joint roundtrip",error)) return 1;
    auto springLevel=ballLevel;
    auto& spring=springLevel.joints[0];
    spring.kind="spring"; spring.axis="y"; spring.spring=LevelSpring{125.,8.,.3};
    spring.travelMeters=std::array<double,2>{-1.,1.};
    std::string springEncoded; LevelDocument springReloaded;
    if (!check(encodeLevel(springLevel,manifest,springEncoded,error) &&
        decodeLevel(springEncoded,manifest,springReloaded,error) &&
        springReloaded.joints[0].spring && springReloaded.joints[0].spring->stiffnessNewtonsPerMeter==125. &&
        springReloaded.joints[0].spring->dampingNewtonSecondsPerMeter==8. &&
        encodeLevel(springReloaded,manifest,roundtrip,error) && roundtrip==springEncoded,
        "Spring SI JSON roundtrip",error)) return 1;
    auto breakLevel=springLevel;
    breakLevel.joints[0].breakLimits=LevelBreakLimits{500.,125.};
    std::string breakEncoded; LevelDocument breakReloaded;
    if (!check(encodeLevel(breakLevel,manifest,breakEncoded,error) &&
        decodeLevel(breakEncoded,manifest,breakReloaded,error) &&
        breakReloaded.joints[0].breakLimits && breakReloaded.joints[0].breakLimits->forceNewtons==500. &&
        breakReloaded.joints[0].breakLimits->torqueNewtonMeters==125. &&
        encodeLevel(breakReloaded,manifest,roundtrip,error) && roundtrip==breakEncoded,
        "Optional fracture limits roundtrip",error)) return 1;
    auto badBreak=breakLevel; badBreak.joints[0].breakLimits=LevelBreakLimits{};
    if (!check(!validateLevel(badBreak,manifest,error),"Empty break thresholds rejected",error)) return 1;
    badBreak=breakLevel; badBreak.joints[0].breakLimits=LevelBreakLimits{0.,{}};
    if (!check(!validateLevel(badBreak,manifest,error),"Zero threshold rejected",error)) return 1;
    badBreak=breakLevel; badBreak.joints[0].breakLimits=LevelBreakLimits{{},-1.};
    if (!check(!validateLevel(badBreak,manifest,error),"Negative torque rejected",error)) return 1;
    auto invalidSpring=springLevel; invalidSpring.joints[0].spring.reset();
    if (!check(!validateLevel(invalidSpring,manifest,error),"Spring settings required",error)) return 1;
    invalidSpring=springLevel; invalidSpring.joints[0].spring->equilibriumMeters=2.;
    if (!check(!validateLevel(invalidSpring,manifest,error),"Spring equilibrium within stops",error)) return 1;
    invalidSpring=springLevel; invalidSpring.joints[0].spring->dampingNewtonSecondsPerMeter=-1.;
    if (!check(!validateLevel(invalidSpring,manifest,error),"No negative damping",error)) return 1;
    invalidSpring=springLevel; invalidSpring.joints[0].spring=LevelSpring{0.,0.,0.};
    if (!check(!validateLevel(invalidSpring,manifest,error),"No inert spring",error)) return 1;
    invalidSpring=springLevel; invalidSpring.joints[0].sliderMotor=LevelSliderMotor{1.,100.};
    if (!check(!validateLevel(invalidSpring,manifest,error),"No motor on spring",error)) return 1;
    invalidSpring=springLevel; invalidSpring.joints[0].kind="slider";
    if (!check(!validateLevel(invalidSpring,manifest,error),"Spring settings not silently ignored",error)) return 1;
    auto invalidBall=ballLevel;
    invalidBall.joints[0].axis="x";
    if (!check(!validateLevel(invalidBall,manifest,error),"Ball has no axis",error)) return 1;
    invalidBall=ballLevel; invalidBall.joints[0].limitDegrees=90.;
    if (!check(!validateLevel(invalidBall,manifest,error),"Ball has no unsupported angular limit",error)) return 1;
    invalidBall=ballLevel; invalidBall.joints[0].motor=LevelMotor{1.,100.};
    if (!check(!validateLevel(invalidBall,manifest,error),"Ball has no hinge motor",error)) return 1;
    invalidBall=ballLevel; invalidBall.joints[0].travelMeters=std::array<double,2>{-1.,1.};
    if (!check(!validateLevel(invalidBall,manifest,error),"Ball has no slider travel",error)) return 1;
    invalidBall=ballLevel; invalidBall.joints[0].servo=LevelServo{0.,1.,100.,{}};
    if (!check(!validateLevel(invalidBall,manifest,error),"Ball has no servo",error)) return 1;
    auto badJoint = connected; badJoint.joints[0].b="generated-0";
    auto duplicateJoint = connected; duplicateJoint.joints.push_back({"reverse","other","manual","fixed","z",{}});
    auto badAxis = connected; badAxis.joints[0].axis="diagonal";
    auto badLimit = connected; badLimit.joints[0].limitDegrees=std::numeric_limits<double>::quiet_NaN();
    if (!check(!validateLevel(badJoint,manifest,error) && !validateLevel(duplicateJoint,manifest,error) &&
               !validateLevel(badAxis,manifest,error) && !validateLevel(badLimit,manifest,error),
               "Reject dangling, duplicate and invalid joints",error)) return 1;
    Json malformedJointDocument;
    if (!fuhglgraphics::io::parseJson(encoded,malformedJointDocument)) return 1;
    malformedJointDocument.obj["joints"] = json(R"([{"id":"invalid","a":"manual","b":"other","kind":"hinge","axis":"x","limitDegrees":0}])");
    if (!check(!decodeLevel(fuhglgraphics::io::writeJson(malformedJointDocument),manifest,jointReloaded,error) &&
               jointReloaded.joints.size()==1 && jointReloaded.joints[0].id=="link",
               "Invalid saved joints preserve the previous document",error)) return 1;
    for (auto invalid : {R"([1,2])", R"([1,2,"3"])", "null"}) {
        malformedJointDocument.obj["joints"] = json(R"([{"id":"invalid","a":"manual","b":"other","kind":"fixed","axis":"z","limitDegrees":null}])");
        malformedJointDocument.obj["joints"].arr[0].obj["pivotOffset"] = json(invalid);
        if (!check(!decodeLevel(fuhglgraphics::io::writeJson(malformedJointDocument),manifest,jointReloaded,error) &&
                   jointReloaded.joints[0].id=="link", "Reject malformed pivot, preserve output",error)) return 1;
    }
    // Inspector overrides survive the JSON roundtrip, apply after variants,
    // and address separate entities of reusable, multi-body prefabs.
    if (!registerGameComponents(schemas,error)) return 1;
    manifest.assets.push_back({"pair","prefabs/pair.json"});
    manifest.assets.push_back({"variant","prefabs/pair-variant.json"});
    Prefab pair; pair.id="pair";
    pair.entities={{"left","",{{"scene.transform",1,json("{}")},{"physics.body",1,json(R"({"mass":2})")}}},
                   {"right","left",{{"scene.transform",1,json(R"({"translation":[2,0,0]})")},{"physics.body",1,json(R"({"mass":3})")}}}};
    PrefabVariant pairVariant; pairVariant.id="pair-variant"; pairVariant.basePrefabId="pair";
    pairVariant.overrides={{"left","physics.body","mass",json("5")}};
    if (!encodePrefab(pair,schemas,manifest,encoded,error) || !write(root/"prefabs/pair.json",encoded) ||
        !encodeVariant(pairVariant,pair,schemas,manifest,encoded,error) || !write(root/"prefabs/pair-variant.json",encoded)) return 1;
    auto bodyLevel=authored; bodyLevel.authored[0].prefabAssetId="pair"; bodyLevel.authored[0].variantAssetId="variant";
    bodyLevel.authored[0].bodyProperties["left"]={.05,.125,.875,false};
    bodyLevel.authored[0].colliders["left"]={"cylinder",{.5,2,.5},{1,-.5,0}};
    bodyLevel.materialPresets["grip"]={.75,.25};
    bodyLevel.authored[0].bodyMaterials["left"]={.625,.125};
    auto otherBody=bodyLevel.authored[0]; otherBody.id="other-pair"; otherBody.bodyProperties.clear();otherBody.colliders.clear();otherBody.bodyMaterials.clear();
    bodyLevel.authored.push_back(otherBody);
    if (!check(encodeLevel(bodyLevel,manifest,encoded,error) && decodeLevel(encoded,manifest,reopened,error) &&
        encodeLevel(reopened,manifest,roundtrip,error) && encoded==roundtrip && instantiate(reopened), "Body override roundtrip and materialize",error)) return 1;
    auto materializedBody=[&](const std::string& placementId,const std::string& entityId) {
        return registry.get<GameBody>(instance.placements.at(placementId).entities.at(entityId));
    };
    const auto* overriddenBody=materializedBody("manual","left");
    if (!check(overriddenBody && overriddenBody->mass==.05 && overriddenBody->friction==.625 && overriddenBody->materialOverride && reopened.materialPresets.at("grip").bounce==.25 && !overriddenBody->continuousCollision &&
        materializedBody("manual","right")->mass==3 && materializedBody("other-pair","left")->mass==5 &&
        materializedBody("other-pair","right")->mass==3, "Independent entity and variant values",error)) return 1;
    if (!check(overriddenBody->shape=="cylinder" && overriddenBody->size.y==2 &&
        overriddenBody->colliderOffset.x==1 && materializedBody("manual","right")->shape=="box" &&
        materializedBody("other-pair","left")->shape=="box","Independent geometry and variant values",error)) return 1;
    auto staleMaterial=bodyLevel;staleMaterial.authored[0].bodyMaterials["missing"]={};
    const auto previousMaterialRoot=instance.root;const auto previousMaterialCount=registry.size();
    if(!check(!instantiate(staleMaterial) && instance.root==previousMaterialRoot && registry.size()==previousMaterialCount,
        "Stale contact override rolls back",error)) return 1;
    auto badMaterial=bodyLevel;badMaterial.materialPresets["ice"]={};
    if(!check(!validateLevel(badMaterial,manifest,error),"Reserved template rejected",error)) return 1;
    badMaterial=bodyLevel;badMaterial.authored[0].bodyMaterials["left"].bounce=std::numeric_limits<double>::quiet_NaN();
    if(!check(!validateLevel(badMaterial,manifest,error),"Non-finite material rejected",error)) return 1;
    auto staleCollider=bodyLevel;staleCollider.authored[0].colliders["missing"]={};
    const auto previousColliderRoot=instance.root;const auto previousColliderCount=registry.size();
    if(!check(!instantiate(staleCollider) && instance.root==previousColliderRoot && registry.size()==previousColliderCount,
        "Stale geometry override rolls back",error)) return 1;
    auto badCollider=bodyLevel;badCollider.authored[0].colliders["left"].offset[0]=std::numeric_limits<double>::quiet_NaN();
    if(!check(!validateLevel(badCollider,manifest,error),"Non-finite offset rejected",error)) return 1;
    auto staleBody=bodyLevel; staleBody.authored[0].bodyProperties["missing"]={};
    const auto previousBodyRoot=instance.root; const auto previousCount=registry.size();
    if (!check(!instantiate(staleBody) && instance.root==previousBodyRoot && registry.size()==previousCount && graph.childCount()==2,
        "Stale override rolls back all new entities",error)) return 1;
    auto invalidBody=bodyLevel; invalidBody.authored[0].bodyProperties["left"].mass=std::numeric_limits<double>::quiet_NaN();
    if (!check(!validateLevel(invalidBody,manifest,error), "Non-finite mass rejected",error)) return 1;
    Json bodyJson;
    if (!fuhglgraphics::io::parseJson(encoded,bodyJson)) return 1;
    bodyJson.obj["authored"].arr[0].obj["bodyProperties"].obj["left"].obj["ccd"]=json("1");
    if (!check(!decodeLevel(fuhglgraphics::io::writeJson(bodyJson),manifest,reopened,error) && reopened.authored[0].bodyProperties.at("left").mass==.05,
        "Invalid body property JSON preserves previous level",error)) return 1;
    std::cout << "Level modes, deterministic overrides, document paths, prefab hierarchy, body overrides and rollback passed\n";
    return 0;
}

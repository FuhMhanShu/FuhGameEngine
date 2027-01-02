#include <fuhgame/editor/session.hpp>
#include <fuhgame/project/effect_assets.hpp>
#include <fuhgame/runtime/effect_pool.hpp>
#include <fuhglgraphics/assets/mesh_pack.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>

namespace fs = std::filesystem;
namespace pr = fuhgame::project;
namespace rt = fuhgame::runtime;
namespace assets = fuhglgraphics::assets;

namespace {
int failures = 0;
std::string error;
#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << "FAIL " << __LINE__ << ": " << #condition << ": " << error << '\n'; ++failures; \
} } while (0)

std::string read(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), {}};
}
void write(const fs::path& path, const std::string& value) {
    std::ofstream output(path, std::ios::binary);
    output.write(value.data(), static_cast<std::streamsize>(value.size()));
}

bool prepare(const fs::path& source, const fs::path& destination, bool ribbonDemo = false, bool decalDemo = false) {
    // Only a new disposable copy is scanned/imported. No source project is
    // ever modified by this test fixture helper.
    std::error_code ec;
    if (fs::exists(destination, ec) || ec) return false;
    fs::copy(source, destination, fs::copy_options::recursive, ec);
    if (ec) { error = ec.message(); return false; }
    pr::Manifest manifest;
    if (!pr::loadManifest(destination, manifest, error)) return false;
    const auto pixel = assets::packTextureRGBA8(1, 1, {255, 180, 90, 255});
    if (pixel.empty()) return false;
    // Graphics supports its packed RGBA8 format as an import source.
    write(destination / "effects/spark.png", std::string(pixel.begin(), pixel.end()));
    manifest.assets.push_back({"spark", "effects/spark.png", {}, {}, {}});
    if (decalDemo) {
        // A second self-authored image exercises the real typed chooser. Both
        // images are registered and imported before any recipe editing.
        const auto alternate = assets::packTextureRGBA8(1, 1, {80, 190, 255, 255});
        if (alternate.empty()) return false;
        write(destination / "effects/mark-blue.png", std::string(alternate.begin(), alternate.end()));
        manifest.assets.push_back({"mark-blue", "effects/mark-blue.png", {}, {}, {}});
    }
    for (const std::string id : {"embers", "magic"}) {
        pr::EffectDefinition recipe;
        if (!pr::loadEffectDefinition(destination, manifest, id, recipe, error)) return false;
        if (ribbonDemo && id == "embers") {
            // Author the complete ribbon before scanning. Editing the recipe
            // after import would invalidate its source hash and derived bytes.
            recipe = pr::EffectDefinition{};
            recipe.name = "Ribbon";
            recipe.duration = 3;
            pr::EffectLayer beam;
            beam.id = "beam";
            beam.kind = pr::EffectLayerKind::Trail;
            beam.assetId = "spark";
            beam.start = 0.5;
            beam.end = 2;
            beam.ribbon = pr::EffectRibbon{{{-1, 0.6, 0}, {0, 1.6, 0}, {1, 0.6, 0}},
                                           0.35, pr::EffectBlend::Alpha};
            recipe.layers = {beam};
        } else if (decalDemo && id == "embers") {
            recipe = pr::EffectDefinition{};
            recipe.name = "Surface mark";
            recipe.duration = 3;
            pr::EffectLayer mark;
            mark.id = "mark";
            mark.kind = pr::EffectLayerKind::Decal;
            mark.assetId = "spark";
            mark.start = 0.5;
            mark.end = 2;
            mark.size = 1.3;
            recipe.layers = {mark};
        } else {
            recipe.layers.front().assetId = "spark";
        }
        if (!pr::saveEffectDefinition(destination, manifest, id, recipe, error)) return false;
    }
    if (!pr::saveManifest(destination, manifest, error)) return false;
    assets::AssetDatabase database;
    if (!database.open(destination.u8string(), (destination / "cache").u8string(), &error)) return false;
    database.scan();
    if (!database.importChanged().failed.empty()) return false;
    // The full read-only catalog (not just the referenced texture) must be
    // usable by Play and Player before starting the framebuffer comparison.
    pr::ImportedEffectCatalog imported;
    return (!ribbonDemo && !decalDemo) || pr::loadImportedEffectCatalog(destination, manifest, imported, error);
}

void exercise(const fs::path& root) {
    pr::Manifest manifest;
    CHECK(pr::loadManifest(root, manifest, error));
    const auto level = read(root / "levels/workshop.json");
    const auto indexPath = root / "cache/assetdb.json";
    const auto index = read(indexPath);
    pr::ImportedEffectCatalog catalog;
    CHECK(pr::loadImportedEffectCatalog(root, manifest, catalog, error));
    CHECK(catalog.recipes.size() == 6 && catalog.assets.size() == 1);
    if (catalog.assets.size() != 1) return;
    const auto& original = catalog.assets.at("spark");
    CHECK(original.record.id.valid() && original.record.path == "effects/spark.png" && !original.bytes.empty());
    CHECK(original.texture && original.texture->width == 1 && original.texture->height == 1);
    const auto originalId = original.record.id;

    rt::EffectPool pool;
    CHECK(pool.loadImportedCatalog(root, manifest, error));
    rt::EffectHandle first, second;
    CHECK(pool.start("embers", {}, first, error) && pool.start("magic", {}, second, error));
    const pr::ImportedEffectAsset* shared = nullptr;
    std::size_t visits = 0;
    pool.forEachActiveLayer([&](const rt::EffectLayerView& view) {
        if (view.layer->assetId.empty()) { CHECK(!view.importedAsset); return; }
        CHECK(view.importedAsset && view.importedAsset->record.id == originalId && view.importedAsset->texture);
        if (shared) CHECK(shared == view.importedAsset);
        else shared = view.importedAsset;
        ++visits;
    });
    CHECK(visits == 2);
    CHECK(!pool.loadImportedCatalog(root, manifest, error) && pool.activeCount() == 2);
    pool.clear();

    // Same-size source edits, missing derived files and altered cache JSON
    // are explicit failures that leave the prior snapshots unchanged.
    const auto source = root / "effects/spark.png";
    const auto sourceBytes = read(source);
    auto changed = sourceBytes;
    if (!changed.empty()) changed.back() ^= 1;
    write(source, changed);
    CHECK(!pr::loadImportedEffectCatalog(root, manifest, catalog, error) && error.find("Stale") != std::string::npos);
    CHECK(catalog.assets.at("spark").record.id == originalId && !pool.loadImportedCatalog(root, manifest, error));
    CHECK(pool.start("embers", {}, first, error)); // old immutable catalog retained
    pool.clear();
    write(source, sourceBytes);
    assets::AssetDatabase database;
    CHECK(database.open(root.u8string(), (root / "cache").u8string(), &error));
    const auto derived = fs::u8path(database.derivedPath(original.record.derivedKey));
    const auto saved = read(derived);
    fs::remove(derived);
    CHECK(!pr::loadImportedEffectCatalog(root, manifest, catalog, error));
    write(derived, saved);
    auto malformed = saved;
    if (!malformed.empty()) malformed.pop_back();
    pr::ImportedEffectAssets draftAssets;
    CHECK(pr::loadImportedEffectAssets(root, manifest, catalog.recipes.at("embers"), draftAssets, error));
    CHECK(draftAssets.count("spark") && draftAssets.at("spark").texture);
    write(derived, malformed);
    CHECK(!pr::loadImportedEffectAssets(root, manifest, catalog.recipes.at("embers"), draftAssets, error));
    CHECK(draftAssets.count("spark") && draftAssets.at("spark").texture &&
          draftAssets.at("spark").bytes == std::vector<unsigned char>(saved.begin(), saved.end()));
    CHECK(!pr::loadImportedEffectCatalog(root, manifest, catalog, error));
    CHECK(catalog.assets.at("spark").texture && catalog.assets.at("spark").bytes ==
          std::vector<unsigned char>(saved.begin(), saved.end()));
    write(derived, saved);
    auto wrong = manifest;
    for (auto& reference : wrong.assets)
        if (reference.id == "spark") reference.path = "project.json";
    CHECK(!pr::loadImportedEffectCatalog(root, wrong, catalog, error) && error.find("incompatible") != std::string::npos);
    assets::AssetRecord recipeRecord;
    CHECK(database.findByPath("effects/embers.vfx.json", recipeRecord));
    const auto derivedRecipe = fs::u8path(database.derivedPath(recipeRecord.derivedKey));
    const auto recipeBytes = read(derivedRecipe);
    write(derivedRecipe, "{}");
    CHECK(!pr::loadImportedEffectCatalog(root, manifest, catalog, error) && error.find("differs") != std::string::npos);
    write(derivedRecipe, recipeBytes);
    // Detect ambiguous stable IDs from a corrupted persisted index, rather
    // than allowing find-by-path and load-by-ID to disagree.
    fuhglgraphics::io::Json indexJson;
    CHECK(fuhglgraphics::io::parseJson(index, indexJson, &error));
    for (auto& entry : indexJson.obj.at("assets").arr)
        if (entry.at("path").str == "project.json") entry.obj["id"].str = originalId.str();
    write(indexPath, fuhglgraphics::io::writeJson(indexJson));
    CHECK(!pr::loadImportedEffectCatalog(root, manifest, catalog, error) && error.find("Ambiguous") != std::string::npos);
    write(indexPath, index);
    fs::rename(root / "cache", root / "cache-backup");
    CHECK(!pr::loadImportedEffectCatalog(root, manifest, catalog, error) && !fs::exists(root / "cache"));
    fs::rename(root / "cache-backup", root / "cache");

    // A real editor PlaySession uses the same adapter when explicitly enabled.
    fuhgame::editor::Session session;
    CHECK(session.open(root, error));
    session.play().setUseImportedEffectCache(true);
    fuhglgraphics::io::Json reply;
    CHECK(session.console("game_play", reply, error));
    CHECK(session.console(R"(game_effect_start {"asset":"embers","position":[0,1,0]})", reply, error));
    if (const auto* effects = session.play().effects()) {
        bool seen = false;
        effects->forEachActiveLayer([&](const rt::EffectLayerView& view) {
            if (view.importedAsset) seen = view.importedAsset->record.id == originalId;
        });
        CHECK(seen);
    } else CHECK(false);
    CHECK(session.console("game_stop", reply, error) && !session.dirty());
    CHECK(read(indexPath) == index && read(root / "levels/workshop.json") == level);
}


// Use a self-contained, test-only glTF triangle generated from three positions
// and three indices. No external model or importer is introduced.
void writeTriangle(const fs::path& root) {
    write(root / "effects/triangle.gltf", R"GLTF({"asset":{"version":"2.0"},"buffers":[{"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAAAAABAAIA","byteLength":42}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36,"target":34962},{"buffer":0,"byteOffset":36,"byteLength":6,"target":34963}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},{"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}],"meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}],"nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0})GLTF");
}

bool writeMaterialTriangle(const fs::path& root) {
    // Material-bearing source exercises the same real importer as legacy meshes.
    const auto trianglePath = root / "effects/triangle.gltf";
    auto materialSource = read(trianglePath);
    const auto meshes = materialSource.find("\"meshes\"");
    const auto indices = materialSource.find("\"indices\":1");
    if (meshes == std::string::npos || indices == std::string::npos) {
        return false;
    }
    materialSource.insert(indices + std::string("\"indices\":1").size(), ",\"material\":0");
    materialSource.insert(meshes, "\"materials\":[{\"name\":\"test\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.25,0.15,0.75,1],\"metallicFactor\":0.2,\"roughnessFactor\":0.8},\"emissiveFactor\":[0.5,0,0.1]}],");
    write(trianglePath, materialSource);
    return true;
}

// Self-generated 2x2 RGBA PNG embedded in a glTF buffer view; explicit UVs.
void writeTexturedTriangle(const fs::path& root) {
    write(root / "effects/triangle.gltf", R"GLTF({"asset":{"version":"2.0"},"buffers":[{"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAAAAABAAIAAAAAAAAAAAAAAAAAgD8AAAAAAAAAAAAAgD+JUE5HDQoaCgAAAA1JSERSAAAAAgAAAAIIBgAAAHK2DSQAAAAQSURBVHicY2BgZfgPxjAGAB6yBBF42wKdAAAAAElFTkSuQmCC","byteLength":141}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36,"target":34962},{"buffer":0,"byteOffset":36,"byteLength":6,"target":34963},{"buffer":0,"byteOffset":44,"byteLength":24,"target":34962},{"buffer":0,"byteOffset":68,"byteLength":73}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},{"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"},{"bufferView":2,"componentType":5126,"count":3,"type":"VEC2"}],"images":[{"bufferView":3,"mimeType":"image/png"}],"textures":[{"source":0}],"materials":[{"name":"test","pbrMetallicRoughness":{"baseColorFactor":[0.25,0.15,0.75,1],"metallicFactor":0.2,"roughnessFactor":0.8,"baseColorTexture":{"index":0}},"emissiveFactor":[0.5,0,0.1]}],"meshes":[{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":2},"indices":1,"material":0}]}],"nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0})GLTF");
}

// Self-generated 2x2 RGBA normal image, constant tangent-space tilt.
void writeNormalTriangle(const fs::path& root) {
    write(root / "effects/triangle.gltf", R"GLTF({"asset":{"version":"2.0"},"buffers":[{"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAAAAABAAIAAAAAAAAAAAAAAAAAgD8AAAAAAAAAAAAAgD+JUE5HDQoaCgAAAA1JSERSAAAAAgAAAAIIBgAAAHK2DSQAAAAVSURBVHicY/zVsOA/AwMDAxMDFAAAMCIDHTg3iCMAAAAASUVORK5CYII=","byteLength":146}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36,"target":34962},{"buffer":0,"byteOffset":36,"byteLength":6,"target":34963},{"buffer":0,"byteOffset":44,"byteLength":24,"target":34962},{"buffer":0,"byteOffset":68,"byteLength":78}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},{"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"},{"bufferView":2,"componentType":5126,"count":3,"type":"VEC2"}],"images":[{"bufferView":3,"mimeType":"image/png"}],"textures":[{"source":0}],"materials":[{"name":"test","pbrMetallicRoughness":{"baseColorFactor":[0.25,0.15,0.75,1],"metallicFactor":0.2,"roughnessFactor":0.8},"emissiveFactor":[0.5,0,0.1],"normalTexture":{"index":0,"scale":1}}],"meshes":[{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":2},"indices":1,"material":0}]}],"nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0})GLTF");
}

bool prepareMeshDemo(const fs::path& source, const fs::path& root, bool material, bool textured = false, bool normal = false) {
    if (!prepare(source, root)) return false;
    pr::Manifest manifest;
    if (!pr::loadManifest(root, manifest, error)) return false;
    writeTriangle(root);
    if (normal) writeNormalTriangle(root);
    else if (textured) writeTexturedTriangle(root);
    else if (material && !writeMaterialTriangle(root)) return false;
    manifest.assets.push_back({"triangle", "effects/triangle.gltf", {}, {}, {}});
    pr::EffectDefinition recipe;
    recipe.name = "Mesh test";
    recipe.duration = 3;
    pr::EffectLayer mesh;
    mesh.id = "mesh";
    mesh.kind = pr::EffectLayerKind::Mesh;
    mesh.assetId = "triangle";
    mesh.start = .5;
    mesh.end = 2;
    mesh.size = 2.0;
    mesh.color = {0.1, 0.9, 1, 1};
    recipe.layers = {mesh};
    if (!pr::saveEffectDefinition(root, manifest, "embers", recipe, error) ||
        !pr::saveManifest(root, manifest, error)) return false;
    assets::AssetDatabase database;
    if (!database.open(root.u8string(), (root / "cache").u8string(), &error)) return false;
    database.scan();
    if (!database.importChanged().failed.empty()) return false;
    pr::ImportedEffectCatalog imported;
    if (!pr::loadImportedEffectCatalog(root, manifest, imported, error)) return false;
    const auto found = imported.assets.find("triangle");
    if (found == imported.assets.end() || !found->second.mesh) return false;
    if (!material) return true;
    const auto& snapshot = found->second.mesh->materials;
    if (!snapshot || snapshot->primitiveMaterials != std::vector<int>{0} ||
        snapshot->materials.size() != 1 || snapshot->materials.front().baseColor.x != .25f) return false;
    if (normal) return snapshot->materials.front().normalImage == 0 &&
        snapshot->materials.front().normalScale == 1.f && snapshot->materials.front().baseColorImage == -1 &&
        snapshot->images.size() == 1 && snapshot->images[0].width == 2 &&
        snapshot->images[0].height == 2 && snapshot->images[0].rgba.size() == 16 &&
        snapshot->images[0].rgba[0] == 250;
    return !textured || (snapshot->materials.front().baseColorImage == 0 &&
        snapshot->images.size() == 1 && snapshot->images[0].width == 2 &&
        snapshot->images[0].height == 2 && snapshot->images[0].rgba.size() == 16 &&
        snapshot->images[0].rgba[1] == 5);
}

void exerciseMeshCatalog(const fs::path& root) {
    pr::Manifest manifest;
    CHECK(pr::loadManifest(root, manifest, error));
    writeTriangle(root);
    CHECK(writeMaterialTriangle(root));
    manifest.assets.push_back({"triangle", "effects/triangle.gltf", {}, {}, {}});
    for (const std::string id : {"embers", "magic"}) {
        pr::EffectDefinition recipe;
        CHECK(pr::loadEffectDefinition(root, manifest, id, recipe, error));
        pr::EffectLayer mesh;
        mesh.id = "test_mesh";
        mesh.kind = pr::EffectLayerKind::Mesh;
        mesh.assetId = "triangle";
        recipe.layers.push_back(mesh);
        CHECK(pr::saveEffectDefinition(root, manifest, id, recipe, error));
    }
    CHECK(pr::saveManifest(root, manifest, error));
    assets::AssetDatabase database;
    CHECK(database.open(root.u8string(), (root / "cache").u8string(), &error));
    database.scan();
    CHECK(database.importChanged().failed.empty());
    const auto index = read(root / "cache/assetdb.json");
    pr::ImportedEffectCatalog catalog;
    CHECK(pr::loadImportedEffectCatalog(root, manifest, catalog, error));
    CHECK(catalog.assets.count("triangle") == 1 && catalog.assets.count("spark") == 1);
    if (!catalog.assets.count("triangle") || !catalog.assets.count("spark")) return;
    const auto& triangle = catalog.assets.at("triangle");
    CHECK(triangle.mesh && triangle.mesh->primitives.size() == 1 && triangle.mesh->geometryBytes > 0);
    CHECK(!catalog.assets.at("spark").mesh && catalog.assets.at("spark").texture);
    if (!triangle.mesh) return;
    CHECK(triangle.mesh->materials && triangle.mesh->materials->materials.size() == 1 &&
          triangle.mesh->materials->primitiveMaterials == std::vector<int>{0});
    if (triangle.mesh->materials && !triangle.mesh->materials->materials.empty())
        CHECK(triangle.mesh->materials->materials[0].baseColor.x == .25f);
    rt::EffectPool pool;
    CHECK(pool.loadImportedCatalog(root, manifest, error));
    rt::EffectHandle first, second;
    CHECK(pool.start("embers", {}, first, error) && pool.start("magic", {}, second, error));
    const pr::ImportedEffectMesh* shared = nullptr;
    int seen = 0;
    pool.forEachActiveLayer([&](const rt::EffectLayerView& view) {
        if (view.layer->kind != pr::EffectLayerKind::Mesh) return;
        CHECK(view.importedAsset && view.importedAsset->mesh);
        if (!view.importedAsset || !view.importedAsset->mesh) return;
        const auto* mesh = &*view.importedAsset->mesh;
        if (shared) CHECK(shared == mesh);
        shared = mesh;
        ++seen;
    });
    CHECK(seen == 2);
    pool.clear();

    // A corrupted derived pack cannot replace the last valid CPU snapshot.
    const auto derived = fs::u8path(database.derivedPath(triangle.record.derivedKey));
    const auto saved = read(derived);
    write(derived, "invalid");
    CHECK(!pr::loadImportedEffectCatalog(root, manifest, catalog, error));
    CHECK(catalog.assets.at("triangle").mesh && catalog.assets.at("triangle").mesh->geometryBytes > 0);
    CHECK(!pool.loadImportedCatalog(root, manifest, error));
    CHECK(pool.start("embers", {}, first, error));
    pool.clear();
    write(derived, saved);
    // The draft can refer to an imported asset without importing or saving
    // the draft itself. The Session uses exactly the same opt-in as Play.
    const auto recipePath = root / "effects/embers.vfx.json";
    const auto sourceRecipe = read(recipePath);
    fuhgame::editor::Session session;
    fuhglgraphics::io::Json reply;
    CHECK(session.open(root, error));
    CHECK(session.console(R"(effect_open {"asset":"embers"})", reply, error));
    session.play().setEffectAssets(false);
    CHECK(session.console("effect_preview_start", reply, error));
    auto importedPrimitive = [&]() -> const pr::ImportedEffectMesh* {
        const pr::ImportedEffectMesh* result = nullptr;
        session.effectPreview().pool().forEachActiveLayer([&](const rt::EffectLayerView& view) {
            if (view.layer->kind == pr::EffectLayerKind::Mesh && view.importedAsset && view.importedAsset->mesh)
                result = &*view.importedAsset->mesh;
        });
        return result;
    };
    CHECK(!importedPrimitive()); // recipes only
    session.play().setEffectAssets(true);
    CHECK(session.console("effect_preview_start", reply, error) && importedPrimitive()); // the normal way: from the source file
    CHECK(reply.at("notes").arr.empty());
    session.play().setUseImportedEffectCache(true);
    // The preview intentionally needs no derived copy of the recipe itself.
    assets::AssetRecord draftRecord;
    CHECK(database.findByPath("effects/embers.vfx.json", draftRecord));
    const auto derivedDraft = fs::u8path(database.derivedPath(draftRecord.derivedKey));
    const auto savedDraft = read(derivedDraft);
    write(derivedDraft, "invalid draft cache");
    CHECK(session.console("effect_preview_start", reply, error));
    write(derivedDraft, savedDraft);
    const auto* originalMesh = importedPrimitive();
    CHECK(originalMesh);
    // Destroy the on-disk pack: existing immutable bytes still serve Seek
    // and a value-only draft edit, but explicit Start must reject corruption.
    write(derived, "invalid");
    CHECK(session.console(R"(effect_preview_seek {"seconds":0})", reply, error));
    CHECK(importedPrimitive() == originalMesh && session.effectPreview().paused());
    CHECK(session.console(R"(effect_patch_layer {"layer":"test_mesh","changes":{"size":2}})", reply, error));
    CHECK(importedPrimitive() == originalMesh && session.effectPreview().paused());
    CHECK(!session.console("effect_preview_start", reply, error) && importedPrimitive() == originalMesh);
    write(derived, saved);
    CHECK(session.console("effect_preview_start", reply, error) && importedPrimitive());
    CHECK(session.console(R"(effect_close {"discard":true})", reply, error) && !session.effectPreview().open());
    CHECK(read(recipePath) == sourceRecipe && !session.dirty());
    CHECK(read(root / "cache/assetdb.json") == index);
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 4 && (std::string(argv[1]) == "--prepare-mesh-demo" ||
                      std::string(argv[1]) == "--prepare-mesh-material-demo" ||
                      std::string(argv[1]) == "--prepare-mesh-texture-demo" ||
                      std::string(argv[1]) == "--prepare-mesh-normal-demo")) {
        const bool textured = std::string(argv[1]) == "--prepare-mesh-texture-demo";
        const bool normal = std::string(argv[1]) == "--prepare-mesh-normal-demo";
        if (prepareMeshDemo(argv[2], argv[3], textured || normal ||
            std::string(argv[1]) == "--prepare-mesh-material-demo", textured, normal)) return 0;
        std::cerr << "Cannot prepare mesh fixture: " << error << '\n'; return 1;
    }
    if (argc == 4 && std::string(argv[1]) == "--prepare-ribbon-demo") {
        if (prepare(argv[2], argv[3], true)) return 0;
        std::cerr << "Cannot prepare ribbon fixture: " << error << '\n'; return 1;
    }
    if (argc == 4 && std::string(argv[1]) == "--prepare-decal-demo") {
        if (prepare(argv[2], argv[3], false, true)) return 0;
        std::cerr << "Cannot prepare decal fixture: " << error << '\n'; return 1;
    }
    if (argc == 4 && std::string(argv[1]) == "--prepare-demo") {
        if (prepare(argv[2], argv[3])) return 0;
        std::cerr << "Cannot prepare disposable database fixture: " << error << '\n'; return 1;
    }
    if (argc != 2) return 2;
    const auto root = fs::temp_directory_path() / ("fuhgame-effect-assets-" + std::to_string(std::random_device{}()));
    if (!prepare(argv[1], root)) { std::cerr << error << '\n'; return 1; }
    struct Cleanup {
        fs::path root;
        ~Cleanup() { std::error_code ignored; fs::remove_all(root, ignored); }
    } cleanup{root};
    exercise(root);
    exerciseMeshCatalog(root);
    if (!failures) std::cout << "Imported VFX snapshot, validation, shared assets and editor isolation passed\n";
    return failures ? 1 : 0;
}

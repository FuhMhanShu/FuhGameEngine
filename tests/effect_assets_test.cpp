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

bool prepare(const fs::path& source, const fs::path& destination) {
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
    for (const std::string id : {"embers", "magic"}) {
        pr::EffectDefinition recipe;
        if (!pr::loadEffectDefinition(destination, manifest, id, recipe, error)) return false;
        recipe.layers.front().assetId = "spark";
        if (!pr::saveEffectDefinition(destination, manifest, id, recipe, error)) return false;
    }
    if (!pr::saveManifest(destination, manifest, error)) return false;
    assets::AssetDatabase database;
    if (!database.open(destination.u8string(), (destination / "cache").u8string(), &error)) return false;
    database.scan();
    return database.importChanged().failed.empty();
}

void exercise(const fs::path& root) {
    pr::Manifest manifest;
    CHECK(pr::loadManifest(root, manifest, error));
    const auto level = read(root / "levels/workshop.json");
    const auto indexPath = root / "cache/assetdb.json";
    const auto index = read(indexPath);
    pr::ImportedEffectCatalog catalog;
    CHECK(pr::loadImportedEffectCatalog(root, manifest, catalog, error));
    CHECK(catalog.recipes.size() == 4 && catalog.assets.size() == 1);
    if (catalog.assets.size() != 1) return;
    const auto& original = catalog.assets.at("spark");
    CHECK(original.record.id.valid() && original.record.path == "effects/spark.png" && !original.bytes.empty());
    const auto originalId = original.record.id;

    rt::EffectPool pool;
    CHECK(pool.loadImportedCatalog(root, manifest, error));
    rt::EffectHandle first, second;
    CHECK(pool.start("embers", {}, first, error) && pool.start("magic", {}, second, error));
    const pr::ImportedEffectAsset* shared = nullptr;
    std::size_t visits = 0;
    pool.forEachActiveLayer([&](const rt::EffectLayerView& view) {
        if (view.layer->assetId.empty()) { CHECK(!view.importedAsset); return; }
        CHECK(view.importedAsset && view.importedAsset->record.id == originalId);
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
} // namespace

int main(int argc, char** argv) {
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
    if (!failures) std::cout << "Imported VFX snapshot, validation, shared assets and editor isolation passed\n";
    return failures ? 1 : 0;
}

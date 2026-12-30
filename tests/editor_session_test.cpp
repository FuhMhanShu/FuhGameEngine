#include <fuhgame/editor/session.hpp>
#include <fuhgame/project/level_world.hpp>
#include <fuhgame/audio/device.hpp>
#include <fuhgame/project/project_template.hpp>
#include <fuhgame/runtime/play_audio.hpp>
#include <fuhglgraphics/scene/node.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <sstream>

namespace fs = std::filesystem;
namespace ed = fuhgame::editor;
using fuhglgraphics::io::Json;
using fuhglgraphics::io::parseJson;

namespace {
struct TempDir {
    fs::path path;
    ~TempDir() { if (!path.empty()) { std::error_code ec; fs::remove_all(path, ec); } }
};
fs::path makeTemp(const std::string& name) {
    for (int i = 0; i < 100; ++i) {
        auto path = fs::temp_directory_path() / (name + std::to_string(i));
        if (fs::create_directory(path)) return path;
    }
    return {};
}

// geo_import with an offline fetcher that copies a 65 x 65 px crop of the
// FuhGlGraphics Plauen sample (heightmap, sidecar, OSM features).
bool geoImportChecks(const fs::path& project, const fs::path& fixtures) {
    TempDir temporary{makeTemp("fuhgame-editor-geo-")};
    if (temporary.path.empty()) return false;
    fs::copy(project, temporary.path, fs::copy_options::recursive);
    std::string error;
    Json response;
    auto check = [&](bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << '\n';
        return ok;
    };
    int downloads = 0;
    bool failNext = false;
    ed::GeoFetcher fetcher = [&](const ed::GeoRequest& request, const fs::path& prefix, std::string& message) {
        ++downloads;
        if (request.zoom != 15 || !request.features || request.bbox[0] != 12.13) { message = "unexpected request"; return false; }
        for (const char* suffix : {".png", ".json", "_osm.json"}) {
            auto target = prefix; target += suffix;
            fs::copy_file(fixtures / (std::string("plauen-mini") + suffix), target);
            if (failNext) { message = "network down"; return false; } // Leaves a partial download behind.
        }
        return true;
    };
    const auto request = std::string(R"(geo_import {"id":"plauen","bbox":[12.13,50.49,12.14,50.495],"zoom":15,"grid":65})");
    ed::Session session;
    if (!check(session.open(temporary.path, error), "Open geo fixture") ||
        !check(!session.console(request, response, error) && error.find("not set up") != std::string::npos, "No fetcher configured")) return false;
    session.setGeoFetcher(fetcher);
    if (!check(!session.console(R"(geo_import {"id":"plauen","bbox":[12.14,50.49,12.13,50.495],"zoom":15})", response, error), "Reject unordered bbox") ||
        !check(!session.console(R"(geo_import {"id":"plauen","bbox":[12,50,13,51],"zoom":15})", response, error), "Reject huge bbox") ||
        !check(!session.console(R"(geo_import {"id":"plauen","bbox":[12.13,50.49,12.14,50.495],"zoom":15,"path":"/tmp"})", response, error), "Reject extra argument") ||
        !check(downloads == 0, "No download for invalid requests")) return false;
    failNext = true;
    if (!check(!session.console(request, response, error) && error.find("network down") != std::string::npos, "Failed download") ||
        !check(!fs::exists(temporary.path / "assets/geo/plauen.png") && !fs::exists(temporary.path / "assets/geo/.import-plauen") &&
               !session.dirty() && !session.canUndo(), "Failed download leaves no files or edits")) return false;
    failNext = false;
    if (!check(session.console(request, response, error), "Import") ||
        !check(session.world() && session.world()->sizeX > 150.f && session.world()->sizeX < 250.f, "Real-scale world") ||
        !check(session.manifest().assets.size() == 4 && session.level().world && session.level().world->grid == 65 &&
               session.level().world->featuresAssetId == "plauen-osm" && session.dirty(), "Assets and level world") ||
        !check(fs::exists(temporary.path / "assets/geo/plauen_osm.json") && !fs::exists(temporary.path / "assets/geo/.import-plauen"), "Published files")) return false;
    const auto world = session.world();
    const float ground = world->heightAt(1.f, -1.f); // platform stands at x 1, z -1
    if (!check(session.console(R"(level_snap_to_ground {"id":"platform"})", response, error) &&
               std::abs(session.anchor("platform")->translation.y - ground) < 1e-4f && ground > 1.f, "Snap to ground") ||
        !check(session.console("command_undo", response, error) && session.anchor("platform")->translation.y == 0.4f, "Undo snap")) return false;
    if (!check(session.console(R"(level_set_transform {"id":"platform","translation":[0,5,0],"rotation-degrees":[0,0,0],"scale":[1,1,1]})", response, error) &&
               session.world() == world, "Placement edit reuses the generated world") ||
        !check(session.console("command_undo", response, error) && session.console("command_undo", response, error) &&
               !session.world() && session.manifest().assets.size() == 2 && !session.dirty(), "Undo import") ||
        !check(fs::exists(temporary.path / "assets/geo/plauen.png"), "Undo keeps downloaded files") ||
        !check(!session.console(request, response, error) && error.find("file exists") != std::string::npos, "Never overwrite downloads") ||
        !check(session.console("command_redo", response, error) && session.world() == world, "Redo reuses the generated world") ||
        !check(session.console("project_info", response, error) && response.at("world").at("heightmapAsset").asString() == "plauen-heightmap", "World info") ||
        !check(session.console("project_save", response, error) && !session.dirty(), "Save manifest and level")) return false;
    ed::Session reopened;
    if (!check(reopened.open(temporary.path, error) && reopened.world() && reopened.manifest().assets.size() == 4 &&
               reopened.level().formatVersion == 2, "Reopen geo level") ||
        !check(downloads == 2, "Exactly the two attempted downloads")) return false;
    return true;
}
// geo_import location forms: place (geocoded via an injected resolver) and
// center + radiusMeters (pure math), plus the mutual-exclusion validation.
bool geoImportLocationChecks(const fs::path& project, const fs::path& fixtures) {
    TempDir temporary{makeTemp("fuhgame-editor-geo-loc-")};
    if (temporary.path.empty()) return false;
    fs::copy(project, temporary.path, fs::copy_options::recursive);
    std::string error;
    Json response;
    auto check = [&](bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << '\n';
        return ok;
    };
    ed::GeoRequest lastRequest;
    ed::GeoFetcher fetcher = [&](const ed::GeoRequest& request, const fs::path& prefix, std::string& message) {
        lastRequest = request;
        for (const char* suffix : {".png", ".json", "_osm.json"}) {
            auto target = prefix; target += suffix;
            fs::copy_file(fixtures / (std::string("plauen-mini") + suffix), target);
        }
        return true;
    };
    ed::GeoResolver resolver = [](const std::string& query, std::array<double, 4>& bbox,
                                 std::string& displayName, std::string& message) {
        if (query != "Plauen") { message = "unknown place"; return false; }
        bbox = {12.13, 50.49, 12.14, 50.495};
        displayName = "Plauen, Sachsen, Germany";
        return true;
    };
    ed::Session session;
    if (!check(session.open(temporary.path, error), "Open fixture") ||
        !check(!session.console(R"(geo_import {"id":"x","place":"Plauen","zoom":15})", response, error) &&
               error.find("geocoding is not set up") != std::string::npos, "place needs a resolver")) return false;
    session.setGeoFetcher(fetcher);
    session.setGeoResolver(resolver);
    if (!check(!session.console(R"(geo_import {"id":"x","place":"Plauen","bbox":[12.13,50.49,12.14,50.495],"zoom":15})", response, error) &&
               error.find("exactly one") != std::string::npos, "Reject bbox + place") ||
        !check(!session.console(R"(geo_import {"id":"x","place":"Plauen","center":[12.13,50.49],"radiusMeters":500,"zoom":15})", response, error) &&
               error.find("exactly one") != std::string::npos, "Reject place + center") ||
        !check(!session.console(R"(geo_import {"id":"x","center":[12.13,50.49],"zoom":15})", response, error) &&
               error.find("radiusMeters") != std::string::npos, "center needs radiusMeters") ||
        !check(!session.console(R"(geo_import {"id":"x","center":[12.13,50.49],"radiusMeters":0,"zoom":15})", response, error) ||
               !session.console(R"(geo_import {"id":"x","center":[12.13,50.49],"radiusMeters":200000,"zoom":15})", response, error),
               "radiusMeters range 1..100000") ||
        !check(!session.console(R"(geo_import {"id":"x","place":"Nowhere","zoom":15})", response, error) &&
               error.find("unknown place") != std::string::npos, "Resolver error propagates")) return false;
    if (!check(session.console(R"(geo_import {"id":"geo-place","place":"Plauen","zoom":15})", response, error), "place import") ||
        !check(response.at("place").asString() == "Plauen, Sachsen, Germany" && response.at("bbox").isArray() &&
               response.at("bbox").size() == 4 && response.at("bbox")[0].asNumber() == 12.13, "place response has bbox + name") ||
        !check(lastRequest.bbox[0] == 12.13 && lastRequest.bbox[3] == 50.495, "Fetcher saw the geocoded bbox") ||
        !check(session.world() && session.manifest().assets.size() == 4, "place import registered assets")) return false;
    if (!check(session.console(R"(geo_import {"id":"geo-center","center":[12.135,50.4925],"radiusMeters":400,"zoom":15})", response, error), "center import") ||
        !check(response.at("bbox").isArray() && response.at("bbox").size() == 4, "center response has bbox")) return false;
    const auto& bb = response.at("bbox");
    const double midLon = 0.5 * (bb[0].asNumber() + bb[2].asNumber());
    const double midLat = 0.5 * (bb[1].asNumber() + bb[3].asNumber());
    if (!check(std::abs(midLon - 12.135) < 1e-9 && std::abs(midLat - 50.4925) < 1e-9 &&
               bb[0].asNumber() < bb[2].asNumber() && bb[1].asNumber() < bb[3].asNumber() &&
               bb[2].asNumber() - bb[0].asNumber() <= 0.25 && bb[3].asNumber() - bb[1].asNumber() <= 0.25,
               "center/radius bbox is symmetric, ordered and within limits")) return false;
    return true;
}
std::string fileText(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// Play runs in its own registry, scene and collision; it never touches the
// document, the history or project files, and stop releases everything.
bool playChecks(const fs::path& plainProject, const fs::path& geoProject) {
    std::string error;
    Json response;
    auto check = [&](bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << '\n';
        return ok;
    };
    ed::Session plain;
    // A level without a world plays on flat ground sized to its placements.
    if (!check(plain.open(plainProject, error) && plain.console("game_play", response, error) &&
               std::abs(plain.play().playerFeet().y) < .02f, "Play on flat ground") ||
        !check(plain.console(R"(game_step {"ticks":30,"move":[1,0]})", response, error) &&
               plain.play().playerFeet().x > 0.5f && plain.play().grounded(), "Walk on flat ground") ||
        !check(plain.console("game_stop", response, error) && !plain.dirty() && !plain.world(), "Flat world stays runtime-only")) return false;
    ed::Session session;
    const auto levelBytes = fileText(geoProject / "levels/town.json");
    const auto manifestBytes = fileText(geoProject / "project.json");
    if (!check(session.open(geoProject, error), "Open geo demo") ||
        !check(!session.console(R"(game_step {"ticks":1})", response, error), "Step needs a running game") ||
        !check(session.console("game_play", response, error) && response.at("running").asBool(false) &&
               response.at("collisionChunks").number > 0 && response.at("entities").number >= 3, "Play")) return false;
    const auto& play = session.play();
    const auto start = play.playerFeet();
    const auto direction = play.spawnDirection();
    const auto move = std::string(R"(game_step {"ticks":60,"move":[)") + std::to_string(direction.x) + "," + std::to_string(direction.z) + "]}";
    if (!check(session.console(move, response, error) && response.at("ticks").number == 60, "Step") ||
        !check(fuhgl::math::length(play.playerFeet() - start) > 0.5f, "Player moved")) return false;
    const auto moved = play.playerFeet();
    if (!check(session.console(R"(level_set_transform {"id":"spawn","translation":[30,0,30],"rotation-degrees":[0,0,0],"scale":[1,1,1]})", response, error) &&
               play.playerFeet().x == moved.x && play.ticks() == 60 && session.dirty(), "Edits do not reach the running game") ||
        !check(session.console("command_undo", response, error) && !session.dirty() && !session.canUndo(), "Play adds no history")) return false;
    if (!check(session.console(R"(game_pause {"paused":true})", response, error) &&
               session.play().update(1.0, {}, error) && play.ticks() == 60, "Paused clock") ||
        !check(session.console(R"(game_step {"ticks":1})", response, error) && play.ticks() == 61, "Single step while paused") ||
        !check(!session.console("game_play", response, error), "No second run") ||
        !check(session.console("game_stop", response, error) && !response.at("running").asBool(true) &&
               play.entityCount() == 0 && play.activeChunks() == 0, "Stop releases the runtime") ||
        !check(fileText(geoProject / "levels/town.json") == levelBytes && fileText(geoProject / "project.json") == manifestBytes &&
               !session.dirty(), "Project files and document unchanged") ||
        !check(session.console("game_play", response, error) && play.ticks() == 0 &&
               play.playerFeet().x == start.x && play.playerFeet().z == start.z, "Fresh run from the document")) return false;
    return true;
}
// Period props ("Dinge"): prop_create writes a prefab with a prop.period
// component (never overwriting), registers it and optionally places it as one
// undo step; the editor bakes the mesh and play runs collide with it.
bool propChecks(const fs::path& source) {
    std::string error;
    Json response;
    auto check = [&](bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << '\n';
        return ok;
    };
    TempDir temporary{makeTemp("fuhgame-prop-test-")};
    if (temporary.path.empty()) return false;
    fs::copy(source, temporary.path, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    ed::Session session;
    if (!check(session.open(temporary.path, error) && session.periodProps().empty(), "Open prop fixture") ||
        !check(session.console(R"(prop_catalog {"era":"antique"})", response, error) && response.at("kinds").size() == 30 &&
               response.at("kinds")[15].at("kind").str == "amphora" && response.at("kinds")[15].at("family").str == "container", "Catalog") ||
        !check(!session.console(R"(prop_catalog {"era":"future"})", response, error), "Reject unknown era") ||
        !check(!session.console(R"(prop_create {"era":"medieval","kind":"spaceship"})", response, error) &&
               !fs::exists(temporary.path / "prefabs/props"), "Reject unknown kind without files") ||
        !check(!session.console(R"(prop_create {"era":"medieval","kind":"crate","wear":2})", response, error), "Reject wear out of range") ||
        !check(!session.canUndo(), "Rejected requests add no history")) return false;
    if (!check(session.console(R"(prop_create {"era":"medieval","kind":"crate","seed":3,"translation":[0,0,-2]})", response, error) &&
               response.at("asset").str == "medieval-crate-3" && response.at("placement").str == "medieval-crate-3-1" &&
               response.at("created").asBool(false) && session.selection() == "medieval-crate-3-1", "Create and place") ||
        !check(fs::exists(temporary.path / "prefabs/props/medieval-crate-3.json") && session.manifest().assets.size() == 3, "Prefab and manifest") ||
        !check(session.periodProps().size() == 1 && !session.periodProps()[0].mesh.vertices.empty() &&
               session.periodProps()[0].placement == "medieval-crate-3-1", "Baked prop")) return false;
    const auto bounds = session.periodProps()[0].bounds;
    if (!check(bounds.minimum.z < -2.f && bounds.maximum.z > -2.f && bounds.minimum.y >= -0.01f && bounds.maximum.y > 0.2f, "World bounds") ||
        !check(session.console(R"(prop_create {"era":"medieval","kind":"crate","seed":3})", response, error) &&
               !response.at("created").asBool(true) && session.manifest().assets.size() == 3, "Same prop is reused") ||
        !check(session.console(R"(level_place {"prefabAsset":"medieval-crate-3","translation":[3,0,0]})", response, error) &&
               session.periodProps().size() == 2, "Place the prop prefab again")) return false;
    // Do not overwrite: a file with other content blocks the ID.
    { std::ofstream other(temporary.path / "prefabs/props/medieval-crate-4.json", std::ios::binary); other << "{}\n"; }
    if (!check(!session.console(R"(prop_create {"era":"medieval","kind":"crate","seed":4})", response, error) &&
               error.find("exists") != std::string::npos && fileText(temporary.path / "prefabs/props/medieval-crate-4.json") == "{}\n", "Never overwrite")) return false;
    // Play: the crate blocks the walk north.
    if (!check(session.console("game_play", response, error), "Play with props") ||
        !check(session.play().props().size() == 2, "Props in the run") ||
        !check(session.console(R"(game_step {"ticks":120,"move":[0,-1]})", response, error) &&
               session.play().playerFeet().z > bounds.maximum.z, "Prop blocks the player") ||
        !check(session.console("game_stop", response, error), "Stop")) return false;
    // prop_set_detail: fewer polygons for this placement only, undoable, copied, saved and played.
    const auto triangles = [](const auto& props, const std::string& id) -> std::size_t {
        for (const auto& prop : props) if (prop.placement == id) return prop.mesh.indices.size()/3;
        return 0;
    };
    const auto full = triangles(session.periodProps(), "medieval-crate-3-1");
    if (!check(session.console(R"(prop_set_detail {"id":"medieval-crate-3-1","percent":25})", response, error) &&
               response.at("percent").number == 25 && response.at("fullTriangles").number == double(full) &&
               response.at("triangles").number <= full*0.25 && response.at("triangles").number > full*0.15, "Reduce polygons") ||
        !check(triangles(session.periodProps(), "medieval-crate-3-2") == full, "Other placements keep the full mesh") ||
        !check(session.console(R"(level_inspect {"id":"medieval-crate-3-1"})", response, error) &&
               response.at("percent").number == 25, "Inspect the detail") ||
        !check(session.periodProps()[0].bounds.maximum.y == bounds.maximum.y, "Collision box unchanged") ||
        !check(!session.console(R"(prop_set_detail {"id":"medieval-crate-3-1","percent":4})", response, error) &&
               !session.console(R"(prop_set_detail {"id":"medieval-crate-3-1","percent":50.5})", response, error) &&
               !session.console(R"(prop_set_detail {"id":"nobody","percent":50})", response, error), "Reject bad values") ||
        !check(session.console("game_play", response, error) &&
               triangles(session.play().props(), "medieval-crate-3-1") == triangles(session.periodProps(), "medieval-crate-3-1") &&
               session.console("game_stop", response, error), "Play uses the reduced mesh") ||
        !check(session.console(R"(level_duplicate {"id":"medieval-crate-3-1"})", response, error) &&
               triangles(session.periodProps(), session.selection()) == triangles(session.periodProps(), "medieval-crate-3-1"), "Copy keeps the detail") ||
        !check(session.console("command_undo", response, error) && session.console("command_undo", response, error) &&
               triangles(session.periodProps(), "medieval-crate-3-1") == full, "Undo restores the mesh")) return false;
    std::string plain; // a placement without period prop
    for (const auto& placement : session.placements()) if (placement.id.rfind("medieval", 0) != 0) plain = placement.id;
    if (!check(!plain.empty() && !session.console("prop_set_detail {\"id\":\"" + plain + "\",\"percent\":50}", response, error) &&
               error.find("period prop") != std::string::npos, "Only for period props")) return false;
    // Undo: the placement, then the manifest entry go; the file stays for redo.
    if (!check(session.console("command_undo", response, error) && session.periodProps().size() == 1, "Undo placement") ||
        !check(session.console("command_undo", response, error) && session.periodProps().empty() &&
               session.manifest().assets.size() == 2 && fs::exists(temporary.path / "prefabs/props/medieval-crate-3.json"), "Undo create keeps the file") ||
        !check(session.console("command_redo", response, error) && session.periodProps().size() == 1, "Redo create") ||
        !check(session.console(R"(prop_set_detail {"id":"medieval-crate-3-1","percent":40})", response, error), "Reduce before saving") ||
        !check(session.console("project_save", response, error), "Save")) return false;
    ed::Session reopened;
    if (!check(reopened.open(temporary.path, error) && reopened.periodProps().size() == 1 &&
               reopened.periodProps()[0].detailPercent == 40 &&
               reopened.manifest().assets.size() == 3, "Reopen with props")) return false;
    return true;
}
// Shared setup for the small genre-neutral physics examples (P4.7): copy the
// project, open it, run physics_check and play it headless.
struct ExampleRun {
    TempDir temporary;
    ed::Session session;
    Json response;
    std::string error;
    bool call(const std::string& command) { return session.console(command, response, error); }
    bool check(bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << " / " << fuhglgraphics::io::writeJson(response) << '\n';
        return ok;
    }
    bool open(const fs::path& source, const char* tag) {
        temporary.path = makeTemp(tag);
        if (temporary.path.empty()) return false;
        fs::copy(source, temporary.path, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
        return session.open(temporary.path, error) && call("physics_check") && response.at("ok").asBool();
    }
    Json center(const std::string& placement) {
        for (const auto& body : response.at("bodies").at("list").arr)
            if (body.at("placement").str == placement) return body.at("center");
        return Json{};
    }
};

// Asset browser data: manifest v2 categories and tags, asset_list/asset_info
// (the same filter the editor shows), asset_set_info with undo, missing files.
bool assetBrowserChecks(const fs::path& source) {
    ExampleRun run;
    const auto call = [&](const std::string& command) { return run.call(command); };
    if (!run.check(run.open(source, "fuhgame-asset-browser-test-") && run.session.manifest().formatVersion == 2,
                   "Open the v1 fixture as v2")) return false;
    std::string furniture;
    if (!run.check(call(R"(prop_catalog {"era":"medieval"})"), "Catalog")) return false;
    for (const auto& item : run.response.at("kinds").arr)
        if (item.at("family").str == "furniture") { furniture = item.at("kind").str; break; }
    if (!run.check(!furniture.empty() &&
                   call(R"(prop_create {"era":"medieval","kind":"crate","seed":3,"translation":[0,0,-2]})") &&
                   call(R"(prop_create {"era":"antique","kind":"amphora","seed":1})") &&
                   call(R"(prop_create {"era":"medieval","kind":")" + furniture + R"(","seed":5})"), "Create props")) return false;
    if (!run.check(call(R"(asset_list {"category":"kisten"})") && run.response.at("assets").size() == 2 &&
                   call(R"(asset_list {"query":"CRATE"})") && run.response.at("assets").size() == 1 &&
                   run.response.at("assets")[0].at("category").str == "kisten" &&
                   run.response.at("assets")[0].at("tags")[0].str == "medieval" &&
                   call(R"(asset_list {"tag":"antique"})") && run.response.at("assets").size() == 1 &&
                   call(R"(asset_list {"category":"moebel"})") && run.response.at("assets").size() == 1 &&
                   call(R"(asset_list {"category":"gibt-es-nicht"})") && run.response.at("assets").size() == 0 &&
                   !call(R"(asset_list {"colour":"red"})") && !call(R"(asset_list {"query":3})"),
                   "asset_list filters by category, tag and text")) return false;
    // Counts cover the whole project; files are classified by kind when no category is set.
    int total = 0;
    bool physics = false;
    if (!run.check(call("asset_list {}"), "List all")) return false;
    for (const auto& entry : run.response.at("categories").arr) {
        total += int(entry.at("count").number);
        physics = physics || entry.at("category").str == "physik";
    }
    if (!run.check(total == int(run.session.manifest().assets.size()) && physics &&
                   run.response.at("assets").size() == run.session.manifest().assets.size(), "Category counts")) return false;
    // asset_info: usage and size.
    if (!run.check(call(R"(asset_info {"id":"medieval-crate-3"})") && run.response.at("usedBy").size() == 1 &&
                   run.response.at("usedBy")[0].str == "medieval-crate-3-1" && run.response.at("bytes").number > 50 &&
                   run.response.at("present").asBool(false) && !call(R"(asset_info {"id":"nope"})") &&
                   !call("asset_info {}"), "asset_info")) return false;
    // Edit metadata: undoable, validated, automatic category with an empty string.
    if (!run.check(call(R"(asset_set_info {"id":"medieval-crate-3","category":"truhen","tags":["holz","alt"]})") &&
                   call(R"(asset_list {"category":"truhen","tag":"holz"})") && run.response.at("assets").size() == 1, "Set category and tags") ||
        !run.check(!call(R"(asset_set_info {"id":"medieval-crate-3","category":"Möbel!"})") &&
                   !call(R"(asset_set_info {"id":"medieval-crate-3","tags":["a","a"]})") &&
                   !call(R"(asset_set_info {"id":"medieval-crate-3"})") && !call(R"(asset_set_info {"id":"nope","tags":[]})"),
                   "Invalid metadata is rejected")) return false;
    if (!run.check(call("command_undo") && call(R"(asset_info {"id":"medieval-crate-3"})") &&
                   run.response.at("category").str == "kisten" && run.response.at("tags").size() == 2 &&
                   run.response.at("tags")[0].str == "medieval", "Undo restores the metadata") ||
        !run.check(call("command_redo") && call(R"(asset_set_info {"id":"medieval-crate-3","category":""})") &&
                   call(R"(asset_info {"id":"medieval-crate-3"})") && run.response.at("category").str == "props" &&
                   !run.response.at("categoryExplicit").asBool(true), "Empty category means automatic")) return false;
    // A missing file is shown, not hidden.
    fs::remove(run.temporary.path / "prefabs/props/antique-amphora-1.json");
    if (!run.check(call(R"(asset_list {"query":"amphora"})") && run.response.at("assets").size() == 1 &&
                   !run.response.at("assets")[0].at("present").asBool(true) &&
                   run.response.at("assets")[0].at("problem").str.find("antique-amphora-1") != std::string::npos &&
                   call(R"(asset_info {"id":"antique-amphora-1"})") && !run.response.at("present").asBool(true) &&
                   run.response.at("bytes").type == Json::Type::Null, "Missing asset is reported")) return false;
    // Save writes v2 with the metadata; the project reloads unchanged.
    if (!run.check(call(R"(asset_set_info {"id":"medieval-crate-3","category":"truhen","tags":["holz"]})") && call("project_save"), "Save")) return false;
    ed::Session reopened;
    if (!run.check(reopened.open(run.temporary.path, run.error) && reopened.manifest().formatVersion == 2, "Reopen")) return false;
    const auto& assets = reopened.manifest().assets;
    const auto crate = std::find_if(assets.begin(), assets.end(), [](const auto& a) { return a.id == "medieval-crate-3"; });
    return run.check(crate != assets.end() &&
                     crate->category == "truhen" && crate->tags == std::vector<std::string>{"holz"} &&
                     fileText(run.temporary.path / "project.json").find("\"formatVersion\": 2") != std::string::npos,
                     "Reload keeps categories and tags");
}
// Runtime building blocks: body_create / trigger_create write prefabs with
// physics.body / trigger.zone components; play runs let bodies fall and
// zones fire once with their message.
bool cameraChecks(const fs::path& source) {
    std::string error;
    Json response;
    auto check = [&](bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << '\n';
        return ok;
    };
    TempDir temporary{makeTemp("fuhgame-camera-test-")};
    if (temporary.path.empty()) return false;
    fs::copy(source, temporary.path, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    using fuhgame::project::LevelCamera;
    ed::Session session;
    if (!check(session.open(temporary.path, error) && session.level().camera == LevelCamera::Behind, "Default camera") ||
        !check(!session.console(R"(level_set_camera {"camera":"side"})", response, error), "Reject unknown camera") ||
        !check(session.console(R"(level_set_camera {"camera":"above"})", response, error) &&
               response.at("camera").str == "above" && session.level().camera == LevelCamera::Above, "Set camera") ||
        !check(session.console("command_undo", response, error) && session.level().camera == LevelCamera::Behind, "Undo camera") ||
        !check(session.console("command_redo", response, error) && session.console("project_info", response, error) &&
               response.at("camera").str == "above", "Redo camera") ||
        !check(session.console("project_save", response, error), "Save camera")) return false;
    ed::Session reopened;
    if (!check(reopened.open(temporary.path, error) && reopened.level().camera == LevelCamera::Above, "Camera survives reload")) return false;

    // Weather and time of day of the level (AUD-5): validated, merged, undoable, saved, removable.
    if (!check(!reopened.level().ambience, "No ambience by default") ||
        !check(!reopened.console(R"(level_set_ambience {"weather":"hail"})", response, error), "Reject unknown weather") ||
        !check(!reopened.console(R"(level_set_ambience {"weather":"rain","wind":2})", response, error), "Reject wind out of range") ||
        !check(!reopened.console(R"(level_set_ambience {"weather":"rain","fog":1})", response, error), "Reject unknown field") ||
        !check(reopened.console(R"(level_set_ambience {"weather":"storm","timeOfDay":22})", response, error) &&
               reopened.level().ambience && reopened.level().ambience->weather == "storm" &&
               reopened.level().ambience->timeOfDay == 22 && reopened.level().ambience->wind == 0.3, "Set ambience") ||
        !check(reopened.console(R"(level_set_ambience {"weather":"rain"})", response, error) &&
               reopened.level().ambience->weather == "rain" && reopened.level().ambience->timeOfDay == 22, "Keep unchanged fields") ||
        !check(reopened.console("command_undo", response, error) && reopened.level().ambience->weather == "storm", "Undo ambience") ||
        !check(reopened.console("project_info", response, error) && response.at("ambience").at("weather").str == "storm", "Ambience in project_info") ||
        !check(reopened.console("project_save", response, error), "Save ambience")) return false;
    ed::Session third;
    if (!check(third.open(temporary.path, error) && third.level().ambience && third.level().ambience->weather == "storm", "Ambience survives reload") ||
        !check(third.console(R"(level_set_ambience {"weather":"none"})", response, error) && !third.level().ambience, "Remove ambience") ||
        !check(third.console("command_undo", response, error) && third.level().ambience, "Undo removing the ambience")) return false;
    return true;
}

bool gameObjectChecks(const fs::path& source) {
    std::string error;
    Json response;
    auto check = [&](bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << '\n';
        return ok;
    };
    TempDir temporary{makeTemp("fuhgame-body-test-")};
    if (temporary.path.empty()) return false;
    fs::copy(source, temporary.path, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    ed::Session session;
    if (!check(session.open(temporary.path, error) && session.gameObjects().empty(), "Open body fixture") ||
        !check(!session.console(R"(body_create {"shape":"cube"})", response, error) &&
               !fs::exists(temporary.path / "prefabs/game"), "Reject unknown shape without files") ||
        !check(!session.console(R"(body_create {"shape":"box","size":[0,1,1]})", response, error), "Reject zero size") ||
        !check(!session.console(R"(body_create {"shape":"box","ccd":1})", response, error), "Reject non-boolean CCD") ||
        !check(!session.console(R"(trigger_create {"who":"ghosts"})", response, error), "Reject unknown who") ||
        !check(!session.canUndo(), "Rejected requests add no history")) return false;
    // Where the player starts: the zone goes 4 m north of it.
    if (!check(session.console("game_play", response, error), "Play to find the spawn")) return false;
    const auto spawn = session.play().playerFeet();
    if (!check(session.console("game_stop", response, error), "Stop")) return false;
    const auto at = [](float x, float y, float z) {
        std::ostringstream text; text << '[' << x << ',' << y << ',' << z << ']'; return text.str();
    };
    if (!check(session.console(R"(body_create {"shape":"ball","size":[0.6,0.6,0.6],"bounce":0.7,"translation":)" +
                               at(spawn.x + 3, spawn.y + 3, spawn.z) + "}", response, error) &&
               response.at("asset").str == "ball-1" && response.at("placement").str == "ball-1-1" &&
               response.at("created").asBool(false) && session.selection() == "ball-1-1", "Create and place a ball") ||
        !check(fs::exists(temporary.path / "prefabs/game/ball-1.json") && session.gameObjects().size() == 1 &&
               session.gameObjects()[0].body && session.gameObjects()[0].body->shape == "ball" &&
               session.gameObjects()[0].body->continuousCollision &&
               fileText(temporary.path / "prefabs/game/ball-1.json").find("ccd") == std::string::npos, "Legacy-compatible default CCD ball") ||
        !check(session.console(R"(body_create {"shape":"ball","size":[0.6,0.6,0.6],"bounce":0.7})", response, error) &&
               response.at("asset").str == "ball-1" && !response.at("created").asBool(true), "Identical ball is reused") ||
        !check(session.console(R"(body_create {"shape":"box","mass":5,"ccd":false})", response, error) &&
               response.at("asset").str == "box-1" && response.at("placement").isNull() &&
               fileText(temporary.path / "prefabs/game/box-1.json").find("ccd") != std::string::npos, "Register a discrete heavy box") ||
        !check(session.console(R"(trigger_create {"message":"Gefunden!","size":[3,2,1],"translation":)" +
                               at(spawn.x, spawn.y, spawn.z - 4) + "}", response, error) &&
               response.at("asset").str == "trigger-1" && session.gameObjects().size() == 2 &&
               session.gameObjects()[1].trigger && session.gameObjects()[1].trigger->message == "Gefunden!", "Create a trigger zone")) return false;
    // Never overwrite: a foreign file at trigger-2 is skipped, not replaced.
    { std::ofstream other(temporary.path / "prefabs/game/trigger-2.json", std::ios::binary); other << "{}\n"; }
    if (!check(session.console(R"(trigger_create {"once":false})", response, error) && response.at("asset").str == "trigger-3" &&
               fileText(temporary.path / "prefabs/game/trigger-2.json") == "{}\n", "Skip a foreign file") ||
        !check(!session.console(R"(trigger_create {"once":false,"id":"trigger-2"})", response, error) &&
               error.find("exists") != std::string::npos, "Explicit ID never overwrites")) return false;
    // Play: the ball falls, the zone fires exactly once.
    if (!check(session.console("game_play", response, error) && response.at("bodies").at("total").number == 1 &&
               response.at("triggers").size() == 1 &&
               response.at("bodies").at("backend").str == (fuhgame::physics::World::backendAvailable() ? "bullet" : "lightweight") &&
               response.at("bodies").at("list")[0].at("orientation").size() == 4 &&
               response.at("bodies").at("list")[0].at("ccd").asBool(false) &&
               response.at("bodies").at("list")[0].at("ccdActive").asBool(true) == fuhgame::physics::World::backendAvailable() &&
               response.at("characterCollider").str == (fuhgame::physics::World::backendAvailable() ? "capsule" : "envelope") &&
               response.at("triggerEvents").type == Json::Type::Array, "Play with a body and a zone") ||
        !check(session.console(R"(game_step {"ticks":90})", response, error) &&
               session.play().objects()->placementOffset("ball-1-1").y < -1.f && response.at("messages").size() == 0 &&
               response.at("bodies").at("impacts").number >= 1, "Ball falls and hits the ground") ||
        !check(session.console(R"(game_step {"ticks":90,"move":[0,-1]})", response, error) &&
               response.at("messages").size() == 1 && response.at("messages")[0].at("text").str == "Gefunden!" &&
               response.at("triggers")[0].at("fired").number == 1, "Zone fires on enter") ||
        !check(session.console(R"(game_step {"ticks":90,"move":[0,1]})", response, error) &&
               session.console(R"(game_step {"ticks":90,"move":[0,-1]})", response, error) &&
               response.at("messages").size() == 1, "Zone fires only once") ||
        !check(std::fabs(session.play().objects()->placementOffset("ball-1-1").y + 3.f) < 0.05f &&
               response.at("bodies").at("moving").number == 0, "Ball comes to rest on the ground") ||
        !check(session.console("game_stop", response, error) && session.console("project_save", response, error), "Stop and save")) return false;
    ed::Session reopened;
    if (!check(reopened.open(temporary.path, error) && reopened.gameObjects().size() == 2, "Reopen with bodies and zones") ||
        !check(reopened.console(R"(level_place {"prefabAsset":"box-1","translation":[7,2,0]})", response, error), "Place saved discrete box") ||
        !check(reopened.console("game_play", response, error), "Play with saved CCD opt-out")) return false;
    bool discreteBox = false;
    for (const auto& entry : response.at("bodies").at("list").arr) {
        if (entry.at("placement").str == "box-1-1")
            discreteBox = !entry.at("ccd").asBool(true) && !entry.at("ccdActive").asBool(true);
    }
    if (!check(discreteBox, "Saved discrete body stays discrete in runtime") ||
        !check(reopened.console("game_stop", response, error), "Stop discrete test")) return false;
    return true;
}
// Physics properties belong to one placement/entity; the prefab and other
// copies keep their authored values, including across undo, save and play.
bool bodyInspectorChecks(const fs::path& source) {
    TempDir temporary{makeTemp("fuhgame-inspector-")};
    if (temporary.path.empty()) return false;
    fs::copy(source, temporary.path, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    const auto levelFile = temporary.path / "levels/workshop.json";
    const auto originalLevel = fileText(levelFile);
    ed::Session session; Json response; std::string error;
    const auto call = [&](const std::string& command) {
        if (session.console(command,response,error)) return true;
        std::cerr << command << ": " << error << '\n'; return false;
    };
    const auto inspect = [&](const std::string& id, double mass, bool overridden) {
        return call("body_inspect {\"id\":\""+id+"\"}") && response.at("bodies").size()==1 &&
            response.at("bodies")[0].at("properties").at("mass").number==mass &&
            response.at("bodies")[0].at("overridden").boolean==overridden;
    };
    if (!session.open(temporary.path,error) ||
        !call(R"(body_create {"shape":"box","id":"crate","mass":2,"translation":[3,2,0]})") ||
        !call(R"(level_place {"id":"other","prefabAsset":"crate","translation":[-3,2,0]})") ||
        !call(R"(body_create {"shape":"box","id":"fixed","stationary":true,"translation":[5,1,1]})") ||
        !inspect("crate-1",2.,false)) return false;
    const auto prefabFile=temporary.path/"prefabs/game/crate.json";
    const auto prefabBefore=fileText(prefabFile);
    const auto change=R"(body_set_properties {"id":"crate-1","entity":"base","properties":{"mass":4.125,"bounce":0.125,"friction":0.875,"ccd":false}})";
    if (!call(change) || !inspect("crate-1",4.125,true) || !inspect("other",2.,false) ||
        !call("command_undo") || !inspect("crate-1",2.,false) ||
        !call("command_redo") || !inspect("crate-1",4.125,true)) return false;
    const auto undoDepth=session.history().depth();
    for (const auto* command : {
        R"(body_set_properties {"id":"crate-1","entity":"missing","properties":{"mass":1,"bounce":0,"friction":0,"ccd":true}})",
        R"(body_set_properties {"id":"fixed-1","entity":"base","properties":{"mass":1,"bounce":0,"friction":0,"ccd":true}})",
        R"(body_set_properties {"id":"platform","entity":"base","properties":{"mass":1,"bounce":0,"friction":0,"ccd":true}})",
        R"(body_set_properties {"id":"crate-1","entity":"base","properties":{"mass":0,"bounce":0,"friction":0,"ccd":true}})",
        R"(body_set_properties {"id":"crate-1","entity":"base","properties":{"mass":1,"bounce":0,"friction":0,"ccd":1}})",
        R"(body_set_properties {"id":"crate-1","entity":"base","properties":{"mass":1,"bounce":0,"friction":0,"ccd":true,"unknown":0}})"})
        if (session.console(command,response,error) || session.history().depth()!=undoDepth || !inspect("crate-1",4.125,true)) return false;
    // Duplicate carries the settings but can be reset independently. Batch
    // transaction rolls back even if only materialization discovers an error.
    if (!call(R"(level_duplicate {"id":"crate-1","newId":"copy"})") || !inspect("copy",4.125,true) ||
        !call(R"(body_set_properties {"id":"copy","entity":"base","properties":null})") || !inspect("copy",2.,false) ||
        !inspect("crate-1",4.125,true) ||
        session.console(R"(command_batch {"commands":[{"tool":"body_set_properties","arguments":{"id":"other","entity":"base","properties":{"mass":3,"bounce":0,"friction":0,"ccd":true}}},{"tool":"body_set_properties","arguments":{"id":"fixed-1","entity":"bad","properties":{"mass":1,"bounce":0,"friction":0,"ccd":true}}}]})",response,error) ||
        !inspect("other",2.,false) || fileText(levelFile)!=originalLevel || fileText(prefabFile)!=prefabBefore) return false;
    if (!call(R"(level_set_transform {"id":"copy","translation":[6,2,0],"rotation-degrees":[0,0,0],"scale":[1,1,1]})") ||
        !call("game_play")) return false;
    const auto bodySettings=[&](double expectedMass, bool ccd) {
        for (const auto& entry:response.at("bodies").at("list").arr)
            if (entry.at("placement").str=="crate-1")
                return entry.at("mass").number==expectedMass && entry.at("ccd").boolean==ccd;
        return false;
    };
    if (!bodySettings(4.125,false) || !call(R"(game_step {"ticks":8})") || !bodySettings(4.125,false) ||
        !call(R"(body_set_properties {"id":"crate-1","entity":"base","properties":null})") ||
        !call("game_state") || !bodySettings(4.125,false) || !call("game_stop") ||
        !inspect("crate-1",2.,false) || !call("command_undo") || !inspect("crate-1",4.125,true) ||
        fileText(levelFile)!=originalLevel || !call("project_save") || fileText(prefabFile)!=prefabBefore) return false;
    ed::Session reopened;
    if (!reopened.open(temporary.path,error) || !reopened.console(R"(body_inspect {"id":"crate-1"})",response,error) ||
        response.at("bodies")[0].at("properties").at("friction").number!=.875 ||
        !reopened.console("game_play",response,error) || !bodySettings(4.125,false)) return false;
    for (const auto& entry:response.at("bodies").at("list").arr)
        if (entry.at("placement").str=="crate-1")
            return entry.at("bounce").number==.125 && entry.at("friction").number==.875;
    return false;
}

// User templates are value copies; level edits never mutate the prefab or
// a running simulation. Fixed and dynamic bodies share the same command.
bool materialChecks(const fs::path& source) {
    TempDir temporary{makeTemp("fuhgame-material-test-")};
    if (temporary.path.empty()) return false;
    fs::copy(source,temporary.path,fs::copy_options::recursive|fs::copy_options::overwrite_existing);
    ed::Session session;Json response;std::string error;
    const auto call=[&](const std::string& command) {
        if(session.console(command,response,error)) return true;
        std::cerr<<command<<": "<<error<<'\n';return false;
    };
    const auto inspect=[&](const std::string& id,double friction,bool overridden) {
        return call("body_inspect {\"id\":\""+id+"\"}") &&
            response.at("bodies")[0].at("material").at("friction").number==friction &&
            response.at("bodies")[0].at("materialOverridden").boolean==overridden;
    };
    if(!session.open(temporary.path,error) ||
       !call(R"(body_create {"id":"stuff","shape":"box","mass":4,"ccd":false,"translation":[3,2,0]})") ||
       !call(R"(level_place {"id":"other","prefabAsset":"stuff","translation":[-3,2,0]})") ||
       !call(R"(body_create {"id":"anchor","shape":"box","stationary":true,"translation":[5,1,1]})")) return false;
    const auto levelFile=temporary.path/"levels/workshop.json",prefabFile=temporary.path/"prefabs/game/stuff.json";
    const auto levelBefore=fileText(levelFile),prefabBefore=fileText(prefabFile);
    if(!call(R"(material_set_preset {"id":"custom","material":{"friction":0.625,"bounce":0.25}})") ||
       !call(R"(body_set_material {"id":"stuff-1","entity":"base","material":"custom"})") ||
       !inspect("stuff-1",.625,true) || response.at("bodies")[0].at("properties").at("mass").number!=4 ||
       response.at("bodies")[0].at("properties").at("ccd").boolean ||
       !inspect("other",.5,false) ||
       !call(R"(body_set_material {"id":"anchor-1","entity":"base","material":"ice"})") || !inspect("anchor-1",.025,true) ||
       !call(R"(material_set_preset {"id":"custom","material":{"friction":1,"bounce":0}})") || !inspect("stuff-1",.625,true) ||
       !call(R"(material_set_preset {"id":"custom","material":null})") || !inspect("stuff-1",.625,true) ||
       !call("command_undo") || !call("material_list") || !response.at("custom").contains("custom")) return false;
    const auto depth=session.history().depth();
    for(const char* rejected:{
        R"(material_set_preset {"id":"ice","material":{"friction":0,"bounce":0}})",
        R"(body_set_material {"id":"stuff-1","entity":"missing","material":"ice"})",
        R"(body_set_material {"id":"stuff-1","entity":"base","material":{"friction":1.1,"bounce":0}})",
        R"(body_set_material {"id":"stuff-1","entity":"base","material":"missing"})",
        R"(command_batch {"commands":[{"tool":"material_set_preset","arguments":{"id":"rollback","material":{"friction":0,"bounce":0}}},{"tool":"body_set_material","arguments":{"id":"stuff-1","entity":"missing","material":"rollback"}}]})"})
        if(session.console(rejected,response,error) || session.history().depth()!=depth || !inspect("stuff-1",.625,true)) return false;
    if(!call("material_list") || response.at("custom").contains("rollback") ||
       !call(R"(command_batch {"commands":[{"tool":"material_set_preset","arguments":{"id":"batch","material":{"friction":0.25,"bounce":0.5}}},{"tool":"body_set_material","arguments":{"id":"other","entity":"base","material":"batch"}}]})") ||
       !inspect("other",.25,true) || !call("command_undo") || !inspect("other",.5,false) ||
       !call(R"(body_set_properties {"id":"stuff-1","entity":"base","properties":{"mass":4,"friction":0.375,"bounce":0.125,"ccd":false}})") ||
       !inspect("stuff-1",.375,false) || !call("command_undo") || !inspect("stuff-1",.625,true) ||
       !call("game_play")) return false;
    bool fixed=false,moving=false;
    for(const auto& anchor:response.at("anchors").arr) if(anchor.at("placement").str=="anchor-1")
        fixed=anchor.at("material").at("friction").number==.025;
    for(const auto& body:response.at("bodies").at("list").arr) if(body.at("placement").str=="stuff-1")
        moving=body.at("friction").number==.625;
    if(!moving || !fixed || !call("game_stop") ||
       !call(R"(body_set_material {"id":"stuff-1","entity":"base","material":null})") || !inspect("stuff-1",.5,false) ||
       !call("command_undo") || !inspect("stuff-1",.625,true) ||
       fileText(levelFile)!=levelBefore || fileText(prefabFile)!=prefabBefore || !call("project_save")) return false;
    ed::Session reopened;
    return reopened.open(temporary.path,error) && reopened.console(R"(body_inspect {"id":"stuff-1"})",response,error) &&
        response.at("bodies")[0].at("material").at("friction").number==.625 && fileText(prefabFile)==prefabBefore;
}

// Geometry and material overrides are independent, with transactional
// validation, persistence and isolation from a running play session.
bool colliderChecks(const fs::path& source) {
    TempDir temporary{makeTemp("fuhgame-collider-test-")};
    if (temporary.path.empty()) return false;
    fs::copy(source,temporary.path,fs::copy_options::recursive|fs::copy_options::overwrite_existing);
    ed::Session session;
    Json response;std::string error;
    const auto call=[&](const std::string& command) {
        if(session.console(command,response,error)) return true;
        std::cerr<<command<<": "<<error<<'\n';return false;
    };
    const auto inspect=[&](const std::string& id,const std::string& shape,bool overridden) {
        return call("body_inspect {\"id\":\""+id+"\"}") &&
            response.at("bodies").size()==1 &&
            response.at("bodies")[0].at("collider").at("shape").str==shape &&
            response.at("bodies")[0].at("colliderOverridden").boolean==overridden;
    };
    if(!session.open(temporary.path,error) ||
       !call(R"(body_create {"id":"shape","shape":"box","translation":[3,2,0]})") ||
       !call(R"(level_place {"id":"other","prefabAsset":"shape","translation":[-3,2,0]})") ||
       !call(R"(body_create {"id":"anchor","shape":"box","stationary":true,"translation":[5,1,1]})")) return false;
    const auto levelFile=temporary.path/"levels/workshop.json",prefabFile=temporary.path/"prefabs/game/shape.json";
    const auto levelBefore=fileText(levelFile),prefabBefore=fileText(prefabFile);
    const auto change=R"(body_set_collider {"id":"shape-1","entity":"base","collider":{"shape":"capsule","size":[0.75,2,0.75],"offset":[0.5,-0.25,0]}})";
    if(!call(change) || !inspect("shape-1","capsule",true) || !inspect("other","box",false) ||
       !call(R"(body_set_properties {"id":"shape-1","entity":"base","properties":{"mass":4,"bounce":0.1,"friction":0.8,"ccd":true}})") ||
       !inspect("shape-1","capsule",true) || response.at("bodies")[0].at("properties").at("mass").number!=4 ||
       !call("command_undo") || !call("command_undo") || !inspect("shape-1","box",false) ||
       !call("command_redo") || !call("command_redo") || !inspect("shape-1","capsule",true)) return false;
    const auto depth=session.history().depth();
    for(const char* rejected:{
        R"(body_set_collider {"id":"shape-1","entity":"bad","collider":{"shape":"box","size":[1,1,1],"offset":[0,0,0]}})",
        R"(body_set_collider {"id":"platform","entity":"base","collider":{"shape":"box","size":[1,1,1],"offset":[0,0,0]}})",
        R"(body_set_collider {"id":"anchor-1","entity":"base","collider":{"shape":"ball","size":[1,1,1],"offset":[0,0,0]}})",
        R"(body_set_collider {"id":"shape-1","entity":"base","collider":{"shape":"capsule","size":[2,1,2],"offset":[0,0,0]}})",
        R"(body_set_collider {"id":"shape-1","entity":"base","collider":{"shape":"cylinder","size":[1,2,3],"offset":[0,0,0]}})",
        R"(body_set_collider {"id":"shape-1","entity":"base","collider":{"shape":"box","size":[1,1,1],"offset":[101,0,0]}})",
        R"(command_batch {"commands":[{"tool":"body_set_collider","arguments":{"id":"other","entity":"base","collider":{"shape":"ball","size":[1,1,1],"offset":[0,0,0]}}},{"tool":"body_set_collider","arguments":{"id":"shape-1","entity":"missing","collider":{"shape":"box","size":[1,1,1],"offset":[0,0,0]}}}]})"})
        if(session.console(rejected,response,error) || session.history().depth()!=depth ||
           !inspect("shape-1","capsule",true) || !inspect("other","box",false)) return false;
    if(!call(R"(body_set_collider {"id":"anchor-1","entity":"base","collider":{"shape":"box","size":[2,0.5,2],"offset":[0,0.25,0]}})") ||
       !call(R"(level_duplicate {"id":"shape-1","newId":"copy"})") || !inspect("copy","capsule",true) ||
       !call(R"(body_set_collider {"id":"copy","entity":"base","collider":null})") || !inspect("copy","box",false) ||
       response.at("bodies")[0].at("properties").at("mass").number!=4 ||
       !call(R"(level_set_transform {"id":"copy","translation":[6,2,0],"rotation-degrees":[0,0,0],"scale":[1,1,1]})") ||
       !call("game_play")) return false;
    auto runtimeCapsule=[&]{
        for(const auto& body:response.at("bodies").at("list").arr)
            if(body.at("placement").str=="shape-1") return body.at("shape").str=="capsule" &&
                body.at("size")[0].number==.75 && body.at("size")[1].number==2;
        return false;
    };
    if(!runtimeCapsule() || !call(R"(body_set_collider {"id":"shape-1","entity":"base","collider":null})") ||
       !call("game_state") || !runtimeCapsule() || !call("game_stop") || !inspect("shape-1","box",false) ||
       !call("command_undo") || !inspect("shape-1","capsule",true) ||
       fileText(levelFile)!=levelBefore || fileText(prefabFile)!=prefabBefore || !call("project_save")) return false;
    ed::Session reopened;
    return reopened.open(temporary.path,error) && reopened.console(R"(body_inspect {"id":"shape-1"})",response,error) &&
        response.at("bodies")[0].at("collider").at("offset")[0].number==.5 && fileText(prefabFile)==prefabBefore;
}

// A level connection is a document edit: validate endpoints before commit,
 // serialize stable IDs, restore cascading deletion through undo, then build
 // actual constraints in the same isolated PlaySession used by the editor.
bool jointChecks(const fs::path& source) {
    std::string error;
    Json response;
    const auto check = [&](bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << '\n';
        return ok;
    };
    TempDir temporary{makeTemp("fuhgame-joints-test-")};
    if (temporary.path.empty()) return false;
    fs::copy(source, temporary.path, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    ed::Session session;
    const auto call = [&](const std::string& command) { return session.console(command,response,error); };
    if (!check(session.open(temporary.path,error) && session.level().joints.empty(), "Legacy levels have no joints") ||
        !check(call(R"(body_create {"shape":"box","size":[0.7,0.7,0.7],"bounce":0,"translation":[-2,4,0]})"), "First body") ||
        !check(call(R"(level_place {"prefabAsset":"box-1","id":"second","translation":[-0.8,4,0]})"), "Second body") ||
        !check(call(R"(level_place {"prefabAsset":"box-1","id":"third","translation":[1,4,0]})"), "Third body")) return false;
    const auto depth = session.replayLog().size();
    if (!check(!call(R"(joint_create {"id":"bad","a":"beacon","b":"second","kind":"fixed"})") &&
               !call(R"(joint_create {"id":"bad","a":"second","b":"second","kind":"fixed"})") &&
               !call(R"(joint_create {"id":"bad","a":"second","b":"missing","kind":"hinge"})") &&
               !call(R"(joint_create {"id":"bad","a":"second","b":"third","kind":"hinge","limitDegrees":180})") &&
               session.level().joints.empty() && session.replayLog().size()==depth, "Reject bad joint edits atomically")) return false;
    if (!check(call(R"(joint_create {"id":"fixed","a":"box-1-1","b":"second","kind":"fixed"})") &&
               call(R"(joint_create {"id":"hinge","a":"second","b":"third","kind":"hinge","axis":"y","limitDegrees":45})") &&
               call("joint_list") && response.at("joints").size()==2, "Create fixed and limited hinge") ||
        !check(!call(R"(joint_create {"id":"other","a":"second","b":"box-1-1","kind":"hinge"})") &&
               session.level().joints.size()==2, "Reject reverse duplicate") ||
        !check(!call(R"(command_batch {"commands":[{"tool":"joint_delete","arguments":{"id":"hinge"}},{"tool":"joint_create","arguments":{"id":"bad","a":"beacon","b":"second","kind":"fixed"}}]})") &&
               session.level().joints.size()==2, "Invalid joint batch rolls back deletion") ||
        !check(call(R"(joint_delete {"id":"hinge"})") && session.level().joints.size()==1 &&
               call("command_undo") && session.level().joints.size()==2 &&
               call("command_redo") && session.level().joints.size()==1 &&
               call("command_undo") && session.level().joints.size()==2, "Undo/redo joint removal") ||
        !check(call(R"(level_delete {"id":"second"})") && session.level().joints.empty() &&
               call("command_undo") && session.level().joints.size()==2, "Deleting a body also removes connections; undo restores both") ||
        !check(call("project_save"), "Save joints")) return false;
    const auto saved = fileText(temporary.path / "levels/workshop.json");
    ed::Session reopened;
    if (!check(reopened.open(temporary.path,error) && reopened.level().joints.size()==2 &&
               reopened.level().joints[1].axis=="y" && reopened.level().joints[1].limitDegrees==45., "Reload joint document")) return false;
    if (!fuhgame::physics::World::backendAvailable()) {
        return check(!reopened.console("game_play",response,error) && !reopened.play().running() &&
                     error.find("Bullet")!=std::string::npos, "No silent fallback for a jointed level");
    }
    if (!check(reopened.console("game_play",response,error) && response.at("joints").size()==2 &&
               response.at("joints")[0].at("active").asBool() && response.at("joints")[1].at("active").asBool(),
               "Play creates real solver joints") ||
        !check(reopened.console(R"(game_step {"ticks":120})",response,error), "Simulate connected bodies")) return false;
    const auto* objects = reopened.play().objects();
    const auto& fixed = objects->connections()[0];
    const auto a = objects->bodies().state(*fixed.a).center, b = objects->bodies().state(*fixed.b).center;
    if (!check(std::fabs(fuhgl::math::length(b-a)-1.2f)<.09f &&
               objects->bodies().jointState(fixed.handle).has_value(), "Fixed connection holds separation after falling") ||
        !check(response.at("joints")[1].at("angleDegrees").isNumber() &&
               std::abs(response.at("joints")[1].at("angleDegrees").number)<49.0, "Hinge reports actual bounded solver angle") ||
        !check(reopened.console("game_stop",response,error) && !reopened.dirty() &&
               fileText(temporary.path / "levels/workshop.json")==saved, "Play/Stop preserves saved document") ||
        !check(reopened.console("game_play",response,error) && response.at("joints")[0].at("active").asBool() &&
               reopened.console("game_stop",response,error), "Restart rebuilds native handles")) return false;
    return true;
}

// Diagnostics must expose actual solver geometry and measurements without
// touching authored state, undo history, pause state, or ticking the game.
bool physicsDebugChecks(const fs::path& source) {
    std::string error; Json response;
    TempDir temporary{makeTemp("fuhgame-physics-debug-test-")};
    if(temporary.path.empty()) return false;
    fs::copy(source,temporary.path,fs::copy_options::recursive|fs::copy_options::overwrite_existing);
    ed::Session session;
    const auto call=[&](const std::string& command){return session.console(command,response,error);};
    const auto check=[&](bool ok,const char* message){if(!ok)std::cerr<<message<<": "<<error<<" / "<<fuhglgraphics::io::writeJson(response,0)<<'\n';return ok;};
    if(!check(session.open(temporary.path,error)&&
        call(R"(body_create {"id":"debug-platform","shape":"box","stationary":true,"size":[3,1,3],"translation":[2,0,0]})")&&
        call(R"(body_create {"id":"debug-ball","shape":"ball","size":[1,1,1],"mass":2,"bounce":0,"translation":[2,3,0]})")&&
        call(R"(body_create {"id":"debug-capsule","shape":"capsule","size":[0.8,1.8,0.8],"translation":[-2,2,1]})")&&
        call("project_save"),"Prepare diagnostic scene"))return false;
    const auto file=fileText(temporary.path/"levels/workshop.json");
    const auto history=session.history().log().size();
    const auto collider=[&](const std::string& id) {
        for(const auto& item:response.at("colliders").arr)if(item.at("placement").str==id)return item;
        return Json{};
    };
    if(!check(call("physics_debug")&&response.at("backend").str=="authored"&&
        response.at("colliderCount").number==3&&!response.at("contactsAvailable").boolean&&
        collider("debug-ball-1").at("center")[1].number==3.5&&
        std::abs(collider("debug-ball-1").at("gravityNewtons").number-19.62)<.001&&
        !call(R"(physics_raycast {"start":[2,6,0],"end":[2,0,0]})"),"Authored geometry and no stopped ray"))return false;
    const bool native=fuhgame::physics::World::backendAvailable();
    if(!check(call("game_play")&&call(R"(game_pause {"paused":true})")&&call("physics_debug")&&
        response.at("backend").str==(native?"bullet":"lightweight")&&response.at("colliderCount").number==4&&
        !response.at("contactsAvailable").boolean&&
        collider("debug-capsule-1").at("shape").str==(native?"capsule":"box")&&
        collider("debug-capsule-1").at("approximate").boolean==!native,
        "Live shape versus lightweight envelope before first tick"))return false;
    if(!check(call(R"(physics_raycast {"start":[2,6,0],"end":[2,0,0],"mask":4})")&&
        response.at("hit").at("layer").number==4&&std::abs(response.at("hit").at("position")[1].number-4.)<.03&&
        (!native||response.at("hit").at("placement").str=="debug-ball-1"),"Real dynamic ray and stable native placement ID"))return false;
    if(!check(call(R"(physics_raycast {"start":[2.45,6,0.45],"end":[2.45,0,0.45],"mask":4})")&&
        response.at("hit").isNull()==native,"Native sphere excludes AABB corner; lightweight ray uses box follower"))return false;
    if(!check(call(R"(physics_raycast {"start":[2,6,0],"end":[2,-1,0],"mask":2})")&&
        response.at("hit").at("layer").number==2&&std::abs(response.at("hit").at("position")[1].number-1.)<.03&&
        call(R"(physics_raycast {"start":[20,6,0],"end":[20,5,0],"mask":4})")&&response.at("hit").isNull(),
        "Filtered solid hit and valid miss"))return false;
    for(const char* invalid:{
        R"(physics_raycast {"start":[0,0,0],"end":[0,0,0]})",
        R"(physics_raycast {"start":[0,0,0],"end":[0,1,0],"mask":0})",
        R"(physics_raycast {"start":[0,0,0],"end":[0,1,0],"mask":1.5})",
        R"(physics_raycast {"start":[0,0,0],"end":[0,1,0],"mask":16})",
        R"(physics_raycast {"start":[1000001,0,0],"end":[0,1,0]})",
        R"(physics_raycast {"start":[0,0],"end":[0,1,0]})",
        R"(physics_raycast {"start":[0,0,0],"end":[0,1,0],"tick":2})"
    })if(!check(!call(invalid)&&session.play().ticks()==0,"Reject malformed ray without running ticks"))return false;
    if(!check(call(R"(game_step {"ticks":120})")&&call("physics_debug")&&response.at("tick").number==120&&
        response.at("contactsAvailable").boolean==native&&
        collider("debug-ball-1").at("center")[1].number<2.1,"Snapshot tracks real falling body"))return false;
    if(native) {
        bool witnessed=false;
        for(const auto& c:response.at("contacts").arr) {
            if(c.at("bodyA").str!="debug-ball-1"&&c.at("bodyB").str!="debug-ball-1")continue;
            const double impulse=c.at("normalImpulseNs").number,force=c.at("meanNormalForceNewtons").number;
            if(impulse>0 && std::abs(c.at("position")[1].number-1.)<.08 &&
                std::abs(c.at("normalOnB")[1].number)>.9&&std::abs(force-impulse/response.at("contactSeconds").number)<.01)
                witnessed=true;
        }
        if(!check(witnessed,"Measured Bullet contact location, normal and impulse/tick force"))return false;
    } else if(!check(response.at("contacts").arr.empty()&&response.at("contactSeconds").isNull(),"No invented lightweight contact data"))return false;
    const auto previous=fuhglgraphics::io::writeJson(response,0);
    if(!check(call("physics_debug")&&fuhglgraphics::io::writeJson(response,0)==previous&&
        session.play().paused()&&session.play().ticks()==120&&session.history().log().size()==history&&
        fileText(temporary.path/"levels/workshop.json")==file&&!session.dirty(),
        "Repeated diagnostics are pure and paused tick stable"))return false;
    return check(call("game_stop")&&call("physics_debug")&&response.at("backend").str=="authored"&&
        response.at("contacts").arr.empty()&&response.at("tick").number==0,"Stop discards all live diagnostics");
}

// Geometry edits are atomic, independent of drive settings, and persist
// only after saving. Every supported joint kind uses the same transaction.
bool jointGeometryChecks(const fs::path& source) {
    std::string error; Json response;
    TempDir temporary{makeTemp("fuhgame-joint-geometry-test-")};
    if (temporary.path.empty()) return false;
    fs::copy(source, temporary.path, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    ed::Session session;
    const auto call = [&](const std::string& command) { return session.console(command,response,error); };
    const auto check = [&](bool ok,const char* message) { if(!ok) std::cerr<<message<<": "<<error<<'\n'; return ok; };
    if (!check(session.open(temporary.path,error) &&
        call(R"(body_create {"id":"base","shape":"box","stationary":true,"translation":[0,5,0]})") &&
        call(R"(body_create {"id":"arm","shape":"box","translation":[2,5,0]})") &&
        call(R"(level_place {"id":"slide","prefabAsset":"arm","translation":[-2,5,0]})") &&
        call(R"(level_place {"id":"spring","prefabAsset":"arm","translation":[0,3,0]})") &&
        call(R"(level_place {"id":"ball","prefabAsset":"arm","translation":[0,7,0]})") &&
        call(R"(level_place {"id":"fixed","prefabAsset":"arm","translation":[0,5,2]})") &&
        call(R"(joint_create {"id":"hinge","a":"base-1","b":"arm-1","kind":"hinge","axis":"y","limitDegrees":45,"servo":{"target":10,"maxSpeed":90,"maxEffort":100},"breakLimits":{"forceNewtons":100000}})") &&
        call(R"(joint_create {"id":"slider","a":"base-1","b":"slide","kind":"slider","axis":"y","travelMeters":[-1,2],"sliderMotor":{"speedMetersPerSecond":1.5,"maxForce":100}})") &&
        call(R"(joint_create {"id":"shock","a":"base-1","b":"spring","kind":"spring","axis":"y","travelMeters":[-1,2],"spring":{"stiffnessNewtonsPerMeter":40,"dampingNewtonSecondsPerMeter":8,"equilibriumMeters":0.5}})") &&
        call(R"(joint_create {"id":"ball","a":"base-1","b":"ball","kind":"ball"})") &&
        call(R"(joint_create {"id":"fixed","a":"base-1","b":"fixed","kind":"fixed"})"),"Create independent geometries")) return false;
    const auto original = fileText(temporary.path/"levels/workshop.json");
    const auto encoded=[&](size_t i){return fuhglgraphics::io::writeJson(fuhgame::project::levelJointJson(session.level().joints[i]),0);};
    const auto before=encoded(0);
    const auto history=session.replayLog().size();
    if (!check(call(R"(joint_set_geometry {"id":"hinge","pivotOffset":[0.125,1.5,-0.25],"axis":"x","limitDegrees":30})") &&
        session.level().joints[0].axis=="x" && session.level().joints[0].limitDegrees==30 &&
        session.level().joints[0].pivotOffset==std::array<double,3>{.125,1.5,-.25} &&
        session.level().joints[0].servo->target==10 && session.level().joints[0].breakLimits->forceNewtons==100000 &&
        session.level().joints[0].a=="base-1" && session.level().joints[0].b=="arm-1" &&
        session.replayLog().size()==history+1,"One atomic geometry patch preserves drive and endpoints")) return false;
    const auto patched=encoded(0);
    if (!check(call("command_undo")&&encoded(0)==before&&call("command_redo")&&encoded(0)==patched,"Geometry undo/redo")) return false;
    const auto depth=session.replayLog().size();
    for(const char* invalid:{
        R"(joint_set_geometry {"id":"hinge","axis":"w"})",
        R"(joint_set_geometry {"id":"hinge","axis":null})",
        R"(joint_set_geometry {"id":"hinge","limitDegrees":5})",
        R"(joint_set_geometry {"id":"hinge","pivotOffset":[1,2]})",
        R"(joint_set_geometry {"id":"hinge","kind":"ball"})",
        R"(joint_set_geometry {"id":"hinge","travelMeters":[-1,1]})",
        R"(joint_set_geometry {"id":"hinge"})",
        R"(joint_set_geometry {"id":"missing","pivotOffset":null})",
        R"(joint_set_geometry {"id":"shock","travelMeters":[-1,0]})",
        R"(joint_set_geometry {"id":"ball","axis":"x"})",
        R"(joint_set_geometry {"id":"fixed","limitDegrees":45})",
        R"(command_batch {"commands":[{"tool":"joint_set_geometry","arguments":{"id":"hinge","pivotOffset":null}},{"tool":"joint_set_geometry","arguments":{"id":"slider","travelMeters":[1,2]}}]})"
    }) if(!check(!call(invalid)&&encoded(0)==patched&&session.replayLog().size()==depth,"Reject invalid geometry without history")) return false;
    if (!check(call(R"(joint_set_geometry {"id":"slider","axis":"z","travelMeters":[0,3.5]})") &&
        session.level().joints[1].travelMeters==std::array<double,2>{0,3.5} &&
        session.level().joints[1].sliderMotor->maxForce==100 &&
        call(R"(joint_set_geometry {"id":"shock","axis":"x","travelMeters":null})") &&
        !session.level().joints[2].travelMeters && session.level().joints[2].spring->equilibriumMeters==.5 &&
        call(R"(joint_set_geometry {"id":"ball","pivotOffset":[1,0,0]})") &&
        call(R"(joint_set_geometry {"id":"fixed","pivotOffset":[0,1,0]})") &&
        call(R"(joint_set_geometry {"id":"hinge","pivotOffset":null,"limitDegrees":null})") &&
        !session.level().joints[0].pivotOffset && !session.level().joints[0].limitDegrees &&
        call("command_undo") && encoded(0)==patched &&
        fileText(temporary.path/"levels/workshop.json")==original &&
        call("project_save"),"Independent geometries, free travel, reset and save")) return false;
    ed::Session reopened;
    if(!check(reopened.open(temporary.path,error)&&reopened.level().joints.size()==5 &&
        fuhglgraphics::io::writeJson(fuhgame::project::levelJointJson(reopened.level().joints[0]),0)==patched,"Reload geometry")) return false;
    if(!fuhgame::physics::World::backendAvailable())
        return check(!reopened.console("game_play",response,error)&&error.find("Bullet")!=std::string::npos,"No silent solver fallback");
    const auto saved=fileText(temporary.path/"levels/workshop.json");
    return check(reopened.console("game_play",response,error)&&response.at("joints").size()==5&&
        response.at("joints")[0].at("active").asBool()&&
        reopened.console(R"(game_step {"ticks":10})",response,error)&&
        reopened.console("game_stop",response,error)&&fileText(temporary.path/"levels/workshop.json")==saved,
        "Native solver can use edited geometries without changing level files");
}

// Stationary blocks participate in authoring, document transactions and the
// native runtime exactly like a normal endpoint, but never become moving bodies.
bool anchorChecks(const fs::path& source) {
    std::string error; Json response;
    TempDir temporary{makeTemp("fuhgame-anchors-test-")};
    if (temporary.path.empty()) return false;
    fs::copy(source, temporary.path, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    ed::Session session;
    const auto call = [&](const std::string& command) { return session.console(command,response,error); };
    const auto check = [&](bool ok, const char* message) { if (!ok) std::cerr << message << ": " << error << '\n'; return ok; };
    if (!check(session.open(temporary.path,error) &&
               !call(R"(body_create {"shape":"ball","stationary":true})") &&
               !call(R"(body_create {"shape":"box","stationary":1})") &&
               call(R"(body_create {"shape":"box","stationary":true,"size":[0.6,0.6,0.6],"translation":[-2,4,0]})") &&
               call(R"(level_place {"prefabAsset":"anchor-1","id":"anchor-two","translation":[2,4,0]})") &&
               call(R"(body_create {"shape":"box","size":[0.6,0.6,0.6],"translation":[0,4,0]})"), "Create and reuse stationary block")) return false;
    const auto depth = session.replayLog().size();
    if (!check(!call(R"(joint_create {"id":"bad","a":"anchor-1-1","b":"anchor-two","kind":"fixed"})") &&
               !call(R"(joint_create {"id":"bad","a":"anchor-1-1","b":"box-1-1","kind":"hinge","pivotOffset":[0,1]})") &&
               session.replayLog().size()==depth && session.level().joints.empty(), "Reject two stationary bodies and malformed pivot atomically") ||
        !check(call(R"(joint_create {"id":"swing","a":"anchor-1-1","b":"box-1-1","kind":"hinge","pivotOffset":[-1,0.5,0]})") &&
               call("joint_list") && response.at("joints")[0].at("pivotOffset")[1].number==.5, "Create offset, read joint") ||
        !check(call(R"(level_delete {"id":"anchor-1-1"})") && session.level().joints.empty() &&
               call("command_undo") && session.level().joints.size()==1 && call("project_save"), "Undo removing anchor restores link") ) return false;
    ed::Session reopened;
    if (!check(reopened.open(temporary.path,error) && reopened.level().joints.size()==1 &&
               reopened.level().joints[0].pivotOffset==session.level().joints[0].pivotOffset, "Reload anchors and offset")) return false;
    if (!fuhgame::physics::World::backendAvailable())
        return check(!reopened.console("game_play",response,error) && error.find("Bullet")!=std::string::npos, "No fallback on anchored joint");
    if (!check(reopened.console("game_play",response,error) && response.at("anchors").size()==2 &&
               response.at("bodies").at("total").number==1 && response.at("joints")[0].at("active").asBool(), "Native anchor and dynamic body counts") ||
        !check(reopened.console(R"(game_step {"ticks":60})",response,error) && response.at("joints")[0].at("active").asBool(), "Native anchor survives ticks") ||
        !check(reopened.console("game_stop",response,error) && !reopened.dirty(), "Stop retains saved anchor and pivot")) return false;
    return true;
}

bool breakJointChecks(const fs::path& source) {
    TempDir temporary{makeTemp("fuhgame-break-joint-")};
    if (temporary.path.empty()) return false;
    fs::copy(source,temporary.path,fs::copy_options::recursive|fs::copy_options::overwrite_existing);
    ed::Session session; Json response; std::string error;
    const auto call=[&](const std::string& command){return session.console(command,response,error);};
    const auto check=[&](bool ok,const char* name){if(!ok) std::cerr<<name<<": "<<error<<" / "<<fuhglgraphics::io::writeJson(response)<<'\n';return ok;};
    if (!check(session.open(temporary.path,error) &&
        call(R"(body_create {"id":"holder","shape":"box","stationary":true,"translation":[-2,4,0]})") &&
        call(R"(body_create {"id":"weight","shape":"box","mass":1,"translation":[0,4,0]})") &&
        !call(R"(joint_create {"id":"bad","a":"holder-1","b":"weight-1","kind":"fixed","breakLimits":{}})") &&
        call(R"(joint_create {"id":"weak","a":"holder-1","b":"weight-1","kind":"slider","axis":"x","servo":{"target":0,"maxSpeed":1,"maxEffort":100}})") &&
        !call(R"(joint_set_break {"id":"weak","breakLimits":{"forceNewtons":0}})") &&
        !call(R"(joint_set_break {"id":"weak","breakLimits":{"unknown":5}})") &&
        call(R"(joint_set_break {"id":"weak","breakLimits":{"forceNewtons":5}})") &&
        call(R"(joint_set_break {"id":"weak","breakLimits":null})") &&
        !session.level().joints[0].breakLimits &&
        call("command_undo") && session.level().joints[0].breakLimits->forceNewtons==5. &&
        call("command_redo") && !session.level().joints[0].breakLimits &&
        call("command_undo") && call("project_save"),"Break create, edit, invalid rollback, undo/redo")) return false;
    ed::Session reopened;
    if (!check(reopened.open(temporary.path,error) && reopened.level().joints[0].breakLimits &&
        reopened.level().joints[0].breakLimits->forceNewtons==5.,"Break reload")) return false;
    const auto bytes=fileText(temporary.path/"levels/workshop.json");
    const auto play=[&](const std::string& command){return reopened.console(command,response,error);};
    if (!fuhgame::physics::World::backendAvailable()) return check(!play("game_play"),"Breakable joints require Bullet");
    for (int repeat=0;repeat<2;++repeat) {
        if (!check(play("game_play") && response.at("jointBreakEvents").size()==0 &&
            response.at("joints")[0].at("active").asBool() &&
            play(R"(game_step {"ticks":45})") &&
            response.at("running").asBool() && !response.at("joints")[0].at("active").asBool() &&
            response.at("joints")[0].at("broken").asBool() && response.at("joints")[0].at("runtimeServo").isNull() &&
            response.at("jointBreakEvents").size()==1 && response.at("jointBreakEvents")[0].at("id").str=="weak" &&
            response.at("jointBreakEvents")[0].at("forceExceeded").asBool() &&
            response.at("jointBreakEvents")[0].at("forceNewtons").number>=5. &&
            response.at("jointBreakEvents")[0].at("tick").number>=1. &&
            play(R"(game_step {"ticks":30})") && response.at("jointBreakEvents").size()==1 &&
            !play(R"(game_joint_servo {"id":"weak","servo":{"target":1,"maxSpeed":1,"maxEffort":100}})") &&
            play("game_stop") && reopened.level().joints.size()==1 &&
            fileText(temporary.path/"levels/workshop.json")==bytes,"Break history, expired servo, replay and isolated source")) return false;
    }
    return true;
}

bool springJointChecks(const fs::path& source) {
    TempDir temporary{makeTemp("fuhgame-spring-joint-")};
    if (temporary.path.empty()) return false;
    fs::copy(source,temporary.path,fs::copy_options::recursive|fs::copy_options::overwrite_existing);
    ed::Session session; Json response; std::string error;
    const auto call=[&](const std::string& command){return session.console(command,response,error);};
    const auto check=[&](bool ok,const char* name){if(!ok) std::cerr<<name<<": "<<error<<" / "<<fuhglgraphics::io::writeJson(response)<<'\n';return ok;};
    if (!check(session.open(temporary.path,error) &&
        call(R"(body_create {"id":"holder","shape":"box","stationary":true,"translation":[-2,4,0]})") &&
        call(R"(body_create {"id":"weight","shape":"box","mass":1,"translation":[0,4,0]})") &&
        !call(R"(joint_create {"id":"bad","a":"holder-1","b":"weight-1","kind":"spring","axis":"y"})") &&
        call(R"(joint_create {"id":"shock","a":"holder-1","b":"weight-1","kind":"spring","axis":"y","travelMeters":[-2,1],"spring":{"stiffnessNewtonsPerMeter":40,"dampingNewtonSecondsPerMeter":8,"equilibriumMeters":0}})") &&
        !call(R"(joint_set_spring {"id":"shock","spring":{"stiffnessNewtonsPerMeter":50,"dampingNewtonSecondsPerMeter":8,"equilibriumMeters":2}})") &&
        session.level().joints[0].spring->equilibriumMeters==0. &&
        call(R"(joint_set_spring {"id":"shock","spring":{"stiffnessNewtonsPerMeter":20,"dampingNewtonSecondsPerMeter":6,"equilibriumMeters":-0.2}})") &&
        call("command_undo") && session.level().joints[0].spring->stiffnessNewtonsPerMeter==40. &&
        call("command_redo") && session.level().joints[0].spring->stiffnessNewtonsPerMeter==20. &&
        call("project_save"),"Spring create, edit, rollback, undo/redo")) return false;
    ed::Session reopened;
    if (!check(reopened.open(temporary.path,error) && reopened.level().joints[0].spring &&
        reopened.level().joints[0].spring->equilibriumMeters==-.2,"Spring reload")) return false;
    const auto bytes=fileText(temporary.path/"levels/workshop.json");
    const auto play=[&](const std::string& command){return reopened.console(command,response,error);};
    if (!fuhgame::physics::World::backendAvailable()) return check(!play("game_play"),"Spring requires Bullet");
    return check(play("game_play") && play(R"(game_step {"ticks":180})") &&
        response.at("joints")[0].at("active").asBool() &&
        response.at("joints")[0].at("displacementMeters").isNumber() &&
        response.at("joints")[0].at("displacementMeters").number<-.3 &&
        response.at("joints")[0].at("angleDegrees").isNull() &&
        play(R"(joint_set_spring {"id":"shock","spring":{"stiffnessNewtonsPerMeter":100,"dampingNewtonSecondsPerMeter":10,"equilibriumMeters":0}})") &&
        play("game_state") && response.at("joints")[0].at("spring").at("stiffnessNewtonsPerMeter").number==20 &&
        play("game_stop") && fileText(temporary.path/"levels/workshop.json")==bytes,
        "Native spring measurement and isolated play");
}

bool ballJointChecks(const fs::path& source) {
    TempDir temporary{makeTemp("fuhgame-ball-joint-")};
    if (temporary.path.empty()) return false;
    fs::copy(source,temporary.path,fs::copy_options::recursive|fs::copy_options::overwrite_existing);
    ed::Session session; Json response; std::string error;
    const auto call=[&](const std::string& command){return session.console(command,response,error);};
    const auto check=[&](bool ok,const char* name){if(!ok) std::cerr<<name<<": "<<error<<" / "<<fuhglgraphics::io::writeJson(response)<<'\n';return ok;};
    if (!check(session.open(temporary.path,error) &&
        call(R"(body_create {"id":"socket","shape":"box","stationary":true,"translation":[-2,4,0]})") &&
        call(R"(body_create {"id":"arm","shape":"box","translation":[0,4,1]})") &&
        !call(R"(joint_create {"id":"bad","a":"socket-1","b":"arm-1","kind":"ball","axis":"x"})") &&
        !call(R"(joint_create {"id":"bad","a":"socket-1","b":"arm-1","kind":"ball","limitDegrees":90})") &&
        session.level().joints.empty() &&
        call(R"(joint_create {"id":"socket-link","a":"socket-1","b":"arm-1","kind":"ball","pivotOffset":[-1,0.2,-0.5]})") &&
        !call(R"(joint_set_motor {"id":"socket-link","motor":null})") &&
        !call(R"(joint_set_servo {"id":"socket-link","servo":null})") &&
        call(R"(joint_delete {"id":"socket-link"})") && session.level().joints.empty() &&
        call("command_undo") && session.level().joints.size()==1 && call("project_save"),
        "Ball creation, strict fields, deletion and undo")) return false;
    ed::Session reopened;
    if(!check(reopened.open(temporary.path,error) && reopened.level().joints[0].kind=="ball","Reload ball")) return false;
    const auto bytes=fileText(temporary.path/"levels/workshop.json");
    const auto play=[&](const std::string& command){return reopened.console(command,response,error);};
    if(!fuhgame::physics::World::backendAvailable()) return check(!play("game_play"),"Ball requires Bullet");
    if(!check(play("game_play") && play(R"(game_step {"ticks":45})") &&
        response.at("joints")[0].at("active").asBool() &&
        response.at("joints")[0].at("pivotErrorMeters").isNumber() &&
        response.at("joints")[0].at("pivotErrorMeters").number<.08 &&
        response.at("joints")[0].at("angleDegrees").isNull() &&
        play("game_stop") && fileText(temporary.path/"levels/workshop.json")==bytes,
        "Ball runtime measurement and isolated play")) return false;
    return true;
}

// A motor is a persistent authored setting, but live controls belong only
// to the play snapshot. Test the full public editor/MCP command path.
bool motorChecks(const fs::path& source) {
    TempDir temporary{makeTemp("fuhgame-motor-test-")};
    if (temporary.path.empty()) return false;
    fs::copy(source, temporary.path, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    ed::Session session;
    Json response;
    std::string error;
    const auto call = [&](const std::string& command) { return session.console(command,response,error); };
    const auto check = [&](bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << " / " << fuhglgraphics::io::writeJson(response) << '\n';
        return ok;
    };
    if (!check(session.open(temporary.path,error) &&
        call(R"(body_create {"id":"motor-anchor","shape":"box","stationary":true,"size":[0.5,0.5,0.5],"translation":[0,3,-2]})") &&
        call(R"(body_create {"id":"motor-arm","shape":"box","size":[1,0.3,0.3],"translation":[1,3,-2]})") &&
        !call(R"(joint_create {"id":"bad","a":"motor-anchor-1","b":"motor-arm-1","kind":"fixed","motor":{"speedDegreesPerSecond":90,"maxTorque":100}})") &&
        call(R"(joint_create {"id":"drive","a":"motor-anchor-1","b":"motor-arm-1","kind":"hinge","axis":"y","limitDegrees":90,"pivotOffset":[-0.5,0,0],"motor":{"speedDegreesPerSecond":90,"maxTorque":100}})") &&
        !call(R"(joint_set_motor {"id":"drive","motor":{"speedDegreesPerSecond":361,"maxTorque":100}})") &&
        !call(R"(joint_set_motor {"id":"drive","motor":{"speedDegreesPerSecond":90,"maxTorque":0}})") &&
        !call(R"(game_joint_motor {"id":"drive","motor":null})"), "Create and validate motor")) return false;
    if (!check(call(R"(joint_set_motor {"id":"drive","motor":null})") && !session.level().joints[0].motor &&
        call("command_undo") && session.level().joints[0].motor &&
        call("command_redo") && !session.level().joints[0].motor &&
        call("command_undo") && session.level().joints[0].motor &&
        !call(R"(command_batch {"commands":[{"tool":"joint_set_motor","arguments":{"id":"drive","motor":null}},{"tool":"joint_set_motor","arguments":{"id":"missing","motor":null}}]})") &&
        session.level().joints[0].motor->speedDegreesPerSecond == 90 && call("project_save"), "Motor edit, undo/redo and batch rollback")) return false;
    const auto bytes = fileText(temporary.path / "levels/workshop.json");
    ed::Session reopened;
    if (!check(reopened.open(temporary.path,error) && reopened.level().joints[0].motor &&
        reopened.level().joints[0].motor->maxTorque == 100, "Reload motor")) return false;
    const auto play = [&](const std::string& command) { return reopened.console(command,response,error); };
    if (!fuhgame::physics::World::backendAvailable())
        return check(!play("game_play") && error.find("Bullet") != std::string::npos, "No lightweight motor fallback");
    const auto history = reopened.replayLog().size();
    const auto joint = [&]() { return response.at("joints")[0]; };
    if (!check(play("game_play") && play(R"(game_step {"ticks":45})") &&
        joint().at("active").asBool() && joint().at("angleDegrees").number > 35 &&
        joint().at("angularSpeedDegreesPerSecond").number > 70, "Motor turns native body")) return false;
    const auto angle = joint().at("angleDegrees").number;
    if (!check(play(R"(game_joint_motor {"id":"drive","motor":{"speedDegreesPerSecond":-90,"maxTorque":100}})") &&
        play(R"(game_step {"ticks":30})") && joint().at("angleDegrees").number < angle-15 &&
        joint().at("angularSpeedDegreesPerSecond").number < -70 &&
        joint().at("motor").at("speedDegreesPerSecond").number == 90 &&
        joint().at("runtimeMotor").at("speedDegreesPerSecond").number < -89, "Live reversal is separate from document") ||
        !check(play(R"(game_joint_motor {"id":"drive","motor":{"speedDegreesPerSecond":0,"maxTorque":100}})") &&
        play(R"(game_step {"ticks":20})") && std::abs(joint().at("angularSpeedDegreesPerSecond").number) < 1 &&
        play(R"(game_joint_motor {"id":"drive","motor":null})") && joint().at("runtimeMotor").type == Json::Type::Null, "Brake and disable") ||
        !check(play("game_stop") && play("game_play") && joint().at("runtimeMotor").at("speedDegreesPerSecond").number > 89 &&
        play("game_stop") && !reopened.dirty() && reopened.replayLog().size() == history &&
        fileText(temporary.path / "levels/workshop.json") == bytes, "Restart restores motor and runtime edits never save")) return false;
    if (!check(play("game_play") && play(R"(game_joint_servo {"id":"drive","servo":{"target":-45,"maxSpeed":90,"maxEffort":100}})") &&
        play(R"(game_step {"ticks":120})") && std::abs(joint().at("angleDegrees").number+45)<1 &&
        std::abs(joint().at("angularSpeedDegreesPerSecond").number)<1 && play("game_stop"),"Hinge servo target and settling")) return false;
    return true;
}

/// Linear drives use their own units; controls on the live play snapshot
/// cannot rewrite the authored joint or the undo stack.
bool sliderChecks(const fs::path& source) {
    TempDir temporary{makeTemp("fuhgame-slider-test-")};
    if (temporary.path.empty()) return false;
    fs::copy(source, temporary.path, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    ed::Session session;
    Json response;
    std::string error;
    const auto call = [&](const std::string& command) { return session.console(command,response,error); };
    const auto check = [&](bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << " / " << fuhglgraphics::io::writeJson(response) << '\n';
        return ok;
    };
    if (!check(session.open(temporary.path,error) &&
        call(R"(body_create {"id":"lift-base","shape":"box","stationary":true,"size":[0.5,0.5,0.5],"translation":[-2,3,-2]})") &&
        call(R"(body_create {"id":"lift-platform","shape":"box","size":[1,0.3,1],"translation":[-0.8,3,-2]})") &&
        !call(R"(joint_create {"id":"bad","a":"lift-base-1","b":"lift-platform-1","kind":"slider","axis":"y","travelMeters":[1,2]})") &&
        call(R"(joint_create {"id":"lift","a":"lift-base-1","b":"lift-platform-1","kind":"slider","axis":"y","travelMeters":[0,2],"sliderMotor":{"speedMetersPerSecond":1.5,"maxForce":100}})") &&
        !call(R"(joint_set_motor {"id":"lift","motor":null})") &&
        !call(R"(joint_set_slider_motor {"id":"lift","sliderMotor":{"speedMetersPerSecond":21,"maxForce":100}})") &&
        !call(R"(game_joint_slider_motor {"id":"lift","sliderMotor":null})"), "Create and validate slider")) return false;
    if (!check(call(R"(joint_set_slider_motor {"id":"lift","sliderMotor":null})") && !session.level().joints[0].sliderMotor &&
        call("command_undo") && session.level().joints[0].sliderMotor &&
        call("command_redo") && !session.level().joints[0].sliderMotor &&
        call("command_undo") && session.level().joints[0].sliderMotor &&
        !call(R"(command_batch {"commands":[{"tool":"joint_set_slider_motor","arguments":{"id":"lift","sliderMotor":null}},{"tool":"joint_set_slider_motor","arguments":{"id":"missing","sliderMotor":null}}]})") &&
        session.level().joints[0].sliderMotor->speedMetersPerSecond == 1.5 && call("project_save"), "Slider undo, redo and rollback")) return false;
    const auto bytes=fileText(temporary.path / "levels/workshop.json");
    ed::Session reopened;
    if (!check(reopened.open(temporary.path,error) && reopened.level().joints[0].travelMeters &&
        (*reopened.level().joints[0].travelMeters)[1]==2 && reopened.level().joints[0].sliderMotor &&
        reopened.level().joints[0].sliderMotor->maxForce==100,"Reload travel and motor")) return false;
    const auto play=[&](const std::string& command){return reopened.console(command,response,error);};
    if (!fuhgame::physics::World::backendAvailable())
        return check(!play("game_play") && error.find("Bullet")!=std::string::npos,"Reject slider without Bullet");
    const auto history=reopened.replayLog().size();
    const auto joint=[&](){return response.at("joints")[0];};
    if (!check(play("game_play") && play(R"(game_step {"ticks":45})") &&
        joint().at("active").asBool() && joint().at("displacementMeters").number>.8 &&
        joint().at("linearSpeedMetersPerSecond").number>1.3 && joint().at("angleDegrees").isNull(), "Lift rises under gravity")) return false;
    const auto distance=joint().at("displacementMeters").number;
    if (!check(play(R"(game_pause {"paused":true})") &&
        play(R"(game_joint_slider_motor {"id":"lift","sliderMotor":{"speedMetersPerSecond":-1.5,"maxForce":100}})") &&
        play(R"(game_step {"ticks":30})") && joint().at("displacementMeters").number<distance-.5 &&
        joint().at("linearSpeedMetersPerSecond").number<-1.3 &&
        joint().at("sliderMotor").at("speedMetersPerSecond").number==1.5 &&
        joint().at("runtimeSliderMotor").at("speedMetersPerSecond").number==-1.5, "Paused live reversal") ||
        !check(play(R"(game_joint_slider_motor {"id":"lift","sliderMotor":{"speedMetersPerSecond":0,"maxForce":100}})") &&
        play(R"(game_step {"ticks":20})") && std::abs(joint().at("linearSpeedMetersPerSecond").number)<.04 &&
        play(R"(game_joint_slider_motor {"id":"lift","sliderMotor":null})") && joint().at("runtimeSliderMotor").isNull(),"Brake and disable lift") ||
        !check(play("game_stop") && play("game_play") && joint().at("runtimeSliderMotor").at("speedMetersPerSecond").number==1.5 &&
        std::abs(joint().at("displacementMeters").number)<.001 &&
        play("game_stop") && !reopened.dirty() && reopened.replayLog().size()==history &&
        fileText(temporary.path / "levels/workshop.json")==bytes,"Restart restores authored slider")) return false;
    return true;
}

/// The same generic trigger rules can operate any bounded slider or hinge
/// without prescribing a level layout. Runtime edits stay in the snapshot.
bool servoChecks(const fs::path& source) {
    TempDir temporary{makeTemp("fuhgame-servo-test-")};
    if (temporary.path.empty()) return false;
    fs::copy(source,temporary.path,fs::copy_options::recursive|fs::copy_options::overwrite_existing);
    ed::Session session;
    Json response; std::string error;
    const auto call=[&](const std::string& command){return session.console(command,response,error);};
    const auto check=[&](bool ok,const char* message){
        if(!ok) std::cerr<<message<<": "<<error<<" / "<<fuhglgraphics::io::writeJson(response)<<'\n';
        return ok;
    };
    if (!check(session.open(temporary.path,error) &&
        call(R"(body_create {"id":"rail","shape":"box","stationary":true,"translation":[-2,3,-2]})") &&
        call(R"(body_create {"id":"platform","shape":"box","size":[1,0.3,1],"translation":[-0.8,3,-2]})") &&
        call(R"(trigger_create {"id":"sensor","size":[2,3,2],"once":false,"who":"player","translation":[0,0,0]})") &&
        call(R"(joint_create {"id":"lift","a":"rail-1","b":"platform-1","kind":"slider","axis":"y","travelMeters":[0,2],"sliderMotor":{"speedMetersPerSecond":1,"maxForce":100}})") &&
        !call(R"(joint_set_servo {"id":"lift","servo":{"target":3,"maxSpeed":1,"maxEffort":100}})") &&
        !call(R"(joint_set_servo {"id":"lift","servo":{"target":0,"maxSpeed":1,"maxEffort":100,"actions":[{"trigger":"rail-1","phase":"enter","target":2}]}})") &&
        call(R"(joint_set_servo {"id":"lift","servo":{"target":0,"maxSpeed":1.5,"maxEffort":100,"actions":[{"trigger":"sensor-1","phase":"enter","target":2},{"trigger":"sensor-1","phase":"exit","target":0}]}})") &&
        session.level().joints[0].servo && !session.level().joints[0].sliderMotor &&
        call(R"(level_delete {"id":"sensor-1"})") && session.level().joints[0].servo->actions.empty() &&
        call("command_undo") && session.level().joints[0].servo->actions.size()==2 && call("project_save"),
        "Servo validation, mode replacement and trigger deletion/undo")) return false;
    ed::Session reopened;
    if (!check(reopened.open(temporary.path,error) && reopened.level().joints[0].servo &&
        reopened.level().joints[0].servo->actions.size()==2,"Reload servo")) return false;
    const auto bytes=fileText(temporary.path/"levels/workshop.json");
    const auto play=[&](const std::string& command){return reopened.console(command,response,error);};
    if (!fuhgame::physics::World::backendAvailable()) return check(!play("game_play"),"Servo requires Bullet");
    const auto joint=[&](){return response.at("joints")[0];};
    if (!check(play("game_play") && play(R"(game_step {"ticks":150})") &&
        joint().at("runtimeServo").at("target").number==2 &&
        joint().at("displacementMeters").number>1.95 &&
        joint().at("servo").at("target").number==0,"Enter target, ease and hold")) return false;
    if (!check(play(R"(game_step {"ticks":60,"move":[0,-1]})") &&
        joint().at("runtimeServo").at("target").number==0 &&
        play(R"(game_step {"ticks":150})") && std::abs(joint().at("displacementMeters").number)<.05,
        "Exit returns to independent target")) return false;
    if (!check(!play(R"(game_joint_servo {"id":"lift","servo":{"target":4,"maxSpeed":1,"maxEffort":100}})") &&
        play(R"(game_joint_servo {"id":"lift","servo":{"target":1,"maxSpeed":1,"maxEffort":100}})") &&
        play(R"(game_step {"ticks":150})") && std::abs(joint().at("displacementMeters").number-1)<.05 &&
        play(R"(game_joint_slider_motor {"id":"lift","sliderMotor":{"speedMetersPerSecond":-.5,"maxForce":100}})") &&
        joint().at("runtimeServo").isNull() && play("game_stop") && !reopened.dirty() &&
        fileText(temporary.path/"levels/workshop.json")==bytes,"Live override and untouched file")) return false;
    return true;
}

// M3 acceptance: an empty project from the template gets rooms from a seed,
// a spawn, plays, stops without touching files, saves and reopens unchanged.
bool templateChecks() {
    namespace pj = fuhgame::project;
    std::string error;
    Json response;
    auto check = [&](bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << '\n';
        return ok;
    };
    pj::ProjectTemplate kind;
    if (!check(pj::projectIdFromName("Meine Höhle 2!") == "meine-hoehle-2" && pj::projectIdFromName("  Straße ") == "strasse" &&
               pj::projectIdFromName("???").empty(), "Project IDs from names") ||
        !check(pj::projectTemplateFromName("dungeon", kind) && kind == pj::ProjectTemplate::Dungeon &&
               !pj::projectTemplateFromName("castle", kind), "Template names")) return false;
    TempDir parent{makeTemp("fuhgame-template-test-")};
    if (parent.path.empty()) return false;
    const auto folder = parent.path / "mein-spiel";
    if (!check(!pj::createProject(folder, "???", pj::ProjectTemplate::Empty, "0.1.0", error) && !fs::exists(folder), "Reject a name without letters") ||
        !check(pj::createProject(folder, "Mein Spiel", pj::ProjectTemplate::Empty, "0.1.0", error), "Create empty project") ||
        !check(!pj::createProject(folder, "Mein Spiel", pj::ProjectTemplate::Empty, "0.1.0", error) && fs::exists(folder / "project.json"),
               "Never create into a used folder") ||
        !check(pj::findProjects(parent.path).size() == 1, "Find the project")) return false;
    ed::Session session;
    if (!check(session.open(folder, error) && session.manifest().name == "Mein Spiel" && session.manifest().projectId == "mein-spiel" &&
               session.placements().size() == 1 && session.placements()[0].id == "spawn" && !session.level().world, "Open empty project") ||
        !check(session.console(R"(world_set_dungeon {"seed":5,"roomCount":2,"gridWidth":2,"gridDepth":2})", response, error) &&
               session.dungeon() && session.dungeon()->level.rooms.size() == 2, "Two rooms from a seed") ||
        !check(session.console("project_save", response, error), "Save")) return false;
    const auto levelBytes = fileText(folder / "levels/start.json");
    const auto manifestBytes = fileText(folder / "project.json");
    if (!check(session.console("game_play", response, error) && session.console(R"(game_step {"ticks":30,"move":[1,0]})", response, error) &&
               session.console("game_stop", response, error), "Play and stop") ||
        !check(fileText(folder / "levels/start.json") == levelBytes && fileText(folder / "project.json") == manifestBytes && !session.dirty(),
               "Files unchanged after stop")) return false;
    ed::Session reopened;
    if (!check(reopened.open(folder, error) && reopened.dungeon() && reopened.dungeon()->level.rooms.size() == 2 &&
               reopened.level().world->seed == 5, "Reopen")) return false;
    const auto cave = parent.path / "hoehle";
    ed::Session dungeon;
    if (!check(pj::createProject(cave, "Höhle", pj::ProjectTemplate::Dungeon, "0.1.0", error) && dungeon.open(cave, error) &&
               dungeon.dungeon() && dungeon.placements().empty() && dungeon.console("game_play", response, error), "Dungeon template plays")) return false;
    return true;
}
// Doors at play time: a closed door blocks, interact opens it, the body
// passes, and a door never closes on the body standing in it.
bool doorChecks(const fuhgame::project::LevelDungeonContent& content) {
    namespace physics = fuhgame::physics;
    using fuhgl::math::Vec3;
    auto fail = [](const char* message) { std::cerr << message << '\n'; return false; };
    fuhglgraphics::procedural::GeneratedWorld ground;
    std::string error;
    if (!fuhgame::project::generateFlatWorld(200.f, ground, error)) return fail("Flat ground");
    physics::CollisionWorld collision(ground);
    fuhgame::runtime::DungeonDoors doors;
    if (!fuhgame::runtime::buildDungeonCollision(content, collision, error) || !doors.build(content, collision, error) ||
        doors.count() == 0) return fail("Doors built");
    physics::CharacterController controller;
    const auto& c = controller.settings();
    // Try doors until one has free floor on both sides (furniture may stand close).
    for (std::size_t i = 0; i < doors.count(); ++i) {
        const auto& placement = content.props[doors.prop(i)];
        for (const auto& portal : content.level.portals) {
            if (portal.door < 0 || content.level.props[std::size_t(portal.door)].position.x != placement.position.x ||
                content.level.props[std::size_t(portal.door)].position.z != placement.position.z) continue;
            const Vec3 along = fuhgl::math::normalize(Vec3{portal.direction.x, 0.f, portal.direction.z});
            const Vec3 before = placement.position - along * 1.2f;
            physics::CharacterState state;
            if (!controller.spawn(collision, before.x, before.z, state)) break;
            auto walk = [&](int ticks) {
                for (int t = 0; t < ticks; ++t) {
                    if (!controller.step(collision, state, {along.x, along.z}, false, 1.f / 60.f)) return false;
                    doors.advance(1.f / 60.f, collision);
                }
                return true;
            };
            auto through = [&] { return fuhgl::math::dot(state.feet - placement.position, along) > 0.5f; };
            if (!walk(90) || through()) return fail("A closed door blocks");
            if (doors.open(i) || !doors.toggleNear(state.feet, c.radius, c.height, collision) || !doors.open(i) ||
                doors.openCount() != 1 || doors.openness(i) != 0.f) return fail("Interact opens the door");
            // Still sliding after 0.2 s: the box blocks until the door is fully open.
            if (!walk(12) || through() || doors.openness(i) <= 0.f || doors.openness(i) >= 1.f) return fail("The door slides open");
            if (!walk(90) || !through() || doors.openness(i) != 1.f) return fail("The body passes an open door");
            // A ball or crate in the doorway (PlayObjects::occupied) also keeps it open.
            physics::CharacterState outside;
            if (!controller.spawn(collision, before.x, before.z, outside) ||
                doors.nearest(outside.feet) != static_cast<int>(i) ||
                doors.toggleNear(outside.feet, c.radius, c.height, collision, [](const physics::Aabb&) { return true; }) ||
                !doors.open(i)) return fail("A door closes on an occupied doorway");
            // Step back into the doorway: closing must be refused there.
            const Vec3 inside = placement.position;
            physics::CharacterState doorway;
            if (controller.spawn(collision, inside.x, inside.z, doorway) &&
                doors.toggleNear(doorway.feet, c.radius, c.height, collision)) return fail("A door closes on the body");
            return true;
        }
    }
    return fail("No door with free floor on both sides");
}

// A modular dungeon as the level world: parameters in the document, rooms
// generated deterministically, undoable, playable with collision.
bool dungeonChecks(const fs::path& project) {
    std::string error;
    Json response, info;
    auto check = [&](bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << '\n';
        return ok;
    };
    ed::Session session;
    if (!check(session.open(project, error) && !session.dungeon(), "Open dungeon fixture") ||
        !check(session.console(R"(world_set_dungeon {"seed":7})", response, error) && session.dungeon() &&
               session.level().world->kind == fuhgame::project::LevelWorldKind::Dungeon && session.dirty(), "Set dungeon") ||
        !check(session.console("project_info", info, error) && info.at("world").at("kind").asString() == "dungeon" &&
               info.at("world").at("rooms").size() == 9, "Rooms listed")) return false;
    const auto first = info.at("world").at("topologyHash").asString();
    if (!check(session.console(R"(world_set_dungeon {"seed":8})", response, error) &&
               session.console("project_info", info, error) && info.at("world").at("topologyHash").asString() != first,
               "Another seed, another layout") ||
        !check(session.console("command_undo", response, error) && session.console("project_info", info, error) &&
               info.at("world").at("topologyHash").asString() == first, "Undo restores the layout")) return false;
    const auto content = session.dungeon();
    if (!check(!session.console(R"(world_set_dungeon {"roomCount":99})", response, error) && session.dungeon() == content, "Reject too many rooms") ||
        !check(!session.console(R"(world_set_dungeon {"colour":1})", response, error), "Reject unknown argument") ||
        !check(session.console(R"(level_snap_to_ground {"id":"beacon"})", response, error) &&
               response.at("translation")[1].number == 0, "Snap onto the dungeon floor")) return false;
    // Room overrides: tag and clear one room; kept while the graph is unchanged.
    const auto fullProps = info.at("world").at("props").number;
    if (!check(session.console(R"(dungeon_room_override {"room":3,"tag":"boss","clearProps":true})", response, error) &&
               session.console("project_info", info, error) && info.at("world").at("props").number < fullProps &&
               info.at("world").at("rooms")[3].at("tag").asString() == "boss" && session.dungeon()->roomTags[3] == "boss",
               "Override a room") ||
        !check(!session.console(R"(dungeon_room_override {"room":40})", response, error), "Reject a missing room") ||
        !check(!session.console(R"(dungeon_room_override {"room":0,"type":"hall"})", response, error), "Entrance keeps its type") ||
        !check(!session.console(R"(dungeon_room_override {"room":2,"type":"attic"})", response, error), "Reject an unknown type") ||
        !check(!session.console(R"(dungeon_room_override {"room":2,"tag":"Big Boss"})", response, error), "Reject an invalid tag") ||
        !check(session.console(R"(world_set_dungeon {"era":"antique"})", response, error) &&
               response.at("overridesDropped").number == 0 && session.level().world->dungeon.roomOverrides.size() == 1,
               "Same graph keeps overrides") ||
        !check(session.console("command_undo", response, error), "Undo era") ||
        !check(session.console(R"(world_set_dungeon {"seed":9})", response, error) &&
               response.at("overridesDropped").number == 1 && session.level().world->dungeon.roomOverrides.empty(),
               "New graph drops overrides") ||
        !check(session.console("command_undo", response, error) && session.level().world->dungeon.roomOverrides.size() == 1,
               "Undo restores overrides") ||
        !check(session.console(R"(dungeon_room_override {"room":3,"tag":null,"clearProps":false})", response, error) &&
               session.level().world->dungeon.roomOverrides.empty() && session.level().world->dungeon.overridesTopology.empty(),
               "Remove the override") ||
        !check(session.console("command_undo", response, error), "Undo removal")) return false;
    // Type override: same graph, new role; furniture follows, the exit refuses.
    {
        const auto content = session.dungeon();
        unsigned target = 1;
        while (target == content->level.exit || target == 3 ||
               content->level.rooms[target].type == fuhglgraphics::procedural::DungeonRoomType::Vault) ++target;
        const auto hash = content->level.topologyHash;
        const auto exitCommand = std::string(R"(dungeon_room_override {"type":"hall","room":)") + std::to_string(content->level.exit) + "}";
        const auto typeCommand = std::string(R"(dungeon_room_override {"type":"vault","room":)") + std::to_string(target) + "}";
        if (!check(!session.console(exitCommand, response, error), "Exit keeps its type") ||
            !check(session.console(typeCommand, response, error) && session.dungeon()->level.topologyHash == hash &&
                   session.dungeon()->level.rooms[target].type == fuhglgraphics::procedural::DungeonRoomType::Vault &&
                   session.dungeon()->level.rooms[target].generatedType == content->level.rooms[target].type &&
                   session.level().world->dungeon.roomOverrides.size() == 2, "Override a room type") ||
            !check(session.console("project_info", info, error) &&
                   info.at("world").at("rooms")[target].at("type").asString() == "vault" &&
                   info.at("world").at("rooms")[target].at("generatedType").asString() != "vault", "Type listed") ||
            !check(session.console(R"(dungeon_spawn_rules {"rules":[{"roomType":"vault","prefabAsset":"marker"}]})", response, error) &&
                   std::count(session.dungeon()->spawnRooms.begin(), session.dungeon()->spawnRooms.end(), target) == 1,
                   "Spawn rules follow the new type") ||
            !check(session.console("command_undo", response, error) && session.console("command_undo", response, error) &&
                   session.level().world->dungeon.roomOverrides.size() == 1 &&
                   session.dungeon()->level.rooms[target].type == content->level.rooms[target].type, "Undo the type")) return false;
    }
    ed::Session other;
    Json otherInfo;
    if (!check(other.open(project, error) && other.console(R"(world_set_dungeon {"seed":7})", response, error) &&
               other.console("project_info", otherInfo, error) && otherInfo.at("world").at("topologyHash").asString() == first,
               "Same parameters, same layout")) return false;
    if (!doorChecks(*session.dungeon())) return false;
    // Spawn rules: one marker per room but the entrance, two more in the boss room.
    const auto rooms = static_cast<std::size_t>(info.at("world").at("rooms").size());
    if (!check(session.console("game_play", response, error), "Play without spawns")) return false;
    const auto plainEntities = response.at("entities").number;
    if (!check(session.console("game_stop", response, error), "Stop plain run") ||
        !check(session.console(R"(dungeon_spawn_rules {"rules":[{"prefabAsset":"marker"},{"tag":"boss","prefabAsset":"tower","count":2}]})",
                               response, error) && response.at("spawnRules").size() == 2, "Set spawn rules") ||
        !check(session.console("project_info", info, error) && info.at("world").at("spawns").size() == rooms - 1 + 2, "Spawns listed") ||
        !check(!session.console(R"(dungeon_spawn_rules {"rules":[{"prefabAsset":"ghost"}]})", response, error), "Reject an unknown prefab") ||
        !check(!session.console(R"(dungeon_spawn_rules {"rules":[{"prefabAsset":"marker","roomType":"attic"}]})", response, error),
               "Reject an unknown room type") ||
        !check(!session.console(R"(dungeon_spawn_rules {"rules":[{"prefabAsset":"marker","count":5}]})", response, error),
               "Reject too many per room")) return false;
    {
        const auto content = session.dungeon();
        bool onSockets = true, bossTowers = false;
        for (std::size_t i = 0; i < content->spawns.size(); ++i) {
            const auto& spawn = content->spawns[i];
            bool found = false;
            for (const auto& socket : content->level.sockets)
                found = found || (std::abs(socket.position.x - float(spawn.transform.translation[0])) < 1e-4f &&
                                  std::abs(socket.position.z - float(spawn.transform.translation[2])) < 1e-4f &&
                                  socket.name.rfind("room/" + std::to_string(content->spawnRooms[i]) + "/spawn_", 0) == 0);
            onSockets = onSockets && found && content->spawnRooms[i] != content->level.entrance;
            bossTowers = bossTowers || (content->spawnRooms[i] == 3 && spawn.prefabAssetId == "tower");
        }
        if (!check(onSockets && bossTowers, "Spawns sit on room spawn sockets")) return false;
    }
    if (!check(session.console("game_play", response, error) && response.at("entities").number > plainEntities, "Spawns are instantiated") ||
        !check(session.console("game_stop", response, error) && session.console("command_undo", response, error) &&
               session.level().world->dungeon.spawnRules.empty() && session.dungeon()->spawns.empty(), "Undo spawn rules")) return false;
    // Play: spawn in the entrance room, walk, collide.
    const auto& play = session.play();
    if (!check(session.console("game_play", response, error) && play.running() && play.grounded() &&
               response.at("collisionChunks").number == 1, "Play the dungeon")) return false;
    const auto start = play.playerFeet();
    const auto direction = play.spawnDirection();
    const auto move = std::string(R"(game_step {"ticks":60,"move":[)") + std::to_string(direction.x) + "," + std::to_string(direction.z) + "]}";
    if (!check(session.console(move, response, error) && fuhgl::math::length(play.playerFeet() - start) > 0.5f, "Walk in the dungeon") ||
        !check(session.console(R"(game_step {"ticks":600,"move":[1,0]})", response, error) &&
               std::abs(play.playerFeet().x - start.x) < 40.f, "Walls stop the player") ||
        !check(session.console("game_stop", response, error), "Stop") ||
        !check(session.console("world_clear", response, error) && !session.level().world && !session.dungeon(), "Clear the world") ||
        !check(session.console("command_undo", response, error) && session.dungeon() &&
               session.dungeon()->roomTags[3] == "boss", "Undo clear")) return false;
    return true;
}
} // namespace

// P4.6: an AI checks the physics setup before playing and kicks bodies in the
// isolated run; neither touches the saved level.
bool physicsAssistChecks(const fs::path& source) {
    TempDir temporary{makeTemp("fuhgame-physics-assist-test-")};
    if (temporary.path.empty()) return false;
    fs::copy(source, temporary.path, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    ed::Session session;
    Json response;
    std::string error;
    const auto call = [&](const std::string& command) { return session.console(command,response,error); };
    const auto check = [&](bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << " / " << fuhglgraphics::io::writeJson(response) << '\n';
        return ok;
    };
    const auto hasIssue = [&](const std::string& code, const std::string& placement) {
        for (const auto& issue : response.at("issues").arr)
            if (issue.at("code").str == code)
                for (const auto& item : issue.at("placements").arr) if (item.str == placement) return true;
        return false;
    };
    if (!check(session.open(temporary.path,error) && call("physics_check") && response.at("ok").asBool() &&
        call(R"(body_create {"id":"kick","shape":"ball","size":[0.5,0.5,0.5],"translation":[0,0,3]})") &&
        call(R"(body_create {"id":"crowd","shape":"box","size":[0.5,0.5,0.5],"translation":[0.2,0,3]})") &&
        call("physics_check") && !response.at("ok").asBool() && hasIssue("start_overlap","kick-1") &&
        hasIssue("start_overlap","crowd-1") && !call(R"(physics_check {"x":1})"), "Overlap is reported")) return false;
    // One-click fixes: each is an ordinary undoable edit and clears its hint.
    if (!check(call(R"(physics_fix {"code":"start_overlap","placement":"kick-1"})") && call("physics_check") &&
        response.at("ok").asBool() && call("command_undo") && call("physics_check") && !response.at("ok").asBool() &&
        hasIssue("start_overlap","kick-1") &&
        !call(R"(physics_fix {"code":"mass_ratio","placement":"kick-1"})") &&
        !call(R"(physics_fix {"code":"nope","placement":"kick-1"})") &&
        !call(R"(physics_fix {"code":"start_overlap"})"), "Overlap fix moves apart and undoes")) return false;
    if (!check(call(R"(body_create {"id":"pea","shape":"ball","size":[0.15,0.15,0.15],"ccd":false,"translation":[10,0,10]})") &&
        call(R"(body_create {"id":"feather","shape":"box","size":[0.5,0.5,0.5],"mass":0.1,"translation":[12,0,10]})") &&
        call(R"(body_create {"id":"anvil","shape":"box","size":[0.5,0.5,0.5],"mass":50,"translation":[14,0,10]})") &&
        call(R"(joint_create {"id":"heavy-link","a":"feather-1","b":"anvil-1","kind":"fixed"})") &&
        call("physics_check") && hasIssue("tunneling_risk","pea-1") && hasIssue("mass_ratio","feather-1"),
        "Tunneling and mass ratio are reported")) return false;
    if (!check(call(R"(physics_fix {"code":"tunneling_risk","placement":"pea-1"})") &&
        call(R"(physics_fix {"code":"mass_ratio","placement":"feather-1"})") && call("physics_check") &&
        !hasIssue("tunneling_risk","pea-1") && !hasIssue("mass_ratio","feather-1") &&
        !call(R"(physics_fix {"code":"tunneling_risk","placement":"pea-1"})"), "Protection and mass fixes clear their hints")) return false;
    if (!check(call(R"(level_delete {"id":"pea-1"})") && call(R"(level_delete {"id":"feather-1"})") &&
        call(R"(level_delete {"id":"anvil-1"})"), "Remove the fixture bodies")) return false;
    if (!check(call(R"(level_delete {"id":"crowd-1"})") && call("physics_check") && response.at("ok").asBool() &&
        call("project_save"), "Moving the problem away clears it")) return false;
    const auto bytes = fileText(temporary.path/"levels/workshop.json");
    const auto ballX = [&]() {
        for (const auto& body : response.at("bodies").at("list").arr)
            if (body.at("placement").str == "kick-1") return body.at("center")[0].number;
        return -1000.0;
    };
    if (!check(!call(R"(game_body_push {"placement":"kick-1","velocity":[6,0,0]})") &&
        call("game_play") && call(R"(game_step {"ticks":20})"), "Push needs a running game")) return false;
    const double before = ballX();
    if (!check(before > -1 && call(R"(game_body_push {"placement":"kick-1","velocity":[6,0,0]})") &&
        call(R"(game_step {"ticks":30})") && ballX() > before + 1.0 &&
        !call(R"(game_body_push {"placement":"nothing","velocity":[1,0,0]})") &&
        !call(R"(game_body_push {"placement":"kick-1","velocity":[40,40,0]})") &&
        !call(R"(game_body_push {"placement":"kick-1","velocity":[1,0]})") &&
        call("game_stop") && fileText(temporary.path/"levels/workshop.json")==bytes, "Push kicks only the play run")) return false;
    return true;
}

// A game of several levels in the editor: game.json tools, level_create /
// level_open, and a rule's level_load during play opening the other level.
bool multiLevelChecks(const fs::path& source) {
    TempDir temporary{makeTemp("fuhgame-castle-test-")};
    if (temporary.path.empty()) return false;
    fs::copy(source, temporary.path, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    // Save games of this check go to the temporary project, not the user's folder.
    const auto saves = (temporary.path / ".saves").string();
#if defined(_WIN32)
    _putenv_s("FUHGAME_SAVE_DIR", saves.c_str());
#else
    setenv("FUHGAME_SAVE_DIR", saves.c_str(), 1);
#endif
    ed::Session session;
    Json response;
    std::string error;
    const auto call = [&](const std::string& command) { return session.console(command, response, error); };
    const auto check = [&](bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << " / " << fuhglgraphics::io::writeJson(response) << '\n';
        return ok;
    };
    if (!check(session.open(temporary.path, error) && session.level().id == "courtyard" &&
               session.levelPath() == "levels/courtyard.json", "Open castle quest") ||
        !check(call("game_get") && response.at("levels").size() == 2 && response.at("items").size() == 3 &&
               response.at("keepLevels").asBool(false) && response.at("ruleTexts").size() == 4, "Read game.json") ||
        !check(call(R"(game_set {"kind":"item","value":{"id":"map","label":"Karte","max":1}})") &&
               response.at("items").size() == 4, "Add an item") ||
        !check(!call(R"(game_set {"kind":"rule","value":{"id":"x","when":{"event":"start"},"then":[{"do":"level_load","target":"nowhere"}]}})"),
               "Unknown level refused") ||
        !check(call(R"(game_delete {"kind":"item","id":"map"})") && response.at("items").size() == 3, "Delete an item") ||
        !check(call(R"(game_options {"keepLevels":false})") && !response.contains("keepLevels") &&
               call(R"(game_options {"keepLevels":true})"), "Options") ||
        !check(!session.dirty(), "game.json edits are saved at once") ||
        // A new level, opened and back.
        !check(call(R"(level_create {"id":"attic"})") && session.manifest().levels.size() == 2 &&
               fs::exists(temporary.path / "levels/attic.json") && !session.dirty(), "Create a level") ||
        !check(call(R"(level_open {"id":"attic"})") && session.level().id == "attic" && session.placements().empty(), "Open a level") ||
        !check(call(R"(level_open {"id":"courtyard"})") && session.level().id == "courtyard", "Open the start level again"))
        return false;
    // A rule that leaves at once: the editor opens the cellar and the game goes on there.
    if (!check(call(R"(logic_set_rule {"rule":{"id":"go","when":{"event":"start"},"then":[{"do":"level_load","target":"cellar","at":"stairs"}]}})") &&
               session.dirty(), "Add a leave rule") ||
        !check(call("game_play") && !call("game_step {\"ticks\":2}") && error.find("unsaved") != std::string::npos &&
               !session.play().running(), "Unsaved level stops the switch") ||
        !check(call("project_save") && call("game_play") && call(R"(game_item_set {"item":"key","count":1})") &&
               call("game_step {\"ticks\":3}") && session.level().id == "cellar" && session.play().running() &&
               response.at("level").str == "cellar" && response.at("game").at("items").at("key").number == 1, "Level switch in the editor") ||
        !check(call("game_save {\"slot\":\"castle\"}") && call("game_stop") && call(R"(level_open {"id":"courtyard"})") &&
               call("game_load {\"slot\":\"castle\"}") && session.level().id == "cellar" && response.at("level").str == "cellar",
               "A save opens its level"))
        return false;
    return true;
}

// QE-02D.1: create/register, batch authoring and play isolation through the
// actual Session/MCP commands, on a private copy of the two-level game.
bool questAuthoringChecks(const fs::path& source) {
    TempDir temporary{makeTemp("fuhgame-quest-authoring-")};
    if (temporary.path.empty()) return false;
    fs::copy(source, temporary.path, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    ed::Session session;
    Json response;
    std::string error;
    const auto call = [&](const std::string& command) { return session.console(command, response, error); };
    const auto check = [&](bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << " / " << fuhglgraphics::io::writeJson(response) << '\n';
        return ok;
    };
    const auto levelFile = temporary.path / "levels/courtyard.json";
    const auto levelBytes = fileText(levelFile);
    const auto questFile = temporary.path / "quests/authoring-test.quest.json";
    if (!check(session.open(temporary.path, error) && call("quest_list") && response.size() == 0, "Empty quest catalog") ||
        !check(call(R"(quest_create {"id":"authoring-test"})") && session.dirty() && fs::exists(questFile),
               "Create quest template and stage registration") ||
        !check(!call(R"(quest_open {"asset":"authoring-test"})"), "Save registration before open") ||
        !check(call("command_undo") && !session.dirty() && fs::exists(questFile), "Undo only registration, not file") ||
        !check(call("command_redo") && session.dirty() && call("project_save") && !session.dirty() &&
               fileText(levelFile) == levelBytes, "Redo registration and preserve untouched level bytes") ||
        !check(call(R"(quest_open {"asset":"authoring-test"})") && call("quest_validate"), "Open and validate")) return false;
    Json rpc;
    if (!check(parseJson(ed::handleMcpLine(session, R"({"jsonrpc":"2.0","id":9,"method":"tools/call","params":{"name":"quest_validate","arguments":{}}})"), rpc) &&
               !rpc.at("result").at("isError").asBool(true), "Quest MCP tools/call validation")) return false;
    const auto original = fileText(questFile);
    const auto batch = R"(quest_batch {"operations":[
      {"op":"node_add","node":{"id":"delay","kind":"wait-ticks","ticks":2}},
      {"op":"edge_replace","edge":{"id":"next","from":{"node":"start","port":"next"},"to":{"node":"delay","port":"in"}}},
      {"op":"edge_add","edge":{"id":"finish","from":{"node":"delay","port":"next"},"to":{"node":"complete","port":"in"}}}]})";
    if (!check(call(batch) && session.dirty() && fileText(questFile) == original, "One draft batch, no file write") ||
        !check(!call("project_save") && !call("game_play") && !session.play().running(), "Unsaved quest cannot be played or implicitly saved") ||
        !check(call("quest_undo") && !session.dirty() && call("quest_redo") && session.dirty(), "Asset-local undo and redo") ||
        !check(call("quest_save") && !session.dirty() && fileText(questFile) != original, "Explicit quest save") ||
        !check(call("game_play") && session.play().quests(), "Start isolated quest-enabled run")) return false;
    const auto saved = fileText(questFile);
    std::uint64_t id = 0;
    if (!check(session.play().startQuest("authoring-test", {}, id, error), "Start quest explicitly") ||
        !check(!call("quest_undo") && !call("quest_save"), "No draft mutation while playing") ||
        !check(call(R"(game_step {"ticks":3})") && session.play().quests()->find(id) &&
               session.play().quests()->find(id)->status == fuhgame::runtime::QuestStatus::Completed,
               "Play the authored quest") ||
        !check(call("game_stop") && fileText(questFile) == saved && fileText(levelFile) == levelBytes && !session.dirty(),
               "Play/stop leaves authored data untouched")) return false;
    ed::Session reopened;
    return check(reopened.open(temporary.path, error) &&
                 reopened.console(R"(quest_open {"asset":"authoring-test"})", response, error) &&
                 response.at("definition").at("nodes").size() == 3 && !reopened.dirty(), "Save and reopen");
}

// P4.7: the genre-neutral physics example plays headless exactly as the
// tutorial describes: a ball rolls down a rotated ramp into a goal zone, a
// motor opens a hinged door to its limit and a ball keeps bouncing on rubber.
bool physicsDemoChecks(const fs::path& source) {
    TempDir temporary{makeTemp("fuhgame-physics-demo-test-")};
    if (temporary.path.empty()) return false;
    fs::copy(source, temporary.path, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    ed::Session session;
    Json response;
    std::string error;
    const auto call = [&](const std::string& command) { return session.console(command,response,error); };
    const auto check = [&](bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << " / " << fuhglgraphics::io::writeJson(response) << '\n';
        return ok;
    };
    if (!check(session.open(temporary.path,error) && call("physics_check") && response.at("ok").asBool() &&
        session.level().joints.size() == 1, "Physics demo is set up without hints")) return false;
    const auto bytes = fileText(temporary.path/"levels/workshop.json");
    if (!fuhgame::physics::World::backendAvailable())
        return check(!call("game_play") && error.find("Bullet") != std::string::npos, "Physics demo needs Bullet");
    const auto center = [&](const std::string& placement) {
        for (const auto& body : response.at("bodies").at("list").arr)
            if (body.at("placement").str == placement) return body.at("center");
        return Json{};
    };
    if (!check(call("game_play"), "Play physics demo")) return false;
    double lowest = 10, highestAfter = 0;
    bool bounced = false;
    for (int step = 0; step < 18; ++step) {
        if (!check(call(R"(game_step {"ticks":10})"), "Step physics demo")) return false;
        const double y = center("bouncer-1")[1].number;
        if (y < lowest) lowest = y;
        if (lowest < 0.6 && y > lowest + 1.0) { bounced = true; highestAfter = std::max(highestAfter, y); }
    }
    const auto& messages = response.at("messages").arr;
    const auto& joint = response.at("joints")[0];
    if (!check(response.at("bodies").at("total").number == 3 && center("rollball-1")[0].number > 3.0 &&
        center("rollball-1")[1].number < 0.4 && messages.size() == 1 && messages[0].at("text").str == "Ball im Ziel!" &&
        joint.at("active").asBool() && joint.at("angleDegrees").number > 85 && joint.at("angleDegrees").number < 91 &&
        bounced && highestAfter > 1.5, "Ramp, goal zone, motor door and rubber bounce")) return false;
    return check(call("game_stop") && fileText(temporary.path/"levels/workshop.json") == bytes,
                 "Playing the demo keeps the level file");
}

bool physicsHingesChecks(const fs::path& source) {
    ExampleRun run;
    if (!run.check(run.open(source, "fuhgame-physics-hinges-test-") && run.session.level().joints.size() == 2,
                   "Hinge example is set up without hints")) return false;
    {
        fuhgame::project::Manifest manifest;
        fuhgame::audio::Sound hum;
        if (!run.check(fuhgame::project::decodeManifest(fileText(run.temporary.path/"project.json"), manifest, run.error) &&
                       fuhgame::runtime::loadSoundAsset(run.temporary.path, manifest, "hum", 44100, hum, run.error) &&
                       hum.samples.size() == 44100, "The pendulum hum is a valid sound asset")) return false;
    }
    if (!fuhgame::physics::World::backendAvailable())
        return run.check(!run.call("game_play") && run.error.find("Bullet") != std::string::npos, "Hinge example needs Bullet");
    const auto bytes = fileText(run.temporary.path/"levels/hinges.json");
    if (!run.check(run.call("game_play"), "Play hinge example")) return false;
    double pendulumPeak = 0, seesawPeak = 0;
    for (int step = 0; step < 30; ++step) {
        if (!run.check(run.call(R"(game_step {"ticks":10})"), "Step hinge example")) return false;
        for (const auto& joint : run.response.at("joints").arr) {
            const double angle = std::abs(joint.at("angleDegrees").number);
            if (joint.at("id").str == "pendulum-hinge") pendulumPeak = std::max(pendulumPeak, angle);
            if (joint.at("id").str == "seesaw-hinge") seesawPeak = std::max(seesawPeak, angle);
        }
    }
    if (!run.check(run.response.at("bodies").at("total").number == 4 && pendulumPeak > 12 && pendulumPeak <= 81 &&
                   seesawPeak > 15 && seesawPeak <= 21 && run.center("rollball-1")[0].number > 4.5,
                   "Pendulum is hit by the ball and the seesaw tips to its limit")) return false;
    return run.check(run.call("game_stop") && fileText(run.temporary.path/"levels/hinges.json") == bytes,
                     "Playing the hinge example keeps the level file");
}

bool physicsDominoChecks(const fs::path& source) {
    ExampleRun run;
    if (!run.check(run.open(source, "fuhgame-physics-domino-test-") && run.session.level().joints.empty(),
                   "Domino example is set up without hints")) return false;
    if (!fuhgame::physics::World::backendAvailable())
        return run.check(!run.call("game_play") && run.error.find("Bullet") != std::string::npos, "Domino example needs Bullet");
    const auto bytes = fileText(run.temporary.path/"levels/chain.json");
    if (!run.check(run.call("game_play"), "Play domino example")) return false;
    for (int step = 0; step < 40; ++step)
        if (!run.check(run.call(R"(game_step {"ticks":10})"), "Step domino example")) return false;
    int fallen = 0;
    for (const auto& body : run.response.at("bodies").at("list").arr)
        if (body.at("placement").str.rfind("domino-", 0) == 0 && body.at("center")[1].number < 0.35) ++fallen;
    const auto& messages = run.response.at("messages").arr;
    if (!run.check(run.response.at("bodies").at("total").number == 15 && fallen == 14 && messages.size() == 1 &&
                   messages[0].at("text").str == "Alle Dominosteine sind gefallen!",
                   "Ball starts the chain: all 14 dominoes fall and the goal fires")) return false;
    return run.check(run.call("game_stop") && fileText(run.temporary.path/"levels/chain.json") == bytes,
                     "Playing the domino example keeps the level file");
}

// AUD-5/AUD-7: "audio.source" plays from the world, follows its body and is
// muffled by an obstacle in between; sounds are project assets.
bool audioSourceChecks(const fs::path& source) {
    ExampleRun probe;
    if (!probe.check(probe.open(source, "fuhgame-audio-probe-") && probe.call("game_play") && probe.call(R"(game_step {"ticks":2})"),
                     "Audio probe plays")) return false;
    const auto player = probe.response.at("player");
    const double px = player[0].number, py = player[1].number, pz = player[2].number;
    probe.call("game_stop");
    const auto write = [](const fs::path& path, const std::string& text) {
        fs::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary) << text;
    };
    const auto placement = [&](const std::string& id, const std::string& prefab, double x, double y, double z) {
        std::ostringstream text;
        text << R"({"id":")" << id << R"(","prefabAsset":")" << prefab << R"(","transform":{"rotation-degrees":[0,0,0],"scale":[1,1,1],"translation":[)"
             << x << ',' << y << ',' << z << R"(]},"variantAsset":null})";
        return text.str();
    };
    ExampleRun run;
    run.temporary.path = makeTemp("fuhgame-audio-test-");
    if (run.temporary.path.empty()) return false;
    fs::copy(source, run.temporary.path, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    const auto root = run.temporary.path;
    const auto prefab = [](const std::string& id, const std::string& body) {
        return std::string(R"({"entities":[{"components":[{"fields":{},"type":"scene.transform","version":1},)") + body +
               R"(],"id":"base","parent":null}],"formatVersion":1,"id":")" + id + R"("})";
    };
    const std::string audio = R"({"fields":{"sound":"hum","min-distance":2,"max-distance":60},"type":"audio.source","version":1})";
    write(root/"sounds/hum.sound.json", R"({"type":"tone","seconds":0.5,"frequency":220})");
    write(root/"prefabs/game/radio.json", prefab("radio", audio));
    write(root/"prefabs/game/rollradio.json", prefab("rollradio",
        R"({"fields":{"shape":"ball","size":[0.5,0.5,0.5]},"type":"physics.body","version":1},)" + audio));
    Json manifest;
    if (!parseJson(fileText(root/"project.json"), manifest)) return false;
    for (const auto& entry : {std::pair<const char*, const char*>{"hum", "sounds/hum.sound.json"},
                              {"radio", "prefabs/game/radio.json"}, {"rollradio", "prefabs/game/rollradio.json"}}) {
        Json asset;
        asset.type = Json::Type::Object;
        asset.obj["id"].type = Json::Type::String; asset.obj["id"].str = entry.first;
        asset.obj["path"].type = Json::Type::String; asset.obj["path"].str = entry.second;
        manifest.obj["assets"].arr.push_back(asset);
    }
    write(root/"project.json", fuhglgraphics::io::writeJson(manifest));
    std::string level = fileText(root/"levels/workshop.json");
    const auto at = level.find("\"authored\"");
    const auto open = level.find('[', at);
    const std::string extra = placement("radio-clear", "radio", px, py, pz - 8) + "," +
                              placement("radio-wall", "radio", px, py, pz + 8) + "," +
                              placement("wall-post", "post", px, py, pz + 4) + "," +
                              placement("radio-ball", "rollradio", px + 2, py + 3, pz - 3) + ",";
    level.insert(open + 1, extra);
    write(root/"levels/workshop.json", level);
    fuhgame::audio::NullDevice device;
    if (!run.check(run.session.open(root, run.error), "Open the audio project")) return false;
    run.session.play().setAudio(true, &device);
    if (!fuhgame::physics::World::backendAvailable()) return true; // bodies need Bullet in this project
    if (!run.check(run.call("game_play") && run.call(R"(game_step {"ticks":60})"), "Play with sound")) return false;
    const auto& sources = run.response.at("audio").at("sources").arr;
    const auto find = [&](const std::string& id) -> const Json* {
        for (const auto& item : sources) if (item.at("placement").str == id) return &item;
        return nullptr;
    };
    const auto* clear = find("radio-clear");
    const auto* wall = find("radio-wall");
    const auto* ball = find("radio-ball");
    if (!run.check(sources.size() == 3 && clear && wall && ball && clear->at("occlusion").number == 0 &&
                   wall->at("occlusion").number > 0.7 && ball->at("position")[1].number < py + 2.0 &&
                   clear->at("distance").number > 7 && clear->at("distance").number < 10 && clear->at("sound").str == "hum",
                   "Sources report distance, follow bodies and muffle behind a wall")) return false;
    if (!run.check(run.call("game_stop"), "Stop")) return false;
    // Sound assets: other files and unknown IDs are rejected, silent by default.
    fuhgame::audio::Sound sound;
    std::string error;
    fuhgame::project::Manifest loaded;
    if (!run.check(fuhgame::project::decodeManifest(fileText(root/"project.json"), loaded, error) &&
                   fuhgame::runtime::loadSoundAsset(root, loaded, "hum", 44100, sound, error) && sound.samples.size() > 20000 &&
                   !fuhgame::runtime::loadSoundAsset(root, loaded, "radio", 44100, sound, error) &&
                   error.find("not a sound") != std::string::npos &&
                   !fuhgame::runtime::loadSoundAsset(root, loaded, "nope", 44100, sound, error),
                   "Sound assets load from the manifest")) return false;
    run.session.play().setAudio(false);
    return run.check(run.call("game_play") && run.call(R"(game_step {"ticks":2})") && !run.response.contains("audio"),
                     "Sound is off by default");
}

int main(int argc, char** argv) {
    if (argc != 3) return 1;
    struct Temp {
        fs::path path;
        ~Temp() { if (!path.empty()) { std::error_code ec; fs::remove_all(path, ec); } }
    } temporary;
    for (int i = 0; i < 100; ++i) {
        auto path = fs::temp_directory_path() / ("fuhgame-editor-test-" + std::to_string(i));
        if (fs::create_directory(path)) { temporary.path = path; break; }
    }
    if (temporary.path.empty()) return 1;
    fs::copy(argv[1], temporary.path, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    ed::Session session;
    Json response;
    std::string error;
    auto check = [&](bool ok, const char* message) {
        if (!ok) std::cerr << message << ": " << error << '\n';
        return ok;
    };
    if (!dungeonChecks(argv[1]) || !propChecks(argv[1]) || !gameObjectChecks(argv[1]) || !bodyInspectorChecks(argv[1]) || !materialChecks(argv[1]) || !colliderChecks(argv[1]) || !jointChecks(argv[1]) || !jointGeometryChecks(argv[1]) || !physicsDebugChecks(argv[1]) || !anchorChecks(argv[1]) || !motorChecks(argv[1]) || !physicsAssistChecks(argv[1]) || !physicsDemoChecks(fs::path(argv[1]).parent_path() / "physics_demo") || !assetBrowserChecks(fs::path(argv[1]).parent_path() / "physics_demo") || !physicsHingesChecks(fs::path(argv[1]).parent_path() / "physics_hinges") || !physicsDominoChecks(fs::path(argv[1]).parent_path() / "physics_domino") || !audioSourceChecks(fs::path(argv[1]).parent_path() / "physics_demo") || !sliderChecks(argv[1]) || !servoChecks(argv[1]) || !ballJointChecks(argv[1]) || !springJointChecks(argv[1]) || !breakJointChecks(argv[1]) || !cameraChecks(argv[1]) || !templateChecks() || !multiLevelChecks(fs::path(argv[1]).parent_path() / "castle_quest") || !questAuthoringChecks(fs::path(argv[1]).parent_path() / "castle_quest")) return 1;
    if (!check(session.open(temporary.path, error), "Open fixture") ||
        !check(session.placements().size() == 3 && session.selection() == "beacon" && !session.dirty(), "Initial selection") ||
        !check(session.entityIds("beacon").size() == 2 && session.anchor("beacon")->translation.x == -2.f, "Native graph")) return 1;
    if (!check(session.console("level_select {\"id\":\"platform\"}", response, error), "Select") ||
        !check(session.selection() == "platform", "Shared selection")) return 1;
    const auto request = R"({"jsonrpc":"2.0","id":9,"method":"tools/call","params":{"name":"level_set_transform","arguments":{"id":"platform","translation":[3,1,2],"rotation-degrees":[0,45,0],"scale":[1,2,1]}}})";
    auto reply = ed::handleMcpLine(session, request);
    if (!check(parseJson(reply, response) && !response.at("result").at("isError").asBool(true), "MCP transform") ||
        !check(session.dirty() && session.canUndo() && session.anchor("platform")->translation.x == 3.f, "Native graph updated")) return 1;
    const auto* anchor = session.anchor("platform");
    if (!check(!session.console("level_set_transform {\"id\":\"platform\",\"translation\":[0,0,0],\"rotation-degrees\":[0,0,0],\"scale\":[0,1,1]}", response, error), "Reject invalid TRS") ||
        !check(session.anchor("platform") == anchor && session.dirty(), "Failed edit preserves graph") ||
        !check(!session.console("level_select {\"id\":\"beacon\",\"id\":\"platform\"}", response, error), "Reject duplicate keys") ||
        !check(!session.console("project_save {\"path\":\"../outside\"}", response, error), "No caller-supplied path") ||
        !check(session.console("command_undo", response, error) && !session.dirty() && session.canRedo(), "Undo to saved state") ||
        !check(session.console("command_redo", response, error) && session.dirty(), "Redo") ||
        !check(session.console("project_save", response, error) && !session.dirty(), "Save explicitly")) return 1;
    ed::Session reopened;
    if (!check(reopened.open(temporary.path, error) && reopened.anchor("platform")->translation.x == 3.f, "Reload saved state") ||
        !check(ed::handleMcpLine(session, R"({"jsonrpc":"2.0","method":"tools/call","params":{"name":"command_undo"}})").empty() && !session.dirty(), "Notification does not mutate") ||
        !check(parseJson(ed::handleMcpLine(session, R"({"jsonrpc":"2.0","id":1,"method":"initialize"})"), response) &&
               response.at("result").at("instructions").asString().find("fuhgl/render/solid.hpp") != std::string::npos, "MCP instructions name the CSG function") ||
        !check(response.at("result").at("instructions").asString().find("docs/concepts/lod.md") != std::string::npos, "MCP instructions name the LOD systems") ||
        !check(parseJson(ed::handleMcpLine(session, R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})"), response) && response.at("result").at("tools").size() == 126, "Tool discovery")) return 1;
    // The creation command must be discoverable with the same strict schema
    // consumed by GUI/MCP clients, not merely increase the catalogue count.
    const auto& discoveredTools = response.at("result").at("tools").arr;
    const auto creationTool = std::find_if(discoveredTools.begin(), discoveredTools.end(),
        [](const Json& tool) { return tool.at("name").asString() == "effect_create"; });
    if (!check(creationTool != discoveredTools.end(), "Discover effect_create")) return 1;
    const auto& creationSchema = creationTool->at("inputSchema");
    const auto& creationRequired = creationSchema.at("required");
    const auto& creationTemplates = creationSchema.at("properties").at("template").at("enum");
    if (!check(creationSchema.at("additionalProperties").isBool() &&
               !creationSchema.at("additionalProperties").asBool(true) &&
               creationRequired.size() == 3 &&
               creationRequired[0].asString() == "id" &&
               creationRequired[1].asString() == "name" &&
               creationRequired[2].asString() == "template" &&
               creationTemplates.size() == 2 &&
               creationTemplates[0].asString() == "fire" &&
               creationTemplates[1].asString() == "sparks", "Discover effect_create schema")) return 1;
    const auto timelineTool = std::find_if(discoveredTools.begin(), discoveredTools.end(),
        [](const Json& tool) { return tool.at("name").asString() == "effect_set_timeline"; });
    if (!check(timelineTool != discoveredTools.end(), "Discover effect_set_timeline")) return 1;
    const auto& timelineSchema = timelineTool->at("inputSchema");
    const auto& timelineDuration = timelineSchema.at("properties").at("duration");
    if (!check(!timelineSchema.at("additionalProperties").asBool(true) &&
               timelineSchema.at("required").size() == 2 &&
               timelineSchema.at("required")[0].asString() == "duration" &&
               timelineSchema.at("required")[1].asString() == "loop" &&
               timelineDuration.at("type").str == "number" &&
               timelineDuration.at("minimum").number == .001 && timelineDuration.at("maximum").number == 600 &&
               timelineSchema.at("properties").at("loop").at("type").str == "boolean",
               "Discover bounded timeline schema")) return 1;
    const auto seekTool = std::find_if(discoveredTools.begin(), discoveredTools.end(),
        [](const Json& tool) { return tool.at("name").asString() == "effect_preview_seek"; });
    if (!check(seekTool != discoveredTools.end(), "Discover effect_preview_seek")) return 1;
    const auto& seekSchema = seekTool->at("inputSchema");
    const auto& seekSeconds = seekSchema.at("properties").at("seconds");
    if (!check(!seekSchema.at("additionalProperties").asBool(true) &&
               seekSchema.at("required").size() == 1 && seekSchema.at("required")[0].asString() == "seconds" &&
               seekSeconds.at("type").str == "number" && seekSeconds.at("minimum").number == 0 &&
               seekSeconds.at("maximum").number == 600, "Discover bounded seek schema")) return 1;
    const auto previewStep = std::find_if(discoveredTools.begin(), discoveredTools.end(),
        [](const Json& tool) { return tool.at("name").asString() == "effect_preview_step"; });
    if (!check(previewStep != discoveredTools.end(), "Discover effect_preview_step")) return 1;
    const auto& previewSchema = previewStep->at("inputSchema");
    const auto& tickSchema = previewSchema.at("properties").at("ticks");
    if (!check(!previewSchema.at("additionalProperties").asBool(true) &&
               previewSchema.at("required").size() == 1 &&
               previewSchema.at("required")[0].asString() == "ticks" &&
               tickSchema.at("type").asString() == "integer" &&
               tickSchema.at("minimum").number == 1 && tickSchema.at("maximum").number == 600,
               "Discover bounded preview step schema")) return 1;
    std::istringstream input(std::string(65537, 'x') + "\n" + R"({"jsonrpc":"2.0","id":2,"method":"ping"})" + "\n");
    std::ostringstream output;
    ed::serveMcp(session, input, output);
    if (!check(output.str().find("Request too large") != std::string::npos && output.str().find("\"id\":2") != std::string::npos, "Bounded stdio recovery")) return 1;
    // Transactions: a batch is one undo step; any invalid step changes nothing.
    const auto depth = session.history().depth();
    if (!check(session.console("level_select {\"id\":\"beacon\"}", response, error), "Select before batch") ||
        !check(session.console(R"(command_batch {"label":"Arrange","commands":[
            {"tool":"level_set_transform","arguments":{"id":"platform","translation":[4,0,0],"rotation-degrees":[0,0,0],"scale":[1,1,1]}},
            {"tool":"level_set_transform","arguments":{"id":"beacon","translation":[0,0,5],"rotation-degrees":[0,90,0],"scale":[2,2,2]}},
            {"tool":"level_set_transform","arguments":{"id":"platform","translation":[6,0,0],"rotation-degrees":[0,0,0],"scale":[1,1,1]}}]})", response, error), "Batch") ||
        !check(response.at("results").size() == 3 && session.history().depth() == depth + 1 && session.dirty(), "Batch is one history entry") ||
        !check(session.anchor("platform")->translation.x == 6.f && session.anchor("beacon")->translation.z == 5.f, "Batch applied")) return 1;
    anchor = session.anchor("platform");
    if (!check(!session.console(R"(command_batch {"commands":[
            {"tool":"level_set_transform","arguments":{"id":"platform","translation":[9,0,0],"rotation-degrees":[0,0,0],"scale":[1,1,1]}},
            {"tool":"level_set_transform","arguments":{"id":"missing","translation":[0,0,0],"rotation-degrees":[0,0,0],"scale":[1,1,1]}}]})", response, error) &&
               error.find("command_batch[1]") != std::string::npos, "Reject batch with invalid step") ||
        !check(session.anchor("platform") == anchor && session.history().depth() == depth + 1, "Failed batch changes nothing") ||
        !check(!session.console(R"(command_batch {"commands":[{"tool":"project_save"}]})", response, error), "Only edit tools in a batch") ||
        !check(!session.console(R"(command_batch {"commands":[]})", response, error), "Reject empty batch") ||
        !check(session.console("level_select {\"id\":\"platform\"}", response, error), "Select after batch") ||
        !check(session.console("command_undo", response, error) && !session.dirty() &&
               session.anchor("platform")->translation.x == 3.f && session.anchor("beacon")->translation.z == 0.f, "Undo whole batch") ||
        !check(session.selection() == "beacon" && response.at("selection").asString() == "beacon", "Undo restores selection") ||
        !check(session.console("command_redo", response, error) && session.anchor("beacon")->translation.z == 5.f, "Redo whole batch")) return 1;
    // Log and replay: the applied records rebuild the same document from disk.
    if (!check(session.console("command_history", response, error) && response.at("canUndo").asBool(false) &&
               response.at("log").size() >= 5 && response.at("replay").size() == session.history().depth(), "History tool")) return 1;
    const auto& lastLog = response.at("log")[response.at("log").size() - 1];
    if (!check(lastLog.at("command").asString() == "command_batch" && lastLog.at("action").asString() == "redo", "Logged redo")) return 1;
    Json expected, actual;
    ed::Session replay;
    // The untouched source project is the base the history started from.
    if (!check(session.console("level_list", expected, error) && replay.open(argv[1], error), "Open replay base")) return 1;
    const auto records = session.replayLog();
    for (std::size_t i = 0; i < records.size(); ++i)
        if (!check(replay.call(records[i].at("cmd").asString(), records[i].at("arguments"), response, error), "Replay record")) return 1;
    if (!check(replay.console("level_list", actual, error) &&
               fuhglgraphics::io::writeJson(actual.at("placements"), 0) == fuhglgraphics::io::writeJson(expected.at("placements"), 0), "Replay reproduces document")) return 1;
    // Bounded history: older entries drop, the newest stay undoable.
    for (int i = 0; i < 40; ++i) {
        const auto line = "level_set_transform {\"id\":\"platform\",\"translation\":[" + std::to_string(i) +
            ",0,0],\"rotation-degrees\":[0,0,0],\"scale\":[1,1,1]}";
        if (!check(replay.console(line, response, error), "History fill")) return 1;
    }
    if (!check(replay.history().depth() == ed::Session::historyLimit, "History limit") ||
        !check(replay.console("level_set_transform {\"id\":\"platform\",\"translation\":[39,0,0],\"rotation-degrees\":[0,0,0],\"scale\":[1,1,1]}", response, error) &&
               replay.history().depth() == ed::Session::historyLimit && !replay.canRedo(), "No-op edit adds no entry")) return 1;
    for (std::size_t i = 0; i < ed::Session::historyLimit; ++i)
        if (!check(replay.console("command_undo", response, error), "Undo bounded history")) return 1;
    if (!check(!replay.canUndo() && replay.anchor("platform")->translation.x == 7.f, "Oldest kept state")) return 1;
    // Delete and duplicate are undoable edits and may be combined in a batch.
    ed::Session edits;
    if (!check(edits.open(argv[1], error), "Open edit fixture") ||
        !check(edits.console(R"(level_duplicate {"id":"beacon"})", response, error) && response.at("id").asString() == "beacon-copy" &&
               edits.selection() == "beacon-copy" && edits.placements().size() == 4 && edits.entityIds("beacon-copy").size() == 2, "Duplicate") ||
        !check(edits.console(R"(level_duplicate {"id":"beacon"})", response, error) && response.at("id").asString() == "beacon-copy-2", "Second duplicate") ||
        !check(!edits.console(R"(level_duplicate {"id":"beacon","newId":"platform"})", response, error), "Reject taken newId") ||
        !check(!edits.console(R"(level_duplicate {"id":"beacon","newId":"Bad Id"})", response, error), "Reject invalid newId") ||
        !check(edits.console(R"(level_delete {"id":"beacon-copy"})", response, error) && edits.placements().size() == 4 &&
               !edits.anchor("beacon-copy") && edits.selection() == "beacon-copy-2", "Delete") ||
        !check(edits.console("command_undo", response, error) && edits.anchor("beacon-copy") && edits.selection() == "beacon-copy-2", "Undo delete") ||
        !check(!edits.console(R"(level_delete {"id":"nothing"})", response, error), "Reject unknown delete")) return 1;
    // Placing a prefab (the drag-and-drop path) creates an authored, selected placement.
    const auto beforePlace = edits.placements().size();
    if (!check(edits.console(R"(level_place {"prefabAsset":"marker","translation":[2,0,-4]})", response, error) &&
               response.at("id").asString() == "marker-1" && edits.selection() == "marker-1" &&
               edits.placements().size() == beforePlace + 1 && edits.anchor("marker-1")->translation.z == -4.f, "Place prefab") ||
        !check(edits.console(R"(level_place {"prefabAsset":"marker"})", response, error) && response.at("id").asString() == "marker-2", "Auto ID") ||
        !check(!edits.console(R"(level_place {"prefabAsset":"marker","id":"platform"})", response, error), "Reject taken place id") ||
        !check(!edits.console(R"(level_place {"prefabAsset":"missing"})", response, error), "Reject unknown asset") ||
        !check(!edits.console(R"(level_place {"prefabAsset":"marker","colour":1})", response, error), "Reject unknown argument") ||
        !check(edits.console("command_undo", response, error) && edits.console("command_undo", response, error) &&
               edits.placements().size() == beforePlace && !edits.anchor("marker-1"), "Undo place")) return 1;
    const auto beforeBatch = edits.history().depth();
    if (!check(edits.console(R"(command_batch {"commands":[
            {"tool":"level_duplicate","arguments":{"id":"platform","newId":"platform-2"}},
            {"tool":"level_set_transform","arguments":{"id":"platform-2","translation":[0,0,-3],"rotation-degrees":[0,0,0],"scale":[1,1,1]}},
            {"tool":"level_delete","arguments":{"id":"checkpoint"}}]})", response, error) &&
               edits.history().depth() == beforeBatch + 1 && edits.anchor("platform-2")->translation.z == -3.f &&
               !edits.anchor("checkpoint") && edits.selection() == "platform-2", "Duplicate, move and delete in one batch") ||
        !check(edits.console("command_undo", response, error) && !edits.anchor("platform-2") && edits.anchor("checkpoint"), "Undo combined batch")) return 1;
    // A native generator's output is never edited in place. The command
    // creates a persisted hybrid replacement and undo restores procedural mode.
    auto procedural = reopened.level();
    procedural.mode = fuhgame::project::LevelMode::Procedural;
    procedural.authored.clear();
    Json parameters; parameters.type = Json::Type::Object;
    procedural.generator = fuhgame::project::LevelGeneratorSpec{"test-generator",1,7,parameters};
    fuhgame::project::LevelGenerators generators;
    if (!check(generators.add("test-generator",1,[](const auto&, auto& output, std::string&) {
        fuhgame::project::LevelPlacement generated;
        generated.id = "generated"; generated.prefabAssetId = "marker";
        output.push_back(generated); return true;
    },error), "Register native generator") ||
        !check(fuhgame::project::saveLevel(temporary.path,reopened.manifest().startLevel,procedural,reopened.manifest(),error), "Write procedural fixture") ||
        !check(reopened.open(temporary.path,error,generators), "Open procedural fixture") ||
        !check(reopened.console(R"(level_set_transform {"id":"generated","translation":[2,0,0],"rotation-degrees":[0,0,0],"scale":[1,1,1]})",response,error), "Generated transform") ||
        !check(reopened.level().mode == fuhgame::project::LevelMode::Hybrid && reopened.level().overrides.size() == 1 &&
               reopened.anchor("generated")->translation.x == 2.f, "Hybrid override") ||
        !check(reopened.console("command_undo",response,error) && reopened.level().mode == fuhgame::project::LevelMode::Procedural &&
               reopened.level().overrides.empty() && reopened.anchor("generated")->translation.x == 0.f && !reopened.dirty(), "Undo generated override") ||
        !check(reopened.console(R"(level_duplicate {"id":"generated"})", response, error) && reopened.level().authored.size() == 1 &&
               reopened.level().mode == fuhgame::project::LevelMode::Hybrid, "Duplicate generated as authored") ||
        !check(reopened.console(R"(level_delete {"id":"generated"})", response, error) && !reopened.anchor("generated") &&
               reopened.level().overrides.size() == 1 && !reopened.level().overrides.front().replacement, "Delete generated via removal override") ||
        !check(!reopened.console(R"(level_duplicate {"id":"generated-copy","newId":"generated"})", response, error), "Removed generated ID stays reserved")) return 1;
    if (!geoImportChecks(argv[1], fs::path(argv[2]) / "assets/geo") || !geoImportLocationChecks(argv[1], fs::path(argv[2]) / "assets/geo") ||
        !playChecks(argv[1], argv[2])) return 1;
    std::cout << "Editor session: validated shared command, rollback, undo/redo, transactions, history log, replay, save/reload and MCP transport\n";
}

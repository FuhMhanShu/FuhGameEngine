// M10 basis: export a saved project into a folder that runs without the editor.
#include <fuhgame/editor/session.hpp>
#include <fuhgame/project/level.hpp>
#include <fuhgame/project/effect_definition.hpp>
#include <fuhgame/project/project_export.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace fs = std::filesystem;
namespace pr = fuhgame::project;

namespace {
bool check(bool ok, const std::string& what) {
    if (!ok) std::cerr << "FAIL: " << what << '\n';
    return ok;
}
void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}
bool contains(const std::vector<std::string>& files, const std::string& name) {
    return std::find(files.begin(), files.end(), name) != files.end();
}
std::string read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 3) { std::cerr << "usage: project_export_test TREASURE_HUNT GEO_DEMO\n"; return 2; }
    const fs::path temp = fs::temp_directory_path() / ("fuhgame_export_test_" + std::to_string(std::rand()));
    fs::remove_all(temp);
    // A stand-in player and licence folder: the export only copies them.
    const auto tools = temp / "tools";
    write(tools / "fuhgame_player", "#!/bin/sh\n");
    write(tools / "licenses" / "LICENSE", "PolyForm\n");
    write(tools / "licenses" / "THIRD_PARTY.md", "third party\n");
    write(tools / "licenses" / "licenses" / "Bullet.txt", "zlib\n");
    const pr::ExportSettings settings{tools / "fuhgame_player", tools / "licenses"};
    int failures = 0;
    const auto expect = [&](bool ok, const std::string& what) { if (!check(ok, what)) ++failures; };

    pr::Manifest manifest;
    std::string error;
    const fs::path treasure = fs::absolute(argv[1]);
    expect(pr::loadManifest(treasure, manifest, error), "load treasure_hunt: " + error);

    // A full export: game files only, scripts, read-me with credits, licences.
    pr::ExportReport report;
    const auto out = temp / "out";
    expect(pr::exportProject(treasure, manifest, out, settings, report, error), "export: " + error);
    expect(contains(report.gameFiles, "project.json") && contains(report.gameFiles, manifest.startLevel),
           "manifest and start level exported");
    for (const auto& asset : manifest.assets) expect(contains(report.gameFiles, asset.path), "asset " + asset.path);
    for (const auto& file : report.gameFiles) expect(fs::is_regular_file(out / "game" / file), "copied " + file);
    expect(fs::is_regular_file(out / "fuhgame_player") && fs::is_regular_file(out / "start.sh") &&
           fs::is_regular_file(out / "start.bat"), "player and start scripts");
    expect(fs::is_regular_file(out / "licenses" / "licenses" / "Bullet.txt"), "licence tree copied");
    const auto readMe = read(out / "LIESMICH.txt");
    expect(readMe.find("Powered by FuhGameEngine by FuhMhanShu") != std::string::npos &&
           readMe.find("https://github.com/FuhMhanShu/FuhGameEngine") != std::string::npos &&
           readMe.find("PolyForm Noncommercial 1.0.0") != std::string::npos &&
           readMe.find(manifest.name) != std::string::npos, "read-me with name and credits");
    expect((fs::status(out / "start.sh").permissions() & fs::perms::owner_exec) != fs::perms::none, "start.sh runs");
    pr::Manifest copied;
    pr::LevelDocument level;
    expect(pr::loadManifest(out / "game", copied, error) && pr::loadStartLevel(out / "game", copied, level, error),
           "exported game loads: " + error);
    expect(report.bytes > 0, "byte count");

    // A VFX asset and its manifest reference survive the standalone export.
    // Malformed recipes are rejected by the same project loader in the copy.
    const auto effectProject = temp / "effect-project";
    fs::copy(treasure, effectProject, fs::copy_options::recursive);
    auto effectManifest = manifest;
    effectManifest.assets.push_back({"spark", "spark.vfx.json", {}, {}, {}});
    pr::EffectDefinition spark;
    spark.name = "Spark";
    pr::EffectLayer glow;
    glow.id = "glow";
    glow.kind = pr::EffectLayerKind::Light;
    spark.layers.push_back(glow);
    pr::EffectLayer smoke;
    smoke.id = "smoke";
    smoke.emitter.emplace();
    smoke.emitter->blend = pr::EffectBlend::Alpha;
    smoke.emitter->spawnBox = {.2, .1, .2};
    smoke.emitter->wind = {.5, 0, 0};
    spark.layers.push_back(smoke);
    expect(pr::saveManifest(effectProject, effectManifest, error) &&
           pr::saveEffectDefinition(effectProject, effectManifest, "spark", spark, error),
           "save a registered effect: " + error);
    pr::ExportReport effectsReport;
    const auto effectOutput = temp / "effects";
    expect(pr::exportProject(effectProject, effectManifest, effectOutput, settings, effectsReport, error),
           "export registered VFX: " + error);
    pr::Manifest effectCopy;
    pr::EffectDefinition sparkCopy;
    expect(contains(effectsReport.gameFiles, "spark.vfx.json") &&
           pr::loadManifest(effectOutput / "game", effectCopy, error) &&
           pr::loadEffectDefinition(effectOutput / "game", effectCopy, "spark", sparkCopy, error) &&
           sparkCopy == spark, "exported VFX roundtrip: " + error);
    write(effectProject / "spark.vfx.json", "{}");
    const auto brokenEffectOutput = temp / "broken-effect";
    expect(!pr::exportProject(effectProject, effectManifest, brokenEffectOutput, settings, effectsReport, error) &&
           error.find("spark.vfx.json") != std::string::npos && !fs::exists(brokenEffectOutput),
           "malformed VFX refused and cleaned");

    // QE-02D: the normal exporter preserves a saved quest asset and rejects
    // invalid graphs or native requirements without a selected linked host.
    const auto questProject = temp / "quest-project";
    fs::copy(treasure, questProject, fs::copy_options::recursive);
    auto questManifest = manifest;
    questManifest.game = "game.json";
    write(questProject / "game.json", R"({"formatVersion":1})");
    pr::Manifest questRegistered;
    expect(fuhgame::editor::QuestDraft::createTemplate(questProject, questManifest, {}, "export-quest", questRegistered, error) &&
           pr::saveManifest(questProject, questRegistered, error), "create registered quest: " + error);
    const auto questOutput = temp / "quest-export";
    pr::ExportReport questReport;
    expect(pr::exportProject(questProject, questRegistered, questOutput, settings, questReport, error) &&
           contains(questReport.gameFiles, "quests/export-quest.quest.json"), "export registered quest: " + error);
    pr::Manifest questCopy;
    pr::QuestCatalog questCatalog;
    expect(pr::loadManifest(questOutput / "game", questCopy, error) &&
           pr::loadQuestCatalog(questOutput / "game", questCopy, questCatalog, error) &&
           questCatalog.count("export-quest"), "exported quest loads: " + error);
    write(questProject / "quests/export-quest.quest.json", "{}");
    const auto brokenQuestOutput = temp / "broken-quest";
    expect(!pr::exportProject(questProject, questRegistered, brokenQuestOutput, settings, questReport, error) &&
           error.find("export-quest.quest.json") != std::string::npos && !fs::exists(brokenQuestOutput),
           "malformed quest refused and cleaned");
    write(questProject / "quests/export-quest.quest.json", R"({"formatVersion":1,"id":"export-quest","revision":1,
      "nodes":[{"id":"start","kind":"start"},{"id":"delay","kind":"wait-ticks","ticks":1,"extension":{"id":"native.demo.delay","version":1}},{"id":"end","kind":"complete"}],
      "edges":[{"id":"a","from":{"node":"start","port":"next"},"to":{"node":"delay","port":"in"}},
               {"id":"b","from":{"node":"delay","port":"next"},"to":{"node":"end","port":"in"}}]})");
    const auto missingNativeOutput = temp / "missing-native-quest";
    expect(!pr::exportProject(questProject, questRegistered, missingNativeOutput, settings, questReport, error) &&
           error.find("native.demo.delay") != std::string::npos && !fs::exists(missingNativeOutput),
           "unregistered native quest descriptor refused and cleaned");

    // Refusals: relative, not empty, inside the project, missing player or licences.
    pr::ExportReport ignored;
    expect(!pr::exportProject(treasure, manifest, "relative/out", settings, ignored, error), "relative refused");
    expect(!pr::exportProject(treasure, manifest, out, settings, ignored, error) &&
           error.find("new or empty") != std::string::npos, "non-empty refused");
    expect(!pr::exportProject(treasure, manifest, treasure / "export", settings, ignored, error) &&
           !fs::exists(treasure / "export"), "inside project refused");
    expect(!pr::exportProject(treasure, manifest, temp / "nope1", {tools / "missing", settings.licenses}, ignored, error) &&
           !fs::exists(temp / "nope1"), "missing player refused and cleaned");
    expect(!pr::exportProject(treasure, manifest, temp / "nope2", {settings.player, temp}, ignored, error) &&
           !fs::exists(temp / "nope2"), "missing licences refused and cleaned");

    // A missing asset file fails and leaves no half-written folder behind.
    const auto broken = temp / "broken";
    fs::copy(treasure, broken, fs::copy_options::recursive);
    pr::Manifest brokenManifest;
    expect(pr::loadManifest(broken, brokenManifest, error) && !brokenManifest.assets.empty(), "copy loads");
    fs::remove(broken / fs::u8path(brokenManifest.assets.front().path));
    expect(!pr::exportProject(broken, brokenManifest, temp / "nope3", settings, ignored, error) &&
           error.find("Missing project file") != std::string::npos && !fs::exists(temp / "nope3"), "missing asset refused");

    // Geo assets bring their sidecar (scale) and credit files along.
    pr::Manifest geo;
    const fs::path geoRoot = fs::absolute(argv[2]);
    expect(pr::loadManifest(geoRoot, geo, error), "load geo_demo: " + error);
    pr::ExportReport geoReport;
    expect(pr::exportProject(geoRoot, geo, temp / "geo", settings, geoReport, error), "geo export: " + error);
    expect(contains(geoReport.gameFiles, "assets/geo/plauen-mini.json") &&
           contains(geoReport.gameFiles, "assets/geo/README.md"), "sidecar and credits exported");

    // The editor tool: refused while unsaved, works after saving.
    fuhgame::editor::Session session;
    session.setExportSettings(settings);
    fuhglgraphics::io::Json result;
    const auto project = temp / "project";
    fs::copy(treasure, project, fs::copy_options::recursive);
    expect(session.open(project, error), "open: " + error);
    expect(session.console("project_export {\"folder\":\"" + (temp / "tool").generic_string() + "\"}", result, error),
           "tool export: " + error);
    expect(result.at("gameFiles").size() == report.gameFiles.size(), "tool reports files");
    expect(session.console("level_duplicate {\"id\":\"" + session.placements().front().id + "\"}", result, error) &&
           session.dirty(), "make the project dirty: " + error);
    expect(!session.console("project_export {\"folder\":\"" + (temp / "tool2").generic_string() + "\"}", result, error) &&
               error.find("Save the project first") != std::string::npos, "dirty refused");
    fuhgame::editor::Session bare;
    expect(bare.open(project, error) &&
           !bare.console("project_export {\"folder\":\"" + (temp / "tool3").generic_string() + "\"}", result, error),
           "no player configured refused");

    fs::remove_all(temp);
    if (failures) return 1;
    std::cout << "Project export: game files, scripts, credits, licences and refusals passed\n";
    return 0;
}

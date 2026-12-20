#include <fuhgame/project/effect_definition.hpp>
#include <fuhgame/runtime/effect_playback.hpp>

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>

using namespace fuhgame::project;
using fuhgame::runtime::EffectPlayback;
namespace fs = std::filesystem;

namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; \
} } while (0)

const char* recipe = R"({
    "formatVersion":1,"name":"Funkenschlag","duration":3,"layers":[
        {"id":"charge","kind":"particles","start":0,"end":1,"intensity":2,"size":0.5,"color":[1,0.3,0.1,1]},
        {"id":"light","kind":"light","start":0.5,"end":2},
        {"id":"trail","kind":"trail","start":1,"end":2,"asset":"image"},
        {"id":"wave","kind":"mesh","start":2,"end":3,"asset":"mesh"},
        {"id":"mark","kind":"decal","start":2,"end":3,"asset":"image"},
        {"id":"sound","kind":"sound","start":2,"end":2.5,"asset":"hit"}
    ]})";

struct TestDirectory {
    fs::path path;
    ~TestDirectory() {
        if (!path.empty()) { std::error_code ignored; fs::remove_all(path, ignored); }
    }
};

bool makeDirectory(TestDirectory& directory) {
    for (int attempt = 0; attempt < 100; ++attempt) {
        const auto candidate = fs::temp_directory_path() /
            ("fuhgame-effect-definition-test-" + std::to_string(attempt));
        std::error_code ec;
        if (fs::create_directory(candidate, ec)) { directory.path = candidate; return true; }
        if (ec && ec != std::errc::file_exists) return false;
    }
    return false;
}

void documentChecks() {
    EffectDefinition effect;
    std::string error, encoded;
    CHECK(decodeEffectDefinition(recipe, effect, error) && error.empty());
    CHECK(effect.name == "Funkenschlag" && effect.layers.size() == 6);
    if (effect.layers.size() != 6) return;
    CHECK(effect.layers[0].kind == EffectLayerKind::Particles);
    CHECK(effect.layers[0].color[1] == 0.3 && effect.layers[0].intensity == 2);
    CHECK(effect.layers[1].size == 1 && effect.layers[1].assetId.empty());
    CHECK(encodeEffectDefinition(effect, encoded, error));
    EffectDefinition again;
    std::string roundtrip;
    CHECK(decodeEffectDefinition(encoded, again, error) && again == effect);
    CHECK(encodeEffectDefinition(again, roundtrip, error) && roundtrip == encoded);

    const auto rejects = [&](const std::string& json) {
        CHECK(!decodeEffectDefinition(json, again, error) && !error.empty() && again == effect);
    };
    rejects("{");
    rejects(std::string(EffectDefinition::maxDocumentBytes + 1, ' '));
    rejects(R"({"formatVersion":2,"name":"X","duration":1,"layers":[]})");
    rejects(R"({"formatVersion":1,"name":"X","\u006eame":"Y","duration":1,"layers":[]})");
    rejects(R"({"formatVersion":1,"name":"X","duration":1,"layers":[],"unknown":true})");
    rejects(R"({"formatVersion":1,"name":"X","duration":1,"loop":1,"layers":[]})");
    rejects(R"({"formatVersion":1,"name":"X","duration":1,"layers":[{"id":"a","kind":"unknown","start":0,"end":1}]})");
    rejects(R"({"formatVersion":1,"name":"X","duration":1,"layers":[{"id":"a","kind":"light","start":0,"start":0,"end":1}]})");
    rejects(R"({"formatVersion":1,"name":"X","duration":1,"layers":[{"id":"a","kind":"light","start":0,"end":1,"extra":1}]})");
    rejects(R"({"formatVersion":1,"name":"X","duration":1,"layers":[{"id":"a","kind":"particles","start":0,"end":1,"color":[1,0,1]}]})");
    rejects(R"({"formatVersion":1,"name":"X","duration":1,"layers":[{"id":"a","kind":"particles","start":0,"end":1,"asset":""}]})");
    const auto rejectsValue = [&](auto change) {
        auto invalid = effect;
        change(invalid);
        std::string preserved = encoded;
        CHECK(!encodeEffectDefinition(invalid, preserved, error) && preserved == encoded && !error.empty());
    };
    rejectsValue([](auto& e) { e.duration = std::numeric_limits<double>::infinity(); });
    rejectsValue([](auto& e) { e.duration = 0.0; });
    rejectsValue([](auto& e) { e.name = " "; });
    rejectsValue([](auto& e) { e.layers[0].id = e.layers[1].id; });
    rejectsValue([](auto& e) { e.layers[0].start = -1; });
    rejectsValue([](auto& e) { e.layers[0].end = e.duration + 1; });
    rejectsValue([](auto& e) { e.layers[0].end = 0; });
    rejectsValue([](auto& e) { e.layers[0].size = std::numeric_limits<double>::quiet_NaN(); });
    rejectsValue([](auto& e) { e.layers[0].color[3] = 2; });
    rejectsValue([](auto& e) { e.layers[0].intensity = -1; });
    rejectsValue([](auto& e) { e.layers[0].kind = static_cast<EffectLayerKind>(-1); });
    rejectsValue([](auto& e) { e.layers[1].assetId = "image"; });
    rejectsValue([](auto& e) { e.layers[3].assetId.clear(); });
    rejectsValue([](auto& e) { e.layers[2].assetId = "../relative/path"; });
    rejectsValue([](auto& e) { e.layers.resize(EffectDefinition::maxLayers + 1); });
}

void projectChecks() {
    TestDirectory directory;
    CHECK(makeDirectory(directory));
    if (directory.path.empty()) return;
    const auto& root = directory.path;
    std::string error;
    Manifest manifest;
    manifest.projectId = "vfx-test"; manifest.name = "Effects"; manifest.engineVersion = "0.1";
    manifest.assets = {{"fire", "fire.vfx.json", {}, {}, {}},
                       {"image", "spark.png", {}, {}, {}},
                       {"mesh", "wave.glb", {}, {}, {}},
                       {"hit", "hit.wav", {}, {}, {}}};
    // Assets are references at this stage: the renderer/decoder does not run.
    for (const char* file : {"spark.png", "wave.glb", "hit.wav"}) std::ofstream(root / file) << "fixture";
    CHECK(assetCategory(manifest.assets[0]) == "effekte");
    CHECK(isEffectPath("FIRE.VFX.JSON") && !isEffectPath("vfx.json") && !isEffectPath("fire.vfx.json.bak"));
    EffectDefinition effect, loaded;
    CHECK(decodeEffectDefinition(recipe, effect, error));
    CHECK(saveEffectDefinition(root, manifest, "fire", effect, error));
    CHECK(loadEffectDefinition(root, manifest, "fire", loaded, error) && loaded == effect);
    CHECK(validateEffectAssets(root, manifest, error));
    auto otherProject = manifest;
    otherProject.projectId = "other-project";
    CHECK(loadEffectDefinition(root, otherProject, "fire", loaded, error) && loaded == effect);
    auto invalid = effect;
    invalid.layers[2].assetId = "missing";
    CHECK(!saveEffectDefinition(root, manifest, "fire", invalid, error) && error.find("missing") != std::string::npos);
    CHECK(loadEffectDefinition(root, manifest, "fire", loaded, error) && loaded == effect);
    invalid = effect;
    invalid.layers[5].assetId = "image";
    CHECK(!saveEffectDefinition(root, manifest, "fire", invalid, error));
    invalid = effect;
    invalid.layers[2].assetId = "fire";
    CHECK(!saveEffectDefinition(root, manifest, "fire", invalid, error));
    CHECK(!loadEffectDefinition(root, manifest, "image", loaded, error) && loaded == effect);
    auto conflicting = manifest;
    conflicting.startLevel = "FIRE.VFX.JSON";
    CHECK(!saveEffectDefinition(root, conflicting, "fire", effect, error));
    fs::remove(root / "spark.png");
    CHECK(!validateEffectAssets(root, manifest, error));
    CHECK(!loadEffectDefinition(root, manifest, "fire", loaded, error) && loaded == effect);
    std::ofstream(root / "spark.png") << "restored";
    CHECK(validateEffectAssets(root, manifest, error));

    // Verify that the requested file's own schema is checked, not just existence.
    std::ofstream(root / "fire.vfx.json") << "{}";
    CHECK(!validateEffectAssets(root, manifest, error));
    CHECK(loaded == effect);
}

void playbackChecks() {
    EffectDefinition effect;
    std::string error;
    CHECK(decodeEffectDefinition(recipe, effect, error));
    EffectPlayback playback;
    CHECK(!playback.playing() && !playback.layerActive(0));
    CHECK(playback.start(effect, error) && playback.playing() && playback.layerActive(0));
    CHECK(!playback.layerActive(1) && !playback.layerActive(100));
    CHECK(playback.advance(0.5) && playback.layerActive(0) && playback.layerActive(1));
    CHECK(playback.advance(0.5) && !playback.layerActive(0) && playback.layerActive(2));
    CHECK(playback.advance(1.0) && playback.layerActive(3) && playback.layerActive(4) && playback.layerActive(5));
    CHECK(!playback.advance(-1) && !playback.advance(std::numeric_limits<double>::infinity()) && playback.elapsed() == 2);
    auto invalid = effect;
    invalid.duration = 0;
    CHECK(!playback.start(invalid, error) && playback.playing() && playback.elapsed() == 2);
    CHECK(playback.advance(1.0) && !playback.playing() && playback.elapsed() == 3 && !playback.layerActive(3));
    CHECK(playback.advance(1.0) && playback.elapsed() == 3);

    effect.loop = true;
    CHECK(playback.start(effect, error));
    CHECK(playback.advance(6.5) && playback.elapsed() == 0.5 && playback.layerActive(0));
    CHECK(playback.advance(2.5) && playback.elapsed() == 0 && playback.layerActive(0) && !playback.layerActive(1));
    CHECK(playback.advance(std::numeric_limits<double>::max()) && std::isfinite(playback.elapsed()));
    CHECK(playback.elapsed() >= 0 && playback.elapsed() < effect.duration);
    playback.stop();
    CHECK(!playback.playing() && playback.elapsed() == 0 && !playback.layerActive(0));
    CHECK(playback.advance(20) && playback.elapsed() == 0);
}
} // namespace

int main() {
    documentChecks();
    projectChecks();
    playbackChecks();
    if (failures) std::fprintf(stderr, "%d checks failed\n", failures);
    else std::puts("VFX definition, manifest assets and timeline checks passed");
    return failures ? 1 : 0;
}

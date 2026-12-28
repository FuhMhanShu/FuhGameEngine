// AUD-7: import settings of sound assets (manifest, loading, editor tool) and hot reload of changed files.
#include <fuhgame/audio/device.hpp>
#include <fuhgame/audio/sound.hpp>
#include <fuhgame/editor/session.hpp>
#include <fuhgame/project/manifest.hpp>
#include <fuhgame/runtime/play_audio.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

using namespace fuhgame;
namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);          \
            ++failures;                                                                   \
        }                                                                                 \
    } while (0)

static float peakOf(const audio::Sound& s) {
    float p = 0;
    for (float v : s.samples) p = std::max(p, std::fabs(v));
    return p;
}
static float peakOf(const audio::StoredSound& s) { return s.scale; } // the loudest sample

static void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

/// A rewrite inside the same file-time tick would not be noticed; push the time forward like a later save.
static void touchLater(const fs::path& path, int seconds) {
    std::error_code ec;
    fs::last_write_time(path, fs::last_write_time(path, ec) + std::chrono::seconds(seconds), ec);
}

static void testManifest() {
    project::Manifest manifest;
    manifest.projectId = "sound-import";
    manifest.name = "Sound import";
    manifest.engineVersion = "0.1.0";
    manifest.assets = {{"hum", "sounds/hum.sound.json", "", {}, project::SoundImport{-6.0, true, false}},
                       {"crate", "prefabs/crate.json"}};
    std::string json, error;
    CHECK(project::encodeManifest(manifest, json, error));
    CHECK(json.find("\"gainDb\"") != std::string::npos && json.find("\"normalize\"") != std::string::npos);
    project::Manifest loaded;
    CHECK(project::decodeManifest(json, loaded, error));
    CHECK(loaded.assets.size() == 2 && loaded.assets[0].sound && *loaded.assets[0].sound == *manifest.assets[0].sound);
    CHECK(!loaded.assets[1].sound);
    std::string again;
    CHECK(project::encodeManifest(loaded, again, error) && again == json); // stable

    // Refused: settings on a prefab, a gain out of range.
    auto bad = manifest;
    bad.assets[1].sound = project::SoundImport{};
    CHECK(!project::encodeManifest(bad, json, error));
    bad = manifest;
    bad.assets[0].sound = project::SoundImport{30.0, false, false};
    CHECK(!project::encodeManifest(bad, json, error));
    bad.assets[0].sound = project::SoundImport{-25.0, false, false};
    CHECK(!project::encodeManifest(bad, json, error));

    // The same checks on load (hand-written files).
    auto withSound = [&](const std::string& sound, const std::string& path = "sounds/hum.wav", int version = 2) {
        const std::string text = std::string("{\"formatVersion\":") + std::to_string(version) +
            ",\"projectId\":\"p\",\"name\":\"n\",\"engineVersion\":\"0.1.0\",\"startLevel\":null,\"modules\":[],\"assets\":"
            "[{\"id\":\"hum\",\"path\":\"" + path + "\",\"sound\":" + sound + "}]}";
        project::Manifest parsed;
        std::string e;
        return project::decodeManifest(text, parsed, e);
    };
    CHECK(withSound(R"({"gainDb":3,"normalize":true,"mono":true})"));
    CHECK(withSound(R"({"mono":true})"));                                  // omitted members keep their defaults
    CHECK(!withSound(R"({"gainDb":99})"));                                 // out of range
    CHECK(!withSound(R"({"gainDb":"loud"})"));                             // wrong type
    CHECK(!withSound(R"({"normalise":true})"));                            // unknown member
    CHECK(!withSound(R"(3)"));                                             // not an object
    CHECK(!withSound(R"({"mono":true})", "prefabs/crate.json"));           // not a sound file
    CHECK(!withSound(R"({"mono":true})", "sounds/hum.wav", 1));            // v1 projects have no import settings
    CHECK(project::isSoundPath("A/B.WAV") && project::isSoundPath("x.sound.json") && project::isSoundPath("y.ogg"));
    CHECK(!project::isSoundPath("prefabs/x.json") && !project::isSoundPath("x.png"));
}

static void testApply() {
    auto make = [] {
        audio::Sound s;
        s.channels = 2;
        s.sampleRate = 22050;
        s.samples = {0.2f, 0.4f, -0.1f, -0.3f, 0.0f, 0.1f}; // 3 frames
        return s;
    };
    // Defaults change nothing.
    auto same = make();
    runtime::applySoundImport(same, project::SoundImport{});
    CHECK(same.samples == make().samples && same.channels == 2);
    // Mono: the average of the channels.
    auto mono = make();
    runtime::applySoundImport(mono, project::SoundImport{0.0, false, true});
    CHECK(mono.channels == 1 && mono.samples.size() == 3);
    CHECK(std::fabs(mono.samples[0] - 0.3f) < 1e-6f && std::fabs(mono.samples[1] + 0.2f) < 1e-6f &&
          std::fabs(mono.samples[2] - 0.05f) < 1e-6f);
    // Normalize: the peak becomes 0.9, signs and ratios stay.
    auto loud = make();
    runtime::applySoundImport(loud, project::SoundImport{0.0, true, false});
    CHECK(std::fabs(peakOf(loud) - 0.9f) < 1e-5f && loud.samples[1] > 0 && loud.samples[2] < 0);
    CHECK(std::fabs(loud.samples[0] / loud.samples[1] - 0.5f) < 1e-5f);
    // Gain: +6 dB is about twice, -6 dB about half; the result is clamped to -1..1.
    auto up = make();
    runtime::applySoundImport(up, project::SoundImport{6.0, false, false});
    CHECK(std::fabs(up.samples[1] / 0.4f - 1.9953f) < 1e-3f);
    auto down = make();
    runtime::applySoundImport(down, project::SoundImport{-6.0, false, false});
    CHECK(std::fabs(down.samples[1] / 0.4f - 0.5012f) < 1e-3f);
    auto clipped = make();
    runtime::applySoundImport(clipped, project::SoundImport{12.0, true, false}); // 0.9 * 3.98 > 1
    CHECK(peakOf(clipped) == 1.0f);
    // Order: mono first, then normalize, then the gain.
    auto all = make();
    runtime::applySoundImport(all, project::SoundImport{-6.0, true, true});
    CHECK(all.channels == 1 && std::fabs(peakOf(all) - 0.9f * 0.5012f) < 1e-3f);
    // Silence stays silence (no division by zero), an empty sound is left alone.
    audio::Sound silent;
    silent.channels = 1;
    silent.samples.assign(8, 0.0f);
    runtime::applySoundImport(silent, project::SoundImport{6.0, true, true});
    CHECK(peakOf(silent) == 0.0f);
    audio::Sound empty;
    runtime::applySoundImport(empty, project::SoundImport{6.0, true, true});
    CHECK(empty.samples.empty());
}

static void testEngineReplace() {
    audio::NullDevice device;
    auto engine = std::make_unique<audio::AudioEngine>(); // ~650 KB: keep it off the stack
    CHECK(engine->start(&device, 44100, 2));
    audio::Sound half;
    half.sampleRate = 44100;
    half.channels = 1;
    half.samples.assign(1000, 0.5f);
    const auto id = engine->addSound(std::move(half));
    audio::PlaySettings loop;
    loop.loop = true;
    const auto handle = engine->play(id, loop);
    engine->update(0.01f);
    std::vector<float> block(256 * 2);
    engine->renderBlock(block.data(), 256, 2);
    const float before = engine->outputPeak();
    CHECK(before > 0.2f);

    audio::Sound quiet;
    quiet.sampleRate = 22050; // another rate and another length: the voice adapts
    quiet.channels = 2;
    quiet.samples.assign(600, 0.1f);
    CHECK(engine->replaceSound(id, std::move(quiet)));
    CHECK(engine->sound(id)->samples.size() == 600 && engine->sound(id)->channels == 2);
    engine->renderBlock(block.data(), 256, 2);
    CHECK(engine->outputPeak() < 0.5f * before && engine->outputPeak() > 0.01f);
    engine->update(0.01f);
    CHECK(engine->isPlaying(handle)); // the loop carried on through the swap

    // A one-shot that is now past the end of a shorter sound finishes instead of reading beyond it.
    audio::Sound longer;
    longer.sampleRate = 44100;
    longer.channels = 1;
    longer.samples.assign(4000, 0.5f);
    const auto shotId = engine->addSound(std::move(longer));
    const auto shot = engine->play(shotId);
    engine->update(0.01f);
    for (int i = 0; i < 4; ++i) engine->renderBlock(block.data(), 256, 2); // 1024 frames in
    audio::Sound tiny;
    tiny.sampleRate = 44100;
    tiny.channels = 1;
    tiny.samples.assign(100, 0.5f);
    CHECK(engine->replaceSound(shotId, std::move(tiny)));
    engine->renderBlock(block.data(), 256, 2);
    engine->update(0.01f);
    CHECK(!engine->isPlaying(shot));

    // Refused: unknown id, empty sound, no channels.
    CHECK(!engine->replaceSound(0, audio::Sound{}) && !engine->replaceSound(99, audio::Sound{}));
    audio::Sound nothing;
    CHECK(!engine->replaceSound(id, nothing));
    audio::Sound noChannels;
    noChannels.channels = 0;
    noChannels.samples.assign(10, 0.1f);
    CHECK(!engine->replaceSound(id, noChannels));
    CHECK(engine->sound(id)->samples.size() == 600); // untouched by the refusals
}

static std::string tone(double seconds, double frequency) {
    return std::string("{\"type\":\"tone\",\"seconds\":") + std::to_string(seconds) + ",\"frequency\":" +
           std::to_string(frequency) + ",\"seed\":1}";
}

static void testHotReload(const fs::path& scratch) {
    const auto root = scratch / "reload";
    fs::create_directories(root);
    write(root / "sounds/hum.sound.json", tone(0.5, 440));
    project::Manifest manifest;
    manifest.projectId = "reload";
    manifest.name = "Reload";
    manifest.engineVersion = "0.1.0";
    manifest.assets = {{"hum", "sounds/hum.sound.json", "", {}, project::SoundImport{-6.0, false, false}}};
    project::PlacedAudioSource placed;
    placed.placement = "radio";
    placed.entity = "e";
    placed.source.sound = "hum";
    placed.source.loop = true;

    audio::NullDevice device;
    runtime::PlayAudio audio;
    std::string error;
    CHECK(audio.build(root, manifest, {placed}, &device, error) && audio.active());
    CHECK(audio.watchedFiles() == 1 && audio.reloadChanged() == 0 && audio.reloadCount() == 0);
    const auto* sound = audio.engine()->sound(1);
    CHECK(sound && std::fabs(sound->durationSeconds() - 0.5f) < 0.01f);
    const float quietPeak = peakOf(*sound);
    CHECK(quietPeak > 0.1f && quietPeak < 0.6f); // -6 dB of the generator's peak

    // The file changes: the running engine gets the new sound (and the import settings still apply).
    write(root / "sounds/hum.sound.json", tone(1.0, 220));
    touchLater(root / "sounds/hum.sound.json", 10);
    CHECK(audio.reloadChanged() == 1 && audio.reloadCount() == 1 && audio.lastReloadError().empty());
    sound = audio.engine()->sound(1);
    CHECK(std::fabs(sound->durationSeconds() - 1.0f) < 0.01f);
    CHECK(std::fabs(peakOf(*sound) - quietPeak) < 0.05f);
    CHECK(audio.reloadChanged() == 0); // nothing new

    // A broken file keeps the old sound, reports once, and waits for the next change.
    write(root / "sounds/hum.sound.json", "{ this is not json");
    touchLater(root / "sounds/hum.sound.json", 20);
    CHECK(audio.reloadChanged() == 0 && !audio.lastReloadError().empty());
    CHECK(std::fabs(audio.engine()->sound(1)->durationSeconds() - 1.0f) < 0.01f);
    const auto reported = audio.lastReloadError();
    CHECK(audio.reloadChanged() == 0 && audio.lastReloadError() == reported && audio.reloadCount() == 1);
    write(root / "sounds/hum.sound.json", tone(0.25, 330));
    touchLater(root / "sounds/hum.sound.json", 30);
    CHECK(audio.reloadChanged() == 1 && audio.lastReloadError().empty() && audio.reloadCount() == 2);
    CHECK(std::fabs(audio.engine()->sound(1)->durationSeconds() - 0.25f) < 0.01f);

    // A file that vanishes for a moment (an editor saving in two steps) is not an error.
    fs::remove(root / "sounds/hum.sound.json");
    CHECK(audio.reloadChanged() == 0 && audio.lastReloadError().empty());
    write(root / "sounds/hum.sound.json", tone(0.5, 440));
    touchLater(root / "sounds/hum.sound.json", 40);
    CHECK(audio.reloadChanged() == 1);

    // `update` does it by itself: after half a second of play the change is picked up.
    write(root / "sounds/hum.sound.json", tone(0.75, 550));
    touchLater(root / "sounds/hum.sound.json", 50);
    fuhglgraphics::procedural::GeneratedWorld terrain;
    physics::CollisionWorld world(terrain);
    runtime::PlayObjects objects;
    for (int i = 0; i < 8; ++i) audio.update(objects, world, {0, 0, 0}, {0, 0, -1}, 0.1f);
    CHECK(audio.reloadCount() == 4 && std::fabs(audio.engine()->sound(1)->durationSeconds() - 0.75f) < 0.01f);
    audio.stop();
    CHECK(audio.watchedFiles() == 0 && audio.reloadCount() == 0 && audio.reloadChanged() == 0);
}

static void testEditorTool(const fs::path& scratch, const fs::path& example) {
    const auto root = scratch / "editor";
    fs::create_directories(root);
    fs::copy(example, root, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    write(root / "sounds/hum.sound.json", tone(0.5, 440));
    project::Manifest manifest;
    std::string error;
    CHECK(project::loadManifest(root, manifest, error));
    manifest.assets.push_back({"hum", "sounds/hum.sound.json"});
    CHECK(project::saveManifest(root, manifest, error));

    editor::Session session;
    fuhglgraphics::io::Json response;
    CHECK(session.open(root, error));
    auto asset = [&]() -> const project::AssetReference& {
        for (const auto& a : session.manifest().assets)
            if (a.id == "hum") return a;
        static const project::AssetReference none;
        return none;
    };
    CHECK(!asset().sound);
    CHECK(session.console(R"(asset_set_sound {"id":"hum","gainDb":-6})", response, error) && asset().sound &&
          asset().sound->gainDb == -6.0 && !asset().sound->normalize);
    CHECK(response.at("sound").at("gainDb").number == -6.0);
    CHECK(session.console(R"(asset_set_sound {"id":"hum","normalize":true})", response, error) &&
          asset().sound->gainDb == -6.0 && asset().sound->normalize); // merged with the earlier gain
    CHECK(session.console(R"(asset_info {"id":"hum"})", response, error) && response.at("sound").at("normalize").asBool(false));
    CHECK(session.console("command_undo", response, error) && asset().sound && !asset().sound->normalize);
    CHECK(session.console("command_redo", response, error) && asset().sound->normalize);

    // Refused: unknown asset, a prefab, bad values, unknown fields, nothing to set.
    CHECK(!session.console(R"(asset_set_sound {"id":"nope","mono":true})", response, error));
    CHECK(!session.console(R"(asset_set_sound {"id":"hum","gainDb":40})", response, error));
    CHECK(!session.console(R"(asset_set_sound {"id":"hum","gainDb":"loud"})", response, error));
    CHECK(!session.console(R"(asset_set_sound {"id":"hum","mono":"yes"})", response, error));
    CHECK(!session.console(R"(asset_set_sound {"id":"hum","volume":1})", response, error));
    CHECK(!session.console(R"(asset_set_sound {"id":"hum"})", response, error));
    std::string prefab;
    for (const auto& a : session.manifest().assets)
        if (!project::isSoundPath(a.path)) { prefab = a.id; break; }
    CHECK(!prefab.empty() && !session.console(R"(asset_set_sound {"id":")" + prefab + R"(","mono":true})", response, error));

    // Saved with the manifest, back to the defaults removes them again.
    CHECK(session.console("project_save", response, error));
    editor::Session reopened;
    CHECK(reopened.open(root, error));
    bool found = false;
    for (const auto& a : reopened.manifest().assets)
        if (a.id == "hum") found = a.sound && a.sound->gainDb == -6.0 && a.sound->normalize;
    CHECK(found);
    CHECK(session.console(R"(asset_set_sound {"id":"hum","gainDb":0,"normalize":false})", response, error) && !asset().sound);
    CHECK(session.console("project_save", response, error));
    std::ifstream in(root / "project.json");
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(text.find("\"sound\"") == std::string::npos);
}

int main(int argc, char** argv) {
    if (argc != 2) { std::fprintf(stderr, "usage: sound_import_test <examples/editor_demo>\n"); return 1; }
    fs::path scratch;
    for (int i = 0; i < 100; ++i) {
        auto candidate = fs::temp_directory_path() / ("fuhgame-sound-import-" + std::to_string(i));
        if (fs::create_directory(candidate)) { scratch = candidate; break; }
    }
    if (scratch.empty()) return 1;
    testManifest();
    testApply();
    testEngineReplace();
    testHotReload(scratch);
    testEditorTool(scratch, argv[1]);
    std::error_code ec;
    fs::remove_all(scratch, ec);
    if (failures == 0) std::printf("All sound import tests passed.\n");
    return failures == 0 ? 0 : 1;
}

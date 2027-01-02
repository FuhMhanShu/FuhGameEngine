// Sound layers of an effect, and pictures and models read straight from a
// project. Without a graphics context; the sound goes to a silent device.
#include <fuhgame/editor/session.hpp>
#include <fuhgame/project/effect_assets.hpp>
#include <fuhgame/runtime/effect_sounds.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>

using namespace fuhgame;
using fuhglgraphics::io::Json;
namespace fs = std::filesystem;
namespace pr = fuhgame::project;
namespace rt = fuhgame::runtime;

namespace {
int failures = 0;
std::string error;
#define CHECK(condition) do { if (!(condition)) { ++failures; std::cerr << __LINE__ << ": " << #condition << " (" << error << ")\n"; } } while (false)

void write(const fs::path& path, const std::string& text) { fs::create_directories(path.parent_path()); std::ofstream(path, std::ios::binary) << text; }
std::string layered(const std::string& layer, bool loop, double duration = 1) {
    return R"({"formatVersion":1,"name":"Test","duration":)" + std::to_string(duration) + R"(,"loop":)" + (loop ? "true" : "false") + R"(,"layers":[)" + layer + "]}";
}
/// Loudest output sample of the next `seconds`.
float peak(audio::AudioEngine& engine, double seconds) {
    std::vector<float> block(2 * 735);
    float loudest = 0.f;
    for (int i = 0; i < int(seconds * 60); ++i) {
        engine.update(1.f / 60.f);
        engine.renderBlock(block.data(), 735, 2);
        for (const float v : block) loudest = std::max(loudest, std::abs(v));
    }
    return loudest;
}
struct Counter : rt::EffectEventSink {
    int events = 0, ticks = 0;
    void onEffectLayer(rt::EffectTransition, const rt::EffectLayerView&) noexcept override { ++events; }
    void onEffectAdvance(const rt::EffectPool&, double) noexcept override { ++ticks; }
};
} // namespace

int main(int argc, char** argv) {
    const fs::path forge = argc > 1 ? argv[1] : "examples/forge";
    // The recipe: strict, and the same after a round trip.
    pr::EffectDefinition effect, again;
    std::string text;
    const std::string hum = R"({"id":"hum","kind":"sound","start":0,"end":1,"asset":"tone","intensity":2,"size":5,"sound":{"pitch":1.5,"loop":true}})";
    CHECK(pr::decodeEffectDefinition(layered(hum, true), effect, error) && effect.layers[0].sound.loop && effect.layers[0].sound.pitch == 1.5);
    CHECK(pr::encodeEffectDefinition(effect, text, error) && pr::decodeEffectDefinition(text, again, error) && again == effect);
    for (const char* wrong : {R"({"id":"a","kind":"light","start":0,"end":1,"sound":{"loop":true}})", R"({"id":"a","kind":"sound","start":0,"end":1,"asset":"tone","sound":{"pitch":3}})",
                              R"({"id":"a","kind":"sound","start":0,"end":1,"asset":"tone","sound":{"loop":1}})", R"({"id":"a","kind":"sound","start":0,"end":1,"asset":"tone","sound":{"echo":1}})"})
        CHECK(!pr::decodeEffectDefinition(layered(wrong, false), again, error) && again == effect);

    const auto root = fs::temp_directory_path() / ("fuhgame-effect-sounds-" + std::to_string(std::random_device{}()));
    fs::copy(forge, root, fs::copy_options::recursive);
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ignored; fs::remove_all(path, ignored); } } cleanup{root};
    write(root / "assets/tone.sound.json", R"({"type":"tone","seconds":0.4,"frequency":440})");
    write(root / "assets/broken.ogg", "not a sound");
    write(root / "assets/broken.png", "not a picture");
    pr::Manifest manifest;
    CHECK(pr::loadManifest(root, manifest, error));
    manifest.assets.push_back({"tone", "assets/tone.sound.json", {}, {}, {}});
    manifest.assets.push_back({"bad-sound", "assets/broken.ogg", {}, {}, {}});
    manifest.assets.push_back({"bad-picture", "assets/broken.png", {}, {}, {}});

    audio::NullDevice device;
    rt::WorldAudioSetup setup;
    setup.sounds = {"tone", "bad-sound"};
    rt::PlayAudio audio;
    CHECK(audio.build(root, manifest, {}, &device, error, setup) && audio.active() && audio.notes().size() == 1); // a broken file is named, the rest plays
    CHECK(!audio.play("bad-sound", {}).valid() && !audio.play("nobody", {}).valid());

    Counter next;
    rt::EffectSounds sounds;
    sounds.setNext(&next);
    sounds.setAudio(&audio);
    rt::EffectPool pool;
    CHECK(pool.setSink(&sounds) && pool.registerRecipe("hum", effect, error));
    rt::EffectHandle handle;
    auto& engine = *audio.engine();
    const auto run = [&](double seconds) { float loud = 0.f; for (int i = 0; i < int(seconds * 60 + .5); ++i) { pool.advance(1.0 / 60); loud = std::max(loud, peak(engine, 1.0 / 60)); } return loud; };
    CHECK(pool.start("hum", {2, 0, 0}, handle, error) && sounds.playing() == 1 && next.events == 1);
    CHECK(run(0.5) > 0.05f);
    CHECK(run(3.0) > 0.05f && sounds.started() == 1 && sounds.playing() == 1); // four rounds, one sound without a gap
    CHECK(pool.move(handle, {5000, 0, 0}) && run(0.1) >= 0.f && run(0.2) < 0.001f); // out of reach
    CHECK(pool.move(handle, {2, 0, 0}) && run(0.2) > 0.05f);
    CHECK(pool.stop(handle));
    run(0.2);
    CHECK(sounds.playing() == 0 && engine.voiceCount() == 0 && next.ticks > 100);

    // Once: as long as the recording, and cut off where the layer ends.
    CHECK(pr::decodeEffectDefinition(layered(R"({"id":"beep","kind":"sound","start":0.2,"end":0.3,"asset":"tone"})", false), effect, error) && pool.registerRecipe("beep", effect, error));
    CHECK(pool.start("beep", {}, handle, error) && sounds.playing() == 0 && run(0.15) < 0.001f);
    CHECK(run(0.1) > 0.05f && sounds.playing() == 1);
    run(0.3);
    CHECK(sounds.playing() == 0 && run(0.2) < 0.001f);
    sounds.setMuted(true);
    CHECK(pool.start("beep", {}, handle, error) && run(0.3) < 0.001f && sounds.playing() == 0);
    sounds.setMuted(false);
    // Never more voices than allowed, and nothing is left when the audio goes.
    CHECK(pool.registerRecipe("hum", again, error));
    pool.clear();
    for (std::size_t i = 0; i < 40; ++i) CHECK(pool.start("hum", {}, handle, error));
    CHECK(sounds.playing() == rt::EffectSounds::maxVoices);
    sounds.setAudio(nullptr);
    CHECK(sounds.playing() == 0);
    pool.clear();

    // Pictures and models straight from the project: what is broken is left out and named.
    CHECK(pool.loadCatalog(root, manifest, error) && pool.recipeCount() == 2 && pool.notes().empty());
    CHECK(pool.start("sparks", {}, handle, error));
    int pictures = 0;
    pool.forEachActiveLayer([&](const rt::EffectLayerView& view) { if (view.spriteAssetLease && view.spriteAssetLease->texture && view.spriteAssetLease->texture->width == 64) ++pictures; });
    CHECK(pictures == 1);
    pool.clear();
    CHECK(pool.loadCatalog(root, manifest, error, false) && pool.start("sparks", {}, handle, error));
    pool.forEachActiveLayer([&](const rt::EffectLayerView& view) { if (view.importedAsset) ++pictures; });
    CHECK(pictures == 1);
    pool.clear();
    pr::ImportedEffectAssets assets;
    std::vector<std::string> notes;
    CHECK(pr::decodeEffectDefinition(layered(R"({"id":"p","kind":"particles","start":0,"end":1,"asset":"bad-picture"},{"id":"q","kind":"particles","start":0,"end":1,"asset":"star"},{"id":"r","kind":"particles","start":0,"end":1,"asset":"bad-picture"})", false), effect, error));
    CHECK(pr::loadSourceEffectAssets(root, manifest, effect, assets, notes, error) && assets.size() == 1 && assets.count("star") && notes.size() == 1);
    CHECK(pr::effectSoundAssets(root, manifest) == std::vector<std::string>{"clang"});
    // A .gltf must not reach outside the project.
    write(root / "assets/escape.gltf", R"({"asset":{"version":"2.0"},"buffers":[{"uri":"../../secret.bin","byteLength":4}]})");
    CHECK(!pr::checkSourceEffectAsset(root, {"escape", "assets/escape.gltf", {}, {}, {}}, pr::EffectLayerKind::Mesh, error));

    // The same in the editor: bring files in, use them, hear them, keep an unsaved draft.
    editor::Session session;
    Json reply;
    const auto call = [&](const std::string& line) { return session.console(line, reply, error); };
    CHECK(session.open(root, error));
    session.effectPreview().setAudioDevice(&device);
    CHECK(call(R"(effect_open {"asset":"swing"})") && call(R"(effect_set_timeline {"duration":2,"loop":false})") && session.dirty());
    const auto outside = fs::temp_directory_path() / (root.filename().string() + "-out");
    Cleanup cleanOutside{outside};
    fs::create_directories(outside);
    fs::copy_file(root / "assets/effects/star.png", outside / "Mein Stern.png");
    CHECK(session.importEffectFile(outside / "Mein Stern.png", reply, error) && reply.at("added").boolean && reply.at("path").str == "assets/effects/mein-stern.png");
    CHECK(session.importEffectFile(outside / "Mein Stern.png", reply, error) && !reply.at("added").boolean); // the same file again
    write(outside / "broken.png", "nothing");
    write(outside / "notes.txt", "nothing");
    CHECK(!session.importEffectFile(outside / "broken.png", reply, error) && !fs::exists(root / "assets/effects/broken.png"));
    CHECK(!session.importEffectFile(outside / "notes.txt", reply, error));
    CHECK(call(R"(effect_asset_import {"path":"assets/tone.sound.json","id":"tone"})") && !call(R"(effect_asset_import {"path":"assets/broken.ogg"})") && !call(R"(effect_asset_import {"path":"../x.png"})"));
    CHECK(call(R"(effect_add_layer {"id":"hum","kind":"sound","asset":"tone"})") && !call(R"(effect_add_layer {"id":"no","kind":"sound","asset":"star"})") && !call(R"(effect_add_layer {"id":"no","kind":"mesh"})"));
    CHECK(call(R"(effect_patch_layer {"layer":"hum","changes":{"sound":{"loop":true}}})") && call(R"(effect_patch_layer {"layer":"hum","changes":{"sound":{"pitch":1.2}}})"));
    CHECK(session.effectPreview().open() == false && call("effect_preview_start") && reply.at("sounds").number == 1 && reply.at("notes").arr.empty());
    CHECK(call(R"(effect_preview_pause {"paused":true})") && reply.at("sounds").number == 0);
    CHECK(call(R"(effect_preview_seek {"seconds":1})") && session.effectPreview().update(1.0 / 60) && reply.at("sounds").number == 0);
    CHECK(call("effect_save") && !session.dirty());
    pr::Manifest stored;
    CHECK(pr::loadManifest(root, stored, error) && pr::loadEffectDefinition(root, stored, "swing", effect, error) && effect.layers.back().sound.loop && effect.layers.back().sound.pitch == 1.2);
    CHECK(call("command_undo") && call("command_redo"));
    if (!failures) std::cout << "Effect sounds and source assets passed\n";
    return failures ? 1 : 0;
}

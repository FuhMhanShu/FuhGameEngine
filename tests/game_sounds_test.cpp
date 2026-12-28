// The audio document, the cues GameSounds finds by watching a level, music and real output.
#include <fuhgame/runtime/game_sounds.hpp>
#include <fuhgame/audio/sound_generator.hpp>
#include <fuhgame/runtime/play_audio.hpp>
#include <fuhgame/runtime/play_menu.hpp>
#include <fuhgame/runtime/save_game.hpp>
#include <fuhgame/runtime/spawn.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <thread>

using namespace fuhgame;
namespace fs = std::filesystem;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static void writeWav(const fs::path& path, float hertz) {
    std::ofstream file(path, std::ios::binary);
    const auto put = [&](unsigned value, int bytes) { for (int i = 0; i < bytes; ++i) file.put(char((value >> (8 * i)) & 0xff)); };
    const unsigned frames = 4410;
    file << "RIFF"; put(36 + frames * 2, 4); file << "WAVEfmt "; put(16, 4); put(1, 2); put(1, 2); put(44100, 4); put(88200, 4); put(2, 2); put(16, 2);
    file << "data"; put(frames * 2, 4);
    for (unsigned i = 0; i < frames; ++i) put(unsigned(int(9000.f * std::sin(6.2831853f * hertz * float(i) / 44100.f))), 2);
}

static bool parse(const char* text, project::AudioDefinition& out, std::string& error) {
    fuhglgraphics::io::Json value;
    return fuhglgraphics::io::parseJson(text, value, &error) && project::parseAudioDefinition(value, out, error);
}

static void testDefinition() {
    project::AudioDefinition audio;
    std::string error, found;
    CHECK(parse(R"({"version":1,"buses":{"music":0.5},"sounds":{"death":{"files":["a.wav"]},"death.robot":{"files":["b.ogg"],"gain":2,"near":3,"far":9},"hurt":{"files":[]}},
                   "music":{"calm":{"file":"c.ogg"}},"menuMusic":"calm"})", audio, error));
    CHECK(audio.cues.size() == 3 && audio.buses["music"] == 0.5 && project::audioFiles(audio).size() == 3);
    CHECK(project::findCue(audio, "death.robot-red.big", &found) && found == "death.robot");
    CHECK(project::findCue(audio, "death.cat", &found) && found == "death");
    CHECK(!project::findCue(audio, "shot.robot"));
    for (const char* wrong : {R"({"sounds":{}})", R"({"version":1,"sounds":{"a":{}}})", R"({"version":1,"sounds":{"a":{"files":["x.mp3"]}}})",
                              R"({"version":1,"menuMusic":"none"})", R"({"version":1,"sounds":{"a":{"files":[],"loud":1}}})",
                              R"({"version":1,"sounds":{"a":{"files":[],"near":9,"far":3}}})", R"({"version":1,"buses":{"master":1}})"})
        CHECK(!parse(wrong, audio, error) && !error.empty());
    CHECK(audio.cues.size() == 3); // unchanged by failures
}

static void testVoices(const fs::path& root) {
    project::AudioDefinition audio;
    std::string error;
    CHECK(parse(R"({"version":1,"sounds":{"voice":{"files":["a.wav"],"every":1},"voice.folk":{"files":["a.wav","b.wav"],"every":1,"near":4,"far":30},"greet.folk":{"files":["b.wav"]}}})", audio, error));
    const auto heard = [&](std::vector<runtime::GameSounds::Speaker> speakers, const char* cue, float seconds) {
        audio::NullDevice device;
        audio::AudioEngine engine;
        CHECK(engine.start(&device));
        runtime::GameSounds sounds;
        CHECK(sounds.load(root, audio, engine, error) && sounds.talks("folk") && !sounds.talks("barn"));
        entity::Registry registry;
        runtime::Hero hero;
        hero.placed = true;
        registry.emplace<runtime::Hero>(registry.create(), hero);
        runtime::GameSounds::Tick tick;
        tick.speakers = &speakers;
        for (int i = 0; i < int(seconds * 60.f); ++i) { sounds.step(registry, tick, 1.f / 60.f); engine.update(1.f / 60.f); }
        const auto found = sounds.played().find(cue);
        return found == sounds.played().end() ? std::size_t(0) : found->second;
    };
    const runtime::GameSounds::Speaker close{"folk", {6.f, 0.f, 0.f}}, distant{"folk", {60.f, 0.f, 0.f}}, barn{"barn", {1.f, 0.f, 0.f}};
    const auto one = heard({close, distant, barn}, "voice.folk", 20.f), crowd = heard(std::vector<runtime::GameSounds::Speaker>(9, close), "voice.folk", 20.f);
    CHECK(one > 10 && one < 35 && crowd > one * 2);
    CHECK(heard({distant}, "voice.folk", 20.f) == 0 && heard({barn}, "voice", 20.f) == 0); // too far; scenery needs a voice of its own
    CHECK(heard({close}, "greet.folk", 20.f) == 0 && heard({{"folk", {3.f, 0.f, 0.f}}}, "greet.folk", 20.f) == 1);
}

static void testLevel(const fs::path& root) {
    project::AudioDefinition audio;
    std::string error;
    CHECK(parse(R"({"version":1,"sounds":{"shot":{"files":["a.wav"]},"built":{"files":["a.wav"]},"struck.wall":{"files":["a.wav"]},"broken":{"files":["a.wav"]},
        "hero.hurt":{"files":["a.wav"]},"hero.step":{"files":["a.wav"]},"hero.strike":{"files":["a.wav"]},"hero.death":{"files":["a.wav"]},
        "bell":{"files":["a.wav","b.wav"],"far":20},"roll":{"files":["b.wav"]}}})", audio, error));
    audio::NullDevice device;
    audio::AudioEngine engine;
    CHECK(engine.start(&device));
    runtime::GameSounds sounds;
    CHECK(sounds.load(root, audio, engine, error));
    entity::Registry registry;
    runtime::GameSounds::Tick tick;
    tick.locate = [](const std::string& id, fuhgl::math::Vec3& at) { at = {id == "far" ? 500.f : 2.f, 0.f, 0.f}; return id != "nowhere"; };
    std::vector<runtime::Shot> shots;
    tick.shots = &shots;
    const auto step = [&] { sounds.step(registry, tick, 1.f / 60.f); engine.update(1.f / 60.f); };
    const auto count = [&](const char* cue) { const auto found = sounds.played().find(cue); return found == sounds.played().end() ? std::size_t(0) : found->second; };

    runtime::Attacker tower;
    tower.at = "a";
    tower.model = "tower";
    const auto towerEntity = registry.create();
    registry.emplace<runtime::Attacker>(towerEntity, tower);
    const auto wall = registry.create();
    runtime::Obstacle obstacle;
    obstacle.at = "w";
    obstacle.health = 10.f;
    registry.emplace<runtime::Obstacle>(wall, obstacle);
    registry.emplace<runtime::Prop>(registry.create(), runtime::Prop{"w", "wall-low"});
    const auto figure = registry.create();
    runtime::Hero hero;
    hero.placed = true;
    registry.emplace<runtime::Hero>(figure, hero);
    step();
    CHECK(sounds.played().empty()); // what stands there from the start makes no noise

    tower.model = "tower-2";
    *registry.get<runtime::Attacker>(towerEntity) = tower;
    shots.push_back({{1.f, 3.f, 0.f}, {5.f, 0.f, 0.f}, "a"});
    registry.get<runtime::Obstacle>(wall)->health = 7.f;
    registry.get<runtime::Hero>(figure)->health -= 2.f;
    registry.get<runtime::Hero>(figure)->walked = 1.5f;
    registry.get<runtime::Hero>(figure)->cooldown = 1.f;
    step();
    shots.clear();
    CHECK(count("built") == 1 && count("shot") == 1 && count("struck.wall") == 1 && count("hero.hurt") == 1 && count("hero.step") == 1 && count("hero.strike") == 1);
    registry.get<runtime::Obstacle>(wall)->health = 0.f;
    registry.get<runtime::Hero>(figure)->health = 0.f;
    step();
    step();
    CHECK(count("broken") == 1 && count("hero.death") == 1 && count("hero.hurt") == 1);

    // Asked for by the module: near, too far, unknown.
    for (const char* at : {"near", "far"}) registry.emplace<runtime::PlaySound>(registry.create(), runtime::PlaySound{"bell", at, {}});
    registry.emplace<runtime::PlaySound>(registry.create(), runtime::PlaySound{"gong", "", {}});
    step();
    CHECK(count("bell") == 1 && sounds.missing().count("gong") == 1);
    std::size_t left = 0;
    registry.each<runtime::PlaySound>([&](entity::Entity, runtime::PlaySound&) { ++left; });
    CHECK(left == 0);
}

/// Music from an endless source: fades, and both tracks sound while they cross.
class Hum final : public audio::MusicStream {
public:
    explicit Hum(float level) : level_(level) {}
    void read(float* stereo, std::size_t frames, unsigned) override { for (std::size_t i = 0; i < frames * 2; ++i) stereo[i] = level_; }
    void rewind() override {}
private:
    float level_;
};

static void testMixing() {
    audio::NullDevice device;
    audio::AudioEngine engine;
    CHECK(engine.start(&device));
    const auto render = [&](std::size_t frames) { std::vector<float> out(frames * 2); engine.renderBlock(out.data(), frames, 2); return out; };
    const auto a = engine.addMusic(std::make_unique<Hum>(0.2f)), b = engine.addMusic(std::make_unique<Hum>(-0.4f));
    CHECK(a == 1 && b == 2 && engine.addMusic(nullptr) == 0);
    engine.playMusic(a, 1.f, 0.1f);
    CHECK(std::fabs(render(8820).back() - 0.2f) < 1e-4f);
    engine.playMusic(b, 0.5f, 1.f);
    const auto crossing = render(22050);
    CHECK(crossing.back() < 0.15f && crossing.back() > -0.19f);
    CHECK(std::fabs(render(44100).back() + 0.2f) < 1e-3f);
    engine.playMusic(0, 1.f, 0.1f);
    CHECK(render(8820).back() == 0.f);

    // Two voices at once are both heard (they once shared one buffer), each on its own side.
    audio::Sound low, high;
    low.samples.assign(44100, 0.1f);
    high.samples.assign(44100, 0.3f);
    audio::PlaySettings plain;
    engine.play(engine.addSound(low), plain);
    const auto second = engine.play(engine.addSound(high), plain);
    engine.update(0.f);
    CHECK(std::fabs(render(64).back() - 0.4f) < 1e-4f);
    engine.stop(second);
    audio::PlaySettings right;
    right.is3D = true;
    right.position = {10.f, 0.f, 0.f}; // the listener looks along -Z
    right.minDistance = 10.f;
    engine.play(1, right);
    engine.update(0.f);
    const auto sides = render(64);
    CHECK(sides[1] > sides[0] + 0.05f);
    // Far too loud is bent, not cut.
    plain.gain = 8.f;
    engine.play(2, plain);
    engine.update(0.f);
    const auto loud = render(64);
    CHECK(loud.back() > 0.9f && loud.back() <= 1.f);
}

/// The output a player hears: started by the engine itself, mixing on the audio thread. On a machine
/// without a sound card miniaudio runs its own silent device, which pulls samples just the same.
static void testRealDevice() {
    audio::AudioEngine engine;
    const bool started = engine.start();
#ifdef FUHGAME_EXPECT_OUTPUT
    CHECK(engine.device().info().backend == "miniaudio");
#endif
    if (!started) { std::puts("no audio output here"); return; }
    if (engine.device().info().backend == "null") { std::puts("built without miniaudio"); return; }
    audio::PlaySettings loop;
    loop.loop = true;
    engine.play(engine.addSound(audio::SoundGenerator::tone(440.f, 0.5f)), loop);
    float peak = 0.f;
    for (int i = 0; i < 300 && peak <= 0.f; ++i) {
        engine.update(0.01f);
        peak = engine.outputPeak();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(peak > 0.01f); // stayed 0 for as long as nobody connected the device to the mixer
    engine.stop();
    CHECK(!engine.isRunning());
}

/// The manifest keeps the path, the document is checked with its files and exported with them.
static void testProject(const fs::path& root) {
    project::Manifest manifest;
    manifest.projectId = "sounds";
    manifest.name = "Sounds";
    manifest.engineVersion = "0.1.0";
    manifest.audio = "audio.json";
    std::string json, error;
    project::Manifest read;
    CHECK(project::encodeManifest(manifest, json, error) && project::decodeManifest(json, read, error) && read.audio == "audio.json");
    manifest.audio = "../audio.json";
    CHECK(!project::validateManifest(manifest, error));
    project::AudioDefinition audio;
    std::ofstream(root / "audio.json") << R"({"version":1,"sounds":{"hit":{"files":["a.wav"]}}})";
    CHECK(project::loadAudioDefinition(root, read, audio, error) && audio.cues.size() == 1);
    std::ofstream(root / "audio.json") << R"({"version":1,"sounds":{"hit":{"files":["gone.wav"]}}})";
    CHECK(!project::loadAudioDefinition(root, read, audio, error) && error.find("audio.json") == 0 && audio.cues.size() == 1);
}

// Another level of the same game: decoded sounds and the running music stay, the rest begins anew.
static void testNextLevel(const fs::path& root) {
    project::AudioDefinition audio, other;
    std::string error;
    CHECK(parse(R"({"version":1,"sounds":{"hit":{"files":["a.wav"]}},"music":{"calm":{"file":"b.wav"}}})", audio, error));
    audio::NullDevice device;
    project::Manifest manifest;
    runtime::PlayAudio play;
    runtime::WorldAudioSetup setup;
    setup.game = &audio;
    CHECK(!play.nextLevel({}, setup)); // nothing to go on with
    CHECK(play.build(root, manifest, {}, &device, error, setup));
    const auto* engine = play.engine();
    entity::Registry registry;
    registry.emplace<runtime::Music>(registry.create(), runtime::Music{"calm"});
    play.game()->step(registry, {}, 0.1f);
    CHECK(play.game()->play("hit") && play.game()->track() == "calm" && play.game()->played().count("hit"));
    setup.dungeon = true;
    setup.ambience.emplace();
    CHECK(play.nextLevel({}, setup) && play.engine() == engine && play.soundscape());
    CHECK(play.game()->track() == "calm" && play.game()->played().empty());
    entity::Registry quiet; // a level without music
    play.game()->step(quiet, {}, 1.f);
    CHECK(play.game()->play("hit"));
    CHECK(play.game()->track().empty());
    setup.game = &other;
    CHECK(!play.nextLevel({}, setup) && play.engine() == engine);
}

static void testMenu(const fs::path& root) {
    runtime::PlayMenu menu;
    menu.openPause(false);
    const auto plain = menu.items().size();
    CHECK(!menu.adjust(1));
    menu.setVolumes(7, 10);
    menu.openPause(false);
    CHECK(menu.items().size() == plain + 2 && menu.items().back().action == runtime::MenuAction::Quit);
    CHECK(menu.select(int(plain) - 1) && menu.adjust(-1) && menu.musicVolume() == 6 && menu.items()[plain - 1].label == "Musik: 60 %");
    CHECK(menu.select(int(plain)) && menu.adjust(1, true) && menu.soundVolume() == 0 && menu.open());
    CHECK(runtime::saveSoundSettings(root / "new", {3, 0}));
    const auto read = runtime::loadSoundSettings(root / "new");
    CHECK(read.music == 3 && read.sounds == 0 && runtime::loadSoundSettings(root / "none").sounds == 10);
}

int main() {
    const auto root = fs::temp_directory_path() / "fuhgame-game-sounds-test";
    fs::remove_all(root);
    fs::create_directories(root);
    writeWav(root / "a.wav", 440.f);
    writeWav(root / "b.wav", 660.f);
    testDefinition();
    testLevel(root);
    testVoices(root);
    testProject(root);
    testMixing();
    testRealDevice();
    testNextLevel(root);
    testMenu(root);
    fs::remove_all(root);
    if (!failures) std::puts("game sounds ok");
    return failures ? 1 : 0;
}

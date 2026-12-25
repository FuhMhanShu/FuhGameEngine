// Sounds and music from recipes, their measurements, and the audio_* commands of the editor and MCP.
#include <fuhgame/audio/synth.hpp>
#include <fuhgame/editor/session.hpp>
#include <fuhgame/runtime/play_audio.hpp>

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

using namespace fuhgame;
namespace fs = std::filesystem;
using fuhglgraphics::io::Json;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static audio::Sound make(const std::string& recipe) {
    Json json;
    std::string error;
    audio::Sound sound;
    if (!fuhglgraphics::io::parseJson(recipe, json, &error) || !runtime::generateSound(json, 44100, sound, error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        ++failures;
        sound.samples.assign(100, 0.f);
    }
    return sound;
}

/// Period of the strongest repetition between 60 and 1000 Hz.
static float pitch(const audio::Sound& sound) {
    const std::size_t from = 6000, span = 6000;
    double best = 0.0;
    std::size_t found = 1;
    if (sound.samples.size() < from + span + 800) return 0.f;
    std::vector<double> sums;
    for (std::size_t lag = 44; lag < 736; ++lag) {
        double sum = 0.0;
        for (std::size_t i = from; i < from + span; ++i) sum += double(sound.samples[i]) * sound.samples[i + lag];
        sums.push_back(sum);
        best = std::max(best, sum);
    }
    for (std::size_t i = 1; i + 1 < sums.size(); ++i) // the first peak nearly as high as the highest
        if (sums[i] > 0.93 * best && sums[i] >= sums[i - 1] && sums[i] >= sums[i + 1]) { found = i + 44; break; }
    return 44100.f / float(found);
}

static void testSynth() {
    for (const char* wave : {"sine", "triangle", "saw", "square", "pluck"}) {
        const auto sound = make(std::string(R"({"type":"synth","seconds":0.6,"layers":[{"wave":")") + wave + R"(","frequency":220,"decay":0.5}]})");
        const float heard = pitch(sound);
        if (std::fabs(heard - 220.f) > 3.f) { std::fprintf(stderr, "%s sounds at %.1f Hz\n", wave, double(heard)); ++failures; }
    }
    for (const char* wave : {"noise", "bell", "metal", "wood", "drum", "voice", "grains"}) {
        const auto recipe = std::string(R"({"type":"synth","seconds":0.6,"seed":5,"layers":[{"wave":")") + wave + R"(","frequency":300,"decay":0.1}]})";
        const auto sound = make(recipe);
        const auto report = audio::measureSound(sound);
        CHECK(std::fabs(report.peak - 0.9f) < 0.001f && std::fabs(report.seconds - 0.6f) < 0.001f && sound.channels == 1);
        CHECK(sound.samples == make(recipe).samples); // the same every time
        for (const float v : sound.samples) if (!std::isfinite(v)) { CHECK(false); break; }
    }
    // A filter darkens, reverb adds a tail and a second channel, a loop keeps its length and has no jump.
    const auto bright = audio::measureSound(make(R"({"type":"synth","seconds":0.5,"layers":[{"wave":"noise"}]})"));
    const auto dark = audio::measureSound(make(R"({"type":"synth","seconds":0.5,"layers":[{"wave":"noise","lowpass":300}]})"));
    CHECK(bright.brightness > 8.f * dark.brightness && bright.high > 0.7f && dark.high < 0.05f);
    const auto room = make(R"({"type":"synth","seconds":0.3,"reverb":{"wet":0.5,"seconds":1},"layers":[{"wave":"wood","frequency":300,"decay":0.03}]})");
    CHECK(room.channels == 2 && room.durationSeconds() > 0.5f && room.durationSeconds() < 1.31f);
    const auto loop = make(R"({"type":"synth","seconds":1,"loop":true,"reverb":{"wet":0.5,"seconds":1},"layers":[{"wave":"sine","frequency":100}]})");
    CHECK(std::fabs(loop.durationSeconds() - 1.f) < 1e-4f && audio::measureSound(loop).seam < 0.1f);
    const auto left = make(R"({"type":"synth","seconds":0.2,"layers":[{"wave":"sine","pan":-1}]})");
    CHECK(left.channels == 2 && std::fabs(left.samples[2001]) < 1e-6f && std::fabs(left.samples[2000]) > 1e-4f);
}

static void testMusic() {
    const auto music = make(R"({"type":"music","bpm":120,"beats":8,"reverb":{"wet":0},"tracks":[{"instrument":"organ","notes":"a3:4 r:4"}]})");
    CHECK(std::fabs(music.durationSeconds() - 4.f) < 1e-3f && music.channels == 2);
    const auto report = audio::measureSound(music);
    CHECK(report.course[1] > 0.5f && report.course[8] < 0.01f); // plays for two seconds, then rests
    audio::Sound one;
    for (std::size_t i = 0; i < music.samples.size(); i += 2) one.samples.push_back(music.samples[i]);
    CHECK(std::fabs(pitch(one) - 220.f) < 2.f); // a3
    for (const auto& name : audio::musicInstruments()) {
        const auto sound = make(R"({"type":"music","bpm":120,"beats":4,"tracks":[{"instrument":")" + name + R"(","notes":"c4+e4:1 x:1 bb3:2"}]})");
        CHECK(std::fabs(audio::measureSound(sound).peak - 0.8f) < 0.01f);
    }
}

static void testWrong() {
    Json json;
    std::string error;
    audio::Sound sound;
    for (const char* wrong : {R"({"type":"synth"})", R"({"type":"synth","layers":[]})", R"({"type":"synth","layers":[{"wave":"laser"}]})", R"({"type":"synth","layers":[{"pitch":3}]})",
            R"({"type":"synth","layers":[{"frequency":[[1,200],[0,300]]}]})", R"({"type":"synth","seconds":90,"layers":[{}]})", R"({"type":"synth","layers":[{"vowels":"xyz"}]})",
            R"({"type":"synth","seconds":30,"layers":[{"repeat":64,"voices":8}]})", R"({"type":"music","tracks":[{"instrument":"kazoo","notes":"c4"}]})",
            R"({"type":"music","tracks":[{"notes":"h4:1"}]})", R"({"type":"music","tracks":[{"notes":"c4:0"}]})", R"({"type":"music","bpm":20,"beats":1000,"tracks":[{"notes":"c4"}]})",
            R"({"type":"music","tracks":[{"notes":""}]})", R"({"type":"laser"})", R"([])"}) {
        error.clear();
        CHECK(fuhglgraphics::io::parseJson(wrong, json) && !runtime::generateSound(json, 44100, sound, error) && !error.empty());
    }
}

static void testCommands(const fs::path& source) {
    const auto root = fs::temp_directory_path() / "fuhgame-audio-tools-test";
    fs::remove_all(root);
    fs::copy(source, root, fs::copy_options::recursive);
    editor::Session session{project::NativeModuleCatalog{}};
    std::string error;
    Json out;
    CHECK(session.open(root, error));
    const auto run = [&](const std::string& line) { error.clear(); return session.console(line, out, error); };
    CHECK(run("audio_get {}") && out.at("file").isNull() && out.at("instruments").size() == audio::musicInstruments().size());
    // Only trying stores nothing.
    CHECK(run(R"(audio_generate {"recipe":{"type":"synth","seconds":0.2,"layers":[{"wave":"wood"}]}})") && out.at("file").isNull() && !fs::exists(root / "audio.json"));
    CHECK(run(R"(audio_generate {"file":"assets/audio/knock.sound.json","sound":"death.robot","recipe":{"type":"synth","seconds":0.2,"layers":[{"wave":"wood"}]}})") &&
          out.at("saved").str == "audio.json" && fs::exists(root / "assets/audio/knock.sound.json"));
    CHECK(session.manifest().audio == "audio.json" && !session.dirty());
    CHECK(run(R"(audio_generate {"file":"assets/audio/song.sound.json","music":"calm","bake":true,"recipe":{"type":"music","beats":4,"tracks":[{"instrument":"lute","notes":"d4 f4 a4 f4"}]}})") &&
          out.at("file").str == "assets/audio/song.wav" && fs::exists(root / "assets/audio/song.wav"));
    CHECK(run(R"(audio_set {"kind":"sound","name":"death.robot","value":{"gain":0.5,"far":120}})") && out.at("value").at("files").size() == 1);
    CHECK(run(R"(audio_set {"kind":"sound","name":"death.robot","value":{"gain":null}})") && !out.at("value").contains("gain") && out.at("value").at("far").number == 120);
    CHECK(run(R"(audio_set {"kind":"mix","value":{"menuMusic":"calm","buses":{"music":0.5}}})"));
    CHECK(run(R"(audio_analyze {"name":"death.robot-red"})") && out.at("file").str == "assets/audio/knock.sound.json" && std::fabs(out.at("seconds").number - 0.2) < 0.001);
    CHECK(run("audio_get {}") && out.at("menuMusic").str == "calm" && out.at("unusedFiles").size() == 1); // the recipe of the baked song
    for (const char* wrong : {R"(audio_set {"kind":"sound","name":"x","value":{"files":["gone.wav"]}})", R"(audio_set {"kind":"noise","name":"x","value":{}})", R"(audio_delete {"kind":"sound","name":"x"})",
            R"(audio_generate {"file":"../x.sound.json","recipe":{"type":"synth","layers":[{}]}})", R"(audio_generate {"file":"assets/../../x.sound.json","recipe":{"type":"synth","layers":[{}]}})",
            R"(audio_delete {"kind":"music","name":"calm"})", R"(audio_play {"name":"nothing"})", R"(audio_analyze {"file":"../../etc/passwd"})", R"(audio_get {"x":1})"})
        CHECK(!run(wrong) && !error.empty()); // the menu still needs "calm"
    CHECK(!fs::exists(root.parent_path() / "x.sound.json"));

    // The play run in the editor has the same sounds, music from memory included.
    audio::NullDevice silent;
    session.play().setAudio(true, &silent);
    CHECK(run("game_play {}"));
    CHECK(session.play().audio() && session.play().audio()->game());
    CHECK(run("game_state {}") && out.at("audio").contains("played"));
    CHECK(run("game_stop {}"));
    // A file from elsewhere is copied once more under a free name.
    fs::copy_file(root / "assets/audio/song.wav", root.parent_path() / "Mein Klang.wav", fs::copy_options::overwrite_existing);
    CHECK(session.importSoundFile(root.parent_path() / "Mein Klang.wav", "death.robot", false, out, error) && out.at("value").at("files").size() == 2 && fs::exists(root / "assets/audio/mein-klang.wav"));
    CHECK(!session.importSoundFile(root / "project.json", "x", false, out, error));
    CHECK(run(R"(audio_delete {"kind":"sound","name":"death.robot"})") && run("audio_get {}") && !out.contains("sounds"));
    fs::remove(root.parent_path() / "Mein Klang.wav");
    fs::remove_all(root);
}

int main(int argc, char** argv) {
    testSynth();
    testMusic();
    testWrong();
    if (argc > 1) testCommands(argv[1]);
    if (!failures) std::puts("audio tools ok");
    return failures ? 1 : 0;
}

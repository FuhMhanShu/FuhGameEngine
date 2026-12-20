// AUD-5: procedural world sounds (generator types, engine loop playback, WorldSoundscape).
#include <fuhgame/audio/sound.hpp>
#include <fuhgame/audio/sound_generator.hpp>
#include <fuhgame/audio/world_soundscape.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace fuhgame::audio;

static int failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        ++failures; \
    } \
} while (0)

/// Renders `frames` stereo frames without any audio hardware (the tests never open a real device).
static void pumpBlock(AudioEngine& e, std::size_t frames) {
    static std::vector<float> buffer;
    buffer.assign(frames * 2, 0.0f);
    e.renderBlock(buffer.data(), frames, 2);
}

static float rms(const Sound& s) {
    double sum = 0;
    for (float v : s.samples) sum += static_cast<double>(v) * v;
    return static_cast<float>(std::sqrt(sum / std::max<std::size_t>(1, s.samples.size())));
}
static float peak(const Sound& s) {
    float p = 0;
    for (float v : s.samples) p = std::max(p, std::fabs(v));
    return p;
}
/// Brightness proxy: energy of the first difference relative to the signal energy (grows with frequency).
static float brightness(const Sound& s) {
    double d = 0, e = 1e-12;
    for (std::size_t i = s.channels; i < s.samples.size(); i += s.channels) {
        const double x = s.samples[i], y = s.samples[i - s.channels];
        d += (x - y) * (x - y);
        e += x * x;
    }
    return static_cast<float>(d / e);
}
/// Largest jump between neighbouring samples, and the jump across the loop seam (last -> first).
static void seam(const Sound& s, float& maxJump, float& seamJump) {
    maxJump = 0;
    const unsigned ch = s.channels;
    const std::size_t frames = s.samples.size() / ch;
    for (std::size_t f = 1; f < frames; ++f)
        maxJump = std::max(maxJump, std::fabs(s.samples[f * ch] - s.samples[(f - 1) * ch]));
    seamJump = std::fabs(s.samples[0] - s.samples[(frames - 1) * ch]);
}

static void testGeneratorTypes() {
    struct Case { GeneratorType type; bool loop; unsigned channels; };
    const Case cases[] = {
        {GeneratorType::Rain, true, 2},   {GeneratorType::Wind, true, 2},    {GeneratorType::Fire, true, 1},
        {GeneratorType::Water, true, 1},  {GeneratorType::Birds, true, 1},   {GeneratorType::Crickets, true, 1},
        {GeneratorType::Thunder, false, 1},
    };
    for (const Case& c : cases) {
        GeneratorParams p;
        p.type = c.type;
        p.sampleRate = 22050;
        p.channels = c.channels;
        p.durationSeconds = 4.0f;
        p.intensity = 0.7f;
        p.seed = 9;
        Sound a, b, other;
        CHECK(SoundGenerator::generate(p, a));
        CHECK(a.sampleRate == 22050 && a.channels == c.channels);
        CHECK(a.samples.size() == static_cast<std::size_t>(4.0f * 22050) * c.channels);
        CHECK(std::fabs(peak(a) - 0.8f) < 1e-3f);          // normalised like every generator
        CHECK(rms(a) > 0.01f);                              // not silent
        for (float v : a.samples) { CHECK(std::isfinite(v)); if (!std::isfinite(v)) break; }

        CHECK(SoundGenerator::generate(p, b));              // deterministic per seed
        CHECK(a.samples == b.samples);
        p.seed = 10;
        CHECK(SoundGenerator::generate(p, other));
        CHECK(a.samples != other.samples);

        if (c.loop) { // the last sample must flow into the first: no bigger step than inside the sound
            float maxJump, seamJump;
            seam(a, maxJump, seamJump);
            CHECK(seamJump <= maxJump);
        }
    }
    GeneratorParams bad;
    bad.type = GeneratorType::Rain;
    bad.durationSeconds = 0.0f;
    Sound s;
    CHECK(!SoundGenerator::generate(bad, s));

    // Stereo rain: the two channels are decorrelated (width), not a copy.
    const Sound rain = SoundGenerator::rain(0.8f);
    double diff = 0;
    for (std::size_t i = 0; i + 1 < rain.samples.size(); i += 2) diff += std::fabs(rain.samples[i] - rain.samples[i + 1]);
    CHECK(diff > 1.0);

    // Intensity does something: a downpour has more droplet energy than a drizzle (louder at equal peak).
    CHECK(rms(SoundGenerator::rain(1.0f)) > rms(SoundGenerator::rain(0.1f)));
    // Gales are brighter than breezes (higher resonant whistle, wider noise).
    CHECK(brightness(SoundGenerator::wind(1.0f)) > brightness(SoundGenerator::wind(0.0f)));
}

static void testThunderDistance() {
    const Sound near = SoundGenerator::thunder(300.0f);
    const Sound far = SoundGenerator::thunder(6000.0f);
    CHECK(brightness(near) > brightness(far));   // air absorbs the highs: far thunder is darker

    // Near thunder starts with its crack: the loudest sample is in the first quarter second.
    std::size_t peakAt = 0;
    for (std::size_t i = 0; i < near.samples.size(); ++i)
        if (std::fabs(near.samples[i]) >= std::fabs(near.samples[peakAt])) peakAt = i;
    CHECK(peakAt < near.sampleRate / 4);
    // The thunder ends silent (no click when the one-shot stops).
    CHECK(std::fabs(near.samples.back()) < 1e-3f && std::fabs(far.samples.back()) < 1e-3f);
}

static void testEngineLoopPlayback() {
    // A short looping sound with a fractional pitch must wrap cleanly (this used to read past the end).
    NullDevice dev_engine;
    std::fprintf(stderr, "step %d\n", 1); std::fflush(stderr);
    AudioEngine engine;
    std::fprintf(stderr, "step %d\n", 2); std::fflush(stderr);
    CHECK(engine.start(&dev_engine, 44100, 2));
    std::fprintf(stderr, "step %d\n", 3); std::fflush(stderr);
    Sound saw;
    std::fprintf(stderr, "step %d\n", 4); std::fflush(stderr);
    saw.sampleRate = 44100;
    std::fprintf(stderr, "step %d\n", 5); std::fflush(stderr);
    saw.channels = 1;
    std::fprintf(stderr, "step %d\n", 6); std::fflush(stderr);
    for (int i = 0; i < 100; ++i) saw.samples.push_back(0.5f);
    const auto id = engine.addSound(std::move(saw));
    std::fprintf(stderr, "step %d\n", 7); std::fflush(stderr);
    PlaySettings ps;
    std::fprintf(stderr, "step %d\n", 8); std::fflush(stderr);
    ps.loop = true;
    std::fprintf(stderr, "step %d\n", 9); std::fflush(stderr);
    ps.pitch = 1.73f;
    std::fprintf(stderr, "step %d\n", 10); std::fflush(stderr);
    const auto h = engine.play(id, ps);
    std::fprintf(stderr, "step %d\n", 11); std::fflush(stderr);
    engine.update(0.01f);
    std::fprintf(stderr, "step %d\n", 12); std::fflush(stderr);
    for (int i = 0; i < 200; ++i) pumpBlock(engine, 64);
    CHECK(engine.isPlaying(h));
    std::fprintf(stderr, "step %d\n", 13); std::fflush(stderr);
    CHECK(engine.outputPeak() > 0.1f && std::isfinite(engine.outputPeak()));
    std::fprintf(stderr, "step %d\n", 14); std::fflush(stderr);
    engine.stop(h);
    std::fprintf(stderr, "step %d\n", 15); std::fflush(stderr);
    CHECK(engine.isPlaying(h)); // the stop is still queued
    engine.update(0.01f);
    std::fprintf(stderr, "step %d\n", 16); std::fflush(stderr);
    CHECK(!engine.isPlaying(h));
    std::fprintf(stderr, "step %d\n", 17); std::fflush(stderr);
    engine.stop();
    std::fprintf(stderr, "step %d\n", 18); std::fflush(stderr);

    // Sample-rate aware: a 22.05 kHz sound lasts twice as long at a 44.1 kHz device.
    NullDevice dev_e2;
    std::fprintf(stderr, "step %d\n", 19); std::fflush(stderr);
    AudioEngine e2;
    std::fprintf(stderr, "step %d\n", 20); std::fflush(stderr);
    CHECK(e2.start(&dev_e2, 44100, 2));
    std::fprintf(stderr, "step %d\n", 21); std::fflush(stderr);
    Sound slow;
    std::fprintf(stderr, "step %d\n", 22); std::fflush(stderr);
    slow.sampleRate = 22050;
    std::fprintf(stderr, "step %d\n", 23); std::fflush(stderr);
    slow.channels = 1;
    std::fprintf(stderr, "step %d\n", 24); std::fflush(stderr);
    slow.samples.assign(1000, 0.5f);
    std::fprintf(stderr, "step %d\n", 25); std::fflush(stderr);
    const auto id2 = e2.addSound(std::move(slow));
    std::fprintf(stderr, "step %d\n", 26); std::fflush(stderr);
    e2.play(id2);
    std::fprintf(stderr, "step %d\n", 27); std::fflush(stderr);
    e2.update(0.01f);
    std::fprintf(stderr, "step %d\n", 28); std::fflush(stderr);
    pumpBlock(e2, 1500); // 1000 source frames need 2000 device frames
    e2.update(0.01f);
    std::fprintf(stderr, "step %d\n", 29); std::fflush(stderr);
    CHECK(e2.voiceCount() == 1);
    std::fprintf(stderr, "step %d\n", 30); std::fflush(stderr);
    pumpBlock(e2, 600);
    std::fprintf(stderr, "step %d\n", 31); std::fflush(stderr);
    e2.update(0.01f);
    std::fprintf(stderr, "step %d\n", 32); std::fflush(stderr);
    CHECK(e2.voiceCount() == 0);
    std::fprintf(stderr, "step %d\n", 33); std::fflush(stderr);
    e2.stop();
    std::fprintf(stderr, "step %d\n", 34); std::fflush(stderr);

    // Gain changes are ramped over the block (no click): the first block after a drop to 0 still carries signal.
    NullDevice dev_e3;
    std::fprintf(stderr, "step %d\n", 35); std::fflush(stderr);
    AudioEngine e3;
    std::fprintf(stderr, "step %d\n", 36); std::fflush(stderr);
    CHECK(e3.start(&dev_e3, 44100, 2));
    std::fprintf(stderr, "step %d\n", 37); std::fflush(stderr);
    Sound dc;
    std::fprintf(stderr, "step %d\n", 38); std::fflush(stderr);
    dc.sampleRate = 44100;
    std::fprintf(stderr, "step %d\n", 39); std::fflush(stderr);
    dc.channels = 1;
    std::fprintf(stderr, "step %d\n", 40); std::fflush(stderr);
    dc.samples.assign(44100, 1.0f);
    std::fprintf(stderr, "step %d\n", 41); std::fflush(stderr);
    const auto id3 = e3.addSound(std::move(dc));
    std::fprintf(stderr, "step %d\n", 42); std::fflush(stderr);
    PlaySettings loud;
    std::fprintf(stderr, "step %d\n", 43); std::fflush(stderr);
    loud.loop = true;
    std::fprintf(stderr, "step %d\n", 44); std::fflush(stderr);
    const auto h3 = e3.play(id3, loud);
    std::fprintf(stderr, "step %d\n", 45); std::fflush(stderr);
    e3.update(0.01f);
    std::fprintf(stderr, "step %d\n", 46); std::fflush(stderr);
    pumpBlock(e3, 256);
    std::fprintf(stderr, "step %d\n", 47); std::fflush(stderr);
    const float steady = e3.outputPeak();
    std::fprintf(stderr, "step %d\n", 48); std::fflush(stderr);
    CHECK(steady > 0.1f);
    std::fprintf(stderr, "step %d\n", 49); std::fflush(stderr);
    e3.setGain(h3, 0.0f);
    std::fprintf(stderr, "step %d\n", 50); std::fflush(stderr);
    e3.update(0.01f);
    std::fprintf(stderr, "step %d\n", 51); std::fflush(stderr);
    pumpBlock(e3, 256);
    std::fprintf(stderr, "step %d\n", 52); std::fflush(stderr);
    CHECK(e3.outputPeak() > 0.9f * steady); // starts from the old gain and ramps down
    pumpBlock(e3, 256);
    std::fprintf(stderr, "step %d\n", 53); std::fflush(stderr);
    CHECK(e3.outputPeak() < 0.01f);          // and is silent afterwards
    e3.stop();
    std::fprintf(stderr, "step %d\n", 54); std::fflush(stderr);
}

/// Weather without any bed sound (no birds either), so voice counts only show what a test adds.
static WeatherAudioInput silentWeather() {
    WeatherAudioInput w;
    w.biomeLife = 0.0f;
    return w;
}

static void settle(AudioEngine& engine, WorldSoundscape& ws, float seconds) {
    for (float t = 0; t < seconds; t += 0.1f) {
        ws.update(0.1f);
        engine.update(0.1f);
    }
}

static void testSoundscapeWeather() {
    NullDevice dev_engine;
    AudioEngine engine;
    CHECK(engine.start(&dev_engine, 44100, 2));
    WorldSoundscape ws(engine);
    CHECK(!ws.built());
    CHECK(ws.build());
    CHECK(!ws.build()); // once only
    CHECK(engine.voiceCount() == 0);

    // Dry, calm day: only birds (and a faint breeze) - no rain, no crickets.
    WeatherAudioInput w;
    w.windSpeed = 2.0f;
    ws.setWeather(w);
    settle(engine, ws, 30.0f);
    auto l = ws.levels();
    CHECK(l.rain < 0.01f);
    CHECK(l.birds > 0.8f);
    CHECK(l.crickets < 0.01f);
    const std::size_t dryVoices = engine.voiceCount();

    // Rain: the level follows the input and a rain voice appears.
    w.rain = 0.9f;
    ws.setWeather(w);
    settle(engine, ws, 20.0f);
    l = ws.levels();
    CHECK(l.rain > 0.7f);
    CHECK(l.birds < 0.05f); // birds hush in the rain
    CHECK(engine.voiceCount() > 0);

    // Light rain is quieter than a downpour.
    w.rain = 0.2f;
    ws.setWeather(w);
    settle(engine, ws, 20.0f);
    CHECK(ws.levels().rain < l.rain);
    CHECK(ws.levels().rain > 0.1f);

    // Night, dry: crickets replace the birds.
    w.rain = 0.0f;
    w.nightFactor = 1.0f;
    ws.setWeather(w);
    settle(engine, ws, 40.0f);
    l = ws.levels();
    CHECK(l.rain < 0.01f);
    CHECK(l.birds < 0.01f);
    CHECK(l.crickets > 0.8f);

    // Wind follows the speed.
    w.windSpeed = 18.0f;
    ws.setWeather(w);
    settle(engine, ws, 20.0f);
    CHECK(ws.levels().wind > 0.6f);
    CHECK(ws.levels().crickets < 0.5f); // gusts drown the crickets

    // Everything calm again: voices are released instead of mixing silence.
    w = WeatherAudioInput{};
    w.biomeLife = 0.0f;
    ws.setWeather(w);
    settle(engine, ws, 60.0f);
    CHECK(engine.voiceCount() == 0);
    (void)dryVoices;
    ws.stopAll();
    engine.stop();
}

static void testThunder() {
    // Explicit strike: heard after distance / speed of sound.
    {
        NullDevice dev_engine;
        AudioEngine engine;
        CHECK(engine.start(&dev_engine, 44100, 2));
        WorldSoundscape ws(engine);
        CHECK(ws.build());
        ws.setWeather(silentWeather());
        CHECK(std::fabs(WorldSoundscape::thunderDelaySeconds(686.0f) - 2.0f) < 1e-4f);
        CHECK(WorldSoundscape::thunderDelaySeconds(0.0f) == 0.0f);

        ws.strike(686.0f);
        CHECK(ws.pendingThunder() == 1);
        for (int i = 0; i < 19; ++i) ws.update(0.1f); // 1.9 s
        CHECK(ws.thunderPlayed() == 0);
        ws.update(0.2f);                               // 2.1 s
        CHECK(ws.thunderPlayed() == 1);
        CHECK(ws.pendingThunder() == 0);
        engine.update(0.01f);
        CHECK(engine.voiceCount() == 1);
        engine.stop();
    }
    // Flash edge detection: one strike per rising edge over 0.5, none while it stays high.
    {
        NullDevice dev_engine;
        AudioEngine engine;
        CHECK(engine.start(&dev_engine, 44100, 2));
        WorldSoundscape ws(engine);
        CHECK(ws.build());
        WeatherAudioInput w;
        w.storm = 1.0f;
        const float flash[] = {0.0f, 0.3f, 0.9f, 1.0f, 0.7f, 0.2f, 0.0f, 0.8f, 0.0f};
        for (float f : flash) {
            w.lightningFlash = f;
            ws.setWeather(w);
        }
        CHECK(ws.strikes() == 2);
        CHECK(ws.pendingThunder() == 2);
        CHECK(ws.lastStrikeDistance() >= 250.0f && ws.lastStrikeDistance() <= 6000.0f);

        // Deterministic per seed: the same weather gives the same strike distances.
        NullDevice dev_e2;
        AudioEngine e2;
        CHECK(e2.start(&dev_e2, 44100, 2));
        WorldSoundscape ws2(e2);
        CHECK(ws2.build());
        for (float f : flash) {
            w.lightningFlash = f;
            ws2.setWeather(w);
        }
        CHECK(ws2.lastStrikeDistance() == ws.lastStrikeDistance());

        // A flurry of flashes cannot queue unbounded voices.
        for (int i = 0; i < 50; ++i) ws.strike(500.0f);
        CHECK(ws.pendingThunder() <= 8);
        engine.stop();
        e2.stop();
    }
}

static void testEmitters() {
    NullDevice dev_engine;
    AudioEngine engine;
    CHECK(engine.start(&dev_engine, 44100, 2));
    WorldSoundscapeConfig cfg;
    cfg.maxFires = 2;
    WorldSoundscape ws(engine, cfg);
    CHECK(ws.build());
    Listener ear;
    ear.position = {0, 0, 0};
    engine.setListener(ear);
    ws.setWeather(silentWeather());

    std::vector<FireEmitter> fires;
    for (std::uint32_t i = 0; i < 3; ++i) {
        FireEmitter f;
        f.id = i + 1;
        f.position = {5.0f * static_cast<float>(i + 1), 0, 0}; // 5 m, 10 m, 15 m
        f.loudness = 0.8f;
        fires.push_back(f);
    }
    ws.setFires(fires);
    ws.update(0.1f);
    engine.update(0.1f);
    CHECK(ws.activeFires() == 2);        // budget: the nearest two
    CHECK(engine.voiceCount() == 2);

    fires.erase(fires.begin()); // the nearest fire dies out: the third now gets a voice
    ws.setFires(fires);
    ws.update(0.1f);
    engine.update(0.1f);
    CHECK(ws.activeFires() == 2);
    CHECK(engine.voiceCount() == 2);

    // Out of earshot: no voice at all.
    FireEmitter far;
    far.id = 99;
    far.position = {500, 0, 0};
    far.loudness = 1.0f;
    ws.setFires({far});
    ws.update(0.1f);
    engine.update(0.1f);
    CHECK(ws.activeFires() == 0);
    CHECK(engine.voiceCount() == 0);

    // Water: a brook and a waterfall, each with its own range.
    WaterEmitter brook;
    brook.id = 1;
    brook.position = {4, 0, 0};
    brook.loudness = 0.3f;
    WaterEmitter falls;
    falls.id = 2;
    falls.position = {0, 0, 20};
    falls.loudness = 1.0f;
    falls.maxDistance = 150.0f;
    ws.setFires({});
    ws.setWaters({brook, falls});
    ws.update(0.1f);
    engine.update(0.1f);
    CHECK(ws.activeWaters() == 2);
    CHECK(engine.voiceCount() == 2);

    // A source that gets louder swaps to the waterfall sound without losing its slot.
    brook.loudness = 0.9f;
    ws.setWaters({brook, falls});
    ws.update(0.1f);
    engine.update(0.1f);
    CHECK(ws.activeWaters() == 2);
    CHECK(engine.voiceCount() == 2);

    ws.stopAll();
    engine.update(0.1f);
    CHECK(engine.voiceCount() == 0);
    engine.stop();
}

#define RUN_TEST(fn)                                  \
    do {                                              \
        std::printf("[ RUN  ] %s\n", #fn);            \
        std::fflush(stdout);                          \
        fn();                                         \
        std::printf("[  OK  ] %s\n", #fn);            \
        std::fflush(stdout);                          \
    } while (0)

int main() {
    RUN_TEST(testGeneratorTypes);
    RUN_TEST(testThunderDistance);
    RUN_TEST(testEngineLoopPlayback);
    RUN_TEST(testSoundscapeWeather);
    RUN_TEST(testThunder);
    RUN_TEST(testEmitters);
    if (failures == 0) std::printf("All world soundscape tests passed.\n");
    return failures == 0 ? 0 : 1;
}

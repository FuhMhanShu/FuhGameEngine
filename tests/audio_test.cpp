#include <fuhgame/audio/device.hpp>
#include <fuhgame/audio/mixer.hpp>
#include <fuhgame/audio/sound.hpp>
#include <fuhgame/audio/sound_generator.hpp>
#include <fuhgame/audio/wav_decoder.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace fuhgame::audio;

static int failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        ++failures; \
    } \
} while (0)

static void testNullDevice() {
    NullDevice dev;
    CHECK(!dev.isRunning());
    CHECK(dev.start(44100, 2, SampleFormat::Float32, 512));
    CHECK(dev.isRunning());
    CHECK(dev.sampleRate() == 44100);
    CHECK(dev.channels() == 2);
    CHECK(dev.startCount() == 1);
    dev.stop();
    CHECK(!dev.isRunning());
    CHECK(dev.stopCount() == 1);
    auto devices = dev.enumerateDevices();
    CHECK(devices.size() == 1);
    CHECK(devices[0].backend == "null");
    CHECK(dev.switchDevice(0));
    CHECK(!dev.switchDevice(1));
}

static void testMixer() {
    Mixer mixer;

    // Default: all buses gain 1, not muted:
    for (std::size_t i = 0; i < busCount(); ++i) {
        auto b = mixer.bus(static_cast<Bus>(i));
        CHECK(b.gain == 1.0f);
        CHECK(!b.muted);
    }

    // Set music bus to 0.5:
    mixer.setBus(Bus::Music, 0.5f);
    CHECK(mixer.bus(Bus::Music).gain == 0.5f);

    // By name:
    CHECK(mixer.setBusByName("effects", 0.3f));
    CHECK(mixer.bus(Bus::Effects).gain == 0.3f);
    CHECK(!mixer.setBusByName("nonexistent", 1.0f));

    // Mute master: output should be silent:
    mixer.setBus(Bus::Master, 1.0f, true);
    float inSamples[4] = {0.5f, 0.5f, 0.5f, 0.5f}; // 2 frames stereo
    AudioBuffer in;
    in.samples = inSamples;
    in.frames = 2;
    in.channels = 2;
    in.gain = 1.0f;
    in.bus = Bus::Effects;
    float output[4] = {1, 1, 1, 1};
    float peak = mixer.mix(&in, 1, output, 2, 2);
    CHECK(peak == 0.0f);
    CHECK(output[0] == 0.0f && output[3] == 0.0f);

    // Unmute, mix again:
    mixer.setBus(Bus::Master, 1.0f, false);
    mixer.setBus(Bus::Effects, 1.0f);
    peak = mixer.mix(&in, 1, output, 2, 2);
    CHECK(peak > 0.4f && peak < 0.6f);
    CHECK(std::abs(output[0] - 0.5f) < 0.01f);

    // Mono input to stereo output: same sample on both channels:
    float monoSamples[2] = {0.8f, 0.8f};
    AudioBuffer mono;
    mono.samples = monoSamples;
    mono.frames = 2;
    mono.channels = 1;
    mono.gain = 1.0f;
    mono.bus = Bus::Voice;
    float stereoOut[4] = {};
    mixer.mix(&mono, 1, stereoOut, 2, 2);
    CHECK(std::abs(stereoOut[0] - 0.8f) < 0.01f);
    CHECK(std::abs(stereoOut[1] - 0.8f) < 0.01f);

    // Reset:
    mixer.reset();
    CHECK(mixer.bus(Bus::Music).gain == 1.0f);
    CHECK(!mixer.bus(Bus::Master).muted);
}

static void testSoundGeneratorDeterminism() {
    // Same seed → identical output (P4):
    GeneratorParams p;
    p.type = GeneratorType::Impact;
    p.durationSeconds = 0.1f;
    p.seed = 123;
    Sound a, b;
    CHECK(SoundGenerator::generate(p, a));
    CHECK(SoundGenerator::generate(p, b));
    CHECK(a.samples.size() == b.samples.size());
    bool identical = true;
    for (std::size_t i = 0; i < a.samples.size(); ++i) {
        if (a.samples[i] != b.samples[i]) { identical = false; break; }
    }
    CHECK(identical);

    // Different seed → different output:
    p.seed = 456;
    Sound c;
    CHECK(SoundGenerator::generate(p, c));
    CHECK(c.samples.size() == a.samples.size());
    bool different = false;
    for (std::size_t i = 0; i < a.samples.size(); ++i) {
        if (a.samples[i] != c.samples[i]) { different = true; break; }
    }
    CHECK(different);
}

static void testSoundGeneratorTypes() {
    // Impact:
    auto impact = SoundGenerator::impact(0.2f, 1500.0f, 42);
    CHECK(impact.samples.size() > 0);
    CHECK(impact.channels == 1);
    float peak = 0.0f;
    for (float s : impact.samples) peak = std::max(peak, std::abs(s));
    CHECK(peak > 0.5f && peak <= 0.81f); // normalized to 0.8

    // Tone:
    auto tone = SoundGenerator::tone(440.0f, 0.5f, 3);
    CHECK(tone.samples.size() > 0);
    peak = 0.0f;
    for (float s : tone.samples) peak = std::max(peak, std::abs(s));
    CHECK(peak > 0.3f && peak <= 0.81f);

    // Noise:
    auto noise = SoundGenerator::noise(1.0f, 800.0f, 42);
    CHECK(noise.samples.size() == 44100); // 1s at 44100 Hz mono

    // Melody:
    auto melody = SoundGenerator::melody(120.0f, 2, 60);
    CHECK(melody.samples.size() > 0);
    CHECK(melody.durationSeconds() > 1.0f);

    // Ambience:
    auto amb = SoundGenerator::ambience(5.0f, 42);
    CHECK(amb.samples.size() == 5 * 44100);

    // Invalid params:
    GeneratorParams bad;
    bad.durationSeconds = -1.0f;
    Sound dummy;
    CHECK(!SoundGenerator::generate(bad, dummy));
}

static void testAudioEngine() {
    AudioEngine engine;

    // Starts with NullDevice fallback:
    CHECK(engine.start(nullptr, 44100, 2));
    CHECK(engine.isRunning());

    // Add a generated sound:
    auto snd = SoundGenerator::tone(440.0f, 0.1f, 2);
    auto id = engine.addSound(std::move(snd));
    CHECK(id != 0);
    CHECK(engine.sound(id) != nullptr);
    CHECK(engine.sound(0) == nullptr);
    CHECK(engine.sound(999) == nullptr);

    // Play it:
    PlaySettings ps;
    ps.gain = 0.5f;
    ps.bus = Bus::Effects;
    auto handle = engine.play(id, ps);
    CHECK(handle.valid());

    engine.update(0.016f);
    CHECK(engine.voiceCount() == 1);

    // Stop it:
    CHECK(engine.stop(handle));
    engine.update(0.016f);
    CHECK(engine.voiceCount() == 0);

    // 3D audio distance attenuation:
    auto snd2 = SoundGenerator::tone(880.0f, 1.0f, 1);
    auto id2 = engine.addSound(std::move(snd2));
    PlaySettings ps3d;
    ps3d.is3D = true;
    ps3d.position = {10.0f, 0.0f, 0.0f};
    ps3d.minDistance = 1.0f;
    ps3d.maxDistance = 100.0f;
    ps3d.gain = 1.0f;

    Listener listener;
    listener.position = {0, 0, 0};
    engine.setListener(listener);

    auto h3d = engine.play(id2, ps3d);
    engine.update(0.016f);
    CHECK(engine.voiceCount() == 1);

    // Voice limits:
    VoiceLimits limits;
    limits.maxVoices = 3;
    engine.setVoiceLimits(limits);

    // Play 5 sounds, only 3 should remain:
    std::vector<SoundHandle> handles;
    for (int i = 0; i < 5; ++i) {
        PlaySettings p;
        p.gain = 0.1f * static_cast<float>(i + 1); // increasing gain
        handles.push_back(engine.play(id, p));
    }
    engine.update(0.016f);
    CHECK(engine.voiceCount() <= 3);

    // Cleanup:
    for (auto& h : handles) engine.stop(h);
    engine.stop(h3d);
    engine.update(0.016f);
    engine.stop();
    CHECK(!engine.isRunning());
}

static void testMixerBusGains() {
    Mixer mixer;
    mixer.setBus(Bus::Music, 0.0f, true);

    float samples[2] = {1.0f, 1.0f};
    AudioBuffer in;
    in.samples = samples;
    in.frames = 1;
    in.channels = 1;
    in.gain = 1.0f;
    in.bus = Bus::Music;

    float out[2] = {0, 0};
    float peak = mixer.mix(&in, 1, out, 1, 2);
    CHECK(peak == 0.0f); // muted music bus

    // Unmute but keep gain 0:
    mixer.setBus(Bus::Music, 0.0f, false);
    peak = mixer.mix(&in, 1, out, 1, 2);
    CHECK(peak == 0.0f); // zero gain

    // Set gain to 0.5:
    mixer.setBus(Bus::Music, 0.5f);
    peak = mixer.mix(&in, 1, out, 1, 2);
    CHECK(peak > 0.4f && peak < 0.6f);
}

static void testWavDecoder() {
    // Build a minimal 16-bit PCM mono WAV in memory:
    // 4 frames of a simple ramp: 0, 0.25, 0.5, 0.75 (as int16)
    const unsigned sampleRate = 8000;
    const unsigned channels = 1;
    const std::uint16_t bits = 16;
    const std::size_t dataBytes = 4 * channels * (bits / 8);
    const std::int16_t pcm[4] = {0, 8192, 16384, 24576}; // ~0, 0.25, 0.5, 0.75

    std::vector<std::uint8_t> wav;
    auto append = [&](const void* p, std::size_t n) {
        const auto* b = static_cast<const std::uint8_t*>(p);
        wav.insert(wav.end(), b, b + n);
    };
    auto appendStr = [&](const char* s) { append(s, 4); };
    auto appendU32 = [&](std::uint32_t v) { append(&v, 4); };
    auto appendU16 = [&](std::uint16_t v) { append(&v, 2); };

    const std::uint32_t fmtSize = 16;
    const std::uint32_t riffSize = 4 + (8 + fmtSize) + (8 + static_cast<std::uint32_t>(dataBytes));
    appendStr("RIFF"); appendU32(riffSize); appendStr("WAVE");
    appendStr("fmt "); appendU32(fmtSize);
    appendU16(1); // PCM
    appendU16(static_cast<std::uint16_t>(channels));
    appendU32(sampleRate);
    appendU32(sampleRate * channels * (bits / 8)); // byte rate
    appendU16(static_cast<std::uint16_t>(channels * (bits / 8))); // block align
    appendU16(bits);
    appendStr("data"); appendU32(static_cast<std::uint32_t>(dataBytes));
    append(pcm, dataBytes);

    Sound snd;
    CHECK(decodeWavMemory(wav, sampleRate, snd));
    CHECK(snd.sampleRate == sampleRate);
    CHECK(snd.channels == 1);
    CHECK(snd.samples.size() == 4);
    CHECK(std::abs(snd.samples[0] - 0.0f) < 0.001f);
    CHECK(std::abs(snd.samples[1] - 0.25f) < 0.01f);
    CHECK(std::abs(snd.samples[2] - 0.5f) < 0.01f);
    CHECK(std::abs(snd.samples[3] - 0.75f) < 0.01f);

    // Resampling to 16000 Hz should double the frame count:
    Sound resampled;
    CHECK(decodeWavMemory(wav, 16000, resampled));
    CHECK(resampled.sampleRate == 16000);
    CHECK(resampled.samples.size() == 8);

    // Invalid data:
    std::vector<std::uint8_t> garbage = {0x00, 0x01, 0x02};
    Sound dummy;
    CHECK(!decodeWavMemory(garbage, sampleRate, dummy));

    // Empty:
    CHECK(!decodeWavMemory({}, sampleRate, dummy));
}

static void testOcclusion() {
    AudioEngine engine;
    CHECK(engine.start(nullptr, 44100, 2));

    auto snd = SoundGenerator::tone(440.0f, 1.0f, 1);
    auto id = engine.addSound(std::move(snd));

    Listener listener;
    listener.position = {0, 0, 0};
    engine.setListener(listener);

    PlaySettings ps;
    ps.is3D = true;
    ps.position = {5.0f, 0.0f, 0.0f};
    ps.minDistance = 1.0f;
    ps.maxDistance = 100.0f;
    ps.gain = 1.0f;
    ps.occlusion = 0.0f;

    auto h = engine.play(id, ps);
    engine.update(0.016f);
    CHECK(engine.voiceCount() == 1);

    // No occlusion: gain should be > 0 (distance attenuation only)
    // With occlusion = 1.0: gain should drop significantly
    CHECK(engine.setOcclusion(h, 1.0f));
    engine.update(0.016f);
    CHECK(engine.voiceCount() == 1);

    // Clamp: occlusion > 1 should be clamped to 1
    CHECK(engine.setOcclusion(h, 5.0f));
    engine.update(0.016f);

    engine.stop(h);
    engine.update(0.016f);
    engine.stop();
}

static void testLatencyMeasurement() {
    AudioEngine engine;
    CHECK(engine.start(nullptr, 44100, 2));
    CHECK(engine.latencyMs() < 0.0f); // no measurement yet

    CHECK(engine.measureLatency());
    // Simulate audio callbacks via update (NullDevice pump is not automatic,
    // but the engine records the latency on the next audioCallback invocation).
    // In headless mode we can't trigger the callback directly, so just verify
    // the API doesn't crash.
    engine.update(0.016f);

    engine.stop();
    CHECK(!engine.isRunning());
}

int main() {
    testNullDevice();
    testMixer();
    testSoundGeneratorDeterminism();
    testSoundGeneratorTypes();
    testAudioEngine();
    testMixerBusGains();
    testWavDecoder();
    testOcclusion();
    testLatencyMeasurement();

    if (failures == 0) {
        std::printf("All audio tests passed.\n");
        return 0;
    }
    std::fprintf(stderr, "%d audio test(s) failed.\n", failures);
    return 1;
}

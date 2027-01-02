#include <fuhgame/audio/device.hpp>
#include <fuhgame/audio/mixer.hpp>
#include <fuhgame/audio/sound.hpp>
#include <fuhgame/audio/sound_generator.hpp>
#include <fuhgame/audio/wav_decoder.hpp>
#include <fuhgame/audio/ogg_decoder.hpp>
#include <fuhgame/audio/audio_events.hpp>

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

// The engine keeps 16 bits per sample: half the memory, nothing audible lost, no peak cut off.
static void testStoredSound() {
    for (const float level : {0.001f, 0.5f, 1.4f}) { // very quiet, usual, above full scale as decoded OGG files are
        Sound tone = SoundGenerator::tone(440.0f, 0.25f, 2);
        float peak = 0.0f, wrong = 0.0f;
        for (float& v : tone.samples) v *= level, peak = std::max(peak, std::fabs(v));
        const StoredSound stored(tone);
        CHECK(stored.samples.size() == tone.samples.size() && stored.channels == tone.channels && stored.sampleRate == tone.sampleRate);
        CHECK(std::fabs(stored.durationSeconds() - tone.durationSeconds()) < 1e-6f);
        for (std::size_t i = 0; i < tone.samples.size(); ++i)
            wrong = std::max(wrong, std::fabs(float(stored.samples[i]) * stored.scale / 32767.0f - tone.samples[i]));
        CHECK(peak > 0.0f && wrong < peak * 2e-5f); // -94 dB below the sound itself
    }
    Sound odd;
    odd.samples = {0.0f, std::nanf(""), 0.5f, -1.0f, INFINITY};
    const StoredSound cleaned(odd);
    CHECK(cleaned.samples[1] == 0 && cleaned.samples[3] == -32767 && cleaned.samples[4] == 0);
    CHECK(StoredSound(Sound{}).durationSeconds() == 0.0f);
    Sound silent;
    silent.samples.assign(16, 0.0f);
    CHECK(StoredSound(silent).samples == std::vector<std::int16_t>(16, 0));

    // What comes out is what went in, also through the mixer.
    NullDevice device;
    AudioEngine engine;
    CHECK(engine.start(&device, 44100, 1));
    Sound ramp;
    for (int i = 0; i < 256; ++i) ramp.samples.push_back(float(i - 128) / 256.0f);
    const auto id = engine.addSound(ramp);
    CHECK(engine.soundBytes() == 512);
    engine.play(id);
    engine.update(0.016f);
    std::vector<float> out(256, 0.0f);
    engine.renderBlock(out.data(), out.size(), 1);
    float wrong = 0.0f;
    for (std::size_t i = 0; i < out.size(); ++i) wrong = std::max(wrong, std::fabs(out[i] - ramp.samples[i]));
    CHECK(wrong < 1e-4f);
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

static void testAudioEvents() {
    AudioEngine engine;
    CHECK(engine.start(nullptr, 44100, 2));

    // Create two variant sounds:
    auto s1 = SoundGenerator::tone(440.0f, 0.1f, 1);
    auto s2 = SoundGenerator::tone(880.0f, 0.1f, 1);
    auto id1 = engine.addSound(std::move(s1));
    auto id2 = engine.addSound(std::move(s2));

    AudioBank bank;
    AudioEvent ev;
    ev.name = "treffer";
    ev.cooldownSeconds = 0.1f;
    ev.bus = Bus::Effects;
    ev.variants.push_back({id1, 0.9f, 1.1f, 0.8f, 1.0f});
    ev.variants.push_back({id2, 0.95f, 1.05f, 0.9f, 1.0f});
    CHECK(bank.add(std::move(ev)));
    CHECK(bank.size() == 1);

    // Empty event rejected:
    AudioEvent empty;
    empty.name = "leer";
    CHECK(!bank.add(std::move(empty)));

    // Play event:
    auto h1 = bank.play(engine, "treffer", 42);
    CHECK(h1.valid());
    engine.update(0.016f);
    CHECK(engine.voiceCount() == 1);

    // Cooldown: immediate second play should fail:
    auto h2 = bank.play(engine, "treffer", 43);
    CHECK(!h2.valid());

    // After cooldown expires, play again:
    bank.update(0.2f); // > 0.1s cooldown
    auto h3 = bank.play(engine, "treffer", 44);
    CHECK(h3.valid());

    // Unknown event:
    CHECK(!bank.play(engine, "unbekannt", 0).valid());

    // Determinism: same seed → same variant/pitch:
    bank.resetCooldowns();
    auto h4a = bank.play(engine, "treffer", 100);
    engine.update(0.016f);
    engine.stop(h4a);
    bank.resetCooldowns();
    bank.update(0.2f);
    auto h4b = bank.play(engine, "treffer", 100);
    CHECK(h4a.valid() && h4b.valid());

    // playAt (3D):
    bank.resetCooldowns();
    bank.update(0.2f);
    auto h5 = bank.playAt(engine, "treffer", {5.0f, 0.0f, 0.0f}, 55);
    CHECK(h5.valid());

    // names():
    auto names = bank.names();
    CHECK(names.size() == 1);
    CHECK(names[0] == "treffer");

    // remove:
    CHECK(bank.remove("treffer"));
    CHECK(bank.size() == 0);
    CHECK(!bank.remove("treffer"));

    engine.stop();
}

static void testVoiceClock() { // a voice of a cutscene: where it is, held, going on
    NullDevice device;
    AudioEngine engine;
    CHECK(engine.start(&device));
    Sound sound;
    sound.sampleRate = 22050; // not that of the device
    sound.channels = 1;
    sound.samples.assign(22050, 0.5f);
    const auto handle = engine.play(engine.addSound(sound));
    CHECK(engine.seconds(handle) < 0.0);
    engine.update(0.0f);
    std::vector<float> out(4410 * 2);
    engine.renderBlock(out.data(), 4410, 2);
    CHECK(std::abs(engine.seconds(handle) - 0.1) < 1e-3);
    engine.setPaused(handle, true);
    engine.update(0.0f);
    engine.renderBlock(out.data(), 4410, 2);
    CHECK(std::abs(engine.seconds(handle) - 0.1) < 1e-3 && engine.isPlaying(handle) && out[100] == 0.0f);
    engine.setPaused(handle, false);
    engine.update(0.0f);
    for (int i = 0; i < 10; ++i) engine.renderBlock(out.data(), 4410, 2);
    CHECK(engine.seconds(handle) < 0.0);
    engine.stop();
}

static void testMixerEffects() {
    Mixer mixer;
    mixer.reset();

    // --- Ducking: Music ducks when Voice plays ---
    BusEffects fx;
    fx.duckingEnabled = true;
    fx.duckTarget = Bus::Voice;
    fx.duckAmount = 0.8f;
    fx.duckAttack = 0.001f;
    fx.duckRelease = 0.001f;
    mixer.setBusEffects(Bus::Music, fx);

    // Voice signal (loud):
    float voiceSamples[256];
    for (auto& s : voiceSamples) s = 0.5f;
    AudioBuffer voiceIn;
    voiceIn.samples = voiceSamples;
    voiceIn.frames = 128;
    voiceIn.channels = 1;
    voiceIn.gain = 1.0f;
    voiceIn.bus = Bus::Voice;

    // Music signal (constant):
    float musicSamples[256];
    for (auto& s : musicSamples) s = 0.5f;
    AudioBuffer musicIn;
    musicIn.samples = musicSamples;
    musicIn.frames = 128;
    musicIn.channels = 1;
    musicIn.gain = 1.0f;
    musicIn.bus = Bus::Music;

    AudioBuffer inputs[2] = {musicIn, voiceIn};
    float output[256] = {};

    // With voice active, music should be ducked:
    float peak1 = mixer.mix(inputs, 2, output, 128, 1, 44100);
    CHECK(peak1 > 0.0f);
    // Music contribution should be reduced: output ≈ voice + music*(1-0.8)
    // voice = 0.5, music ducked = 0.5*0.2 = 0.1, total ≈ 0.6
    // (plus master gain 1.0)

    // Without voice, music should be full:
    mixer.reset();
    mixer.setBusEffects(Bus::Music, fx);
    AudioBuffer soloInputs[1] = {musicIn};
    float output2[256] = {};
    float peak2 = mixer.mix(soloInputs, 1, output2, 128, 1, 44100);
    CHECK(std::abs(peak2 - 0.5f) < 0.05f); // full music, no duck

    // The attack is as long as it says, whatever the block, and it glides: no steps. Switched off it comes back softly.
    for (const std::size_t block : {64u, 1024u}) {
        mixer.reset();
        fx.duckAmount = 0.5f, fx.duckAttack = 0.1f, fx.duckRelease = 0.1f;
        mixer.setBusEffects(Bus::Music, fx);
        std::vector<float> tone(block, 0.5f), out(block);
        AudioBuffer music = musicIn, voice = voiceIn;
        music.samples = voice.samples = tone.data(), music.frames = voice.frames = block;
        const AudioBuffer both[2] = {music, voice};
        float before = 1.0f, step = 0.0f;
        std::size_t frames = 0;
        for (; frames < 44100 && before > 0.7501f; frames += block) {
            mixer.mix(both, 2, out.data(), block, 1, 44100);
            for (const float v : out) step = std::max(step, std::abs(before - v)), before = v;
        }
        CHECK(frames >= 44100 / 20 - block && frames <= 44100 / 20 + 2 * block); // half the way in half the time
        CHECK(step < 0.001f);
        fx.duckingEnabled = false;
        mixer.setBusEffects(Bus::Music, fx);
        mixer.mix(&music, 1, out.data(), block, 1, 44100);
        CHECK(out.front() < 0.26f);
        for (int i = 0; i < 200; ++i) mixer.mix(&music, 1, out.data(), block, 1, 44100);
        CHECK(std::abs(out.back() - 0.5f) < 1e-3f);
        fx.duckingEnabled = true;
    }
    fx.duckAmount = 0.8f, fx.duckAttack = fx.duckRelease = 0.001f;

    // --- Lowpass: high frequency attenuated ---
    mixer.reset();
    BusEffects lpFx;
    lpFx.lowpassEnabled = true;
    lpFx.lowpassCutoffHz = 100.0f; // very low cutoff
    mixer.setBusEffects(Bus::Effects, lpFx);

    // Alternating signal (high frequency):
    float hfSamples[256];
    for (int i = 0; i < 128; ++i) hfSamples[i] = (i % 2 == 0) ? 0.8f : -0.8f;
    AudioBuffer hfIn;
    hfIn.samples = hfSamples;
    hfIn.frames = 128;
    hfIn.channels = 1;
    hfIn.gain = 1.0f;
    hfIn.bus = Bus::Effects;

    AudioBuffer lpInputs[1] = {hfIn};
    float lpOut[256] = {};
    float lpPeak = mixer.mix(lpInputs, 1, lpOut, 128, 1, 44100);
    // Lowpass should heavily attenuate alternating signal:
    CHECK(lpPeak < 0.3f);

    // --- Hall: adds tail ---
    mixer.reset();
    BusEffects hallFx;
    hallFx.hallEnabled = true;
    hallFx.hallDelaySeconds = 0.001f; // ~44 frames at 44100 Hz
    hallFx.hallFeedback = 0.5f;
    hallFx.hallMix = 0.5f;
    mixer.setBusEffects(Bus::Effects, hallFx);

    // Short impulse:
    float impSamples[256] = {};
    impSamples[0] = 1.0f;
    AudioBuffer impIn;
    impIn.samples = impSamples;
    impIn.frames = 256;
    impIn.channels = 1;
    impIn.gain = 1.0f;
    impIn.bus = Bus::Effects;

    AudioBuffer hallInputs[1] = {impIn};
    float hallOut[256] = {};
    mixer.mix(hallInputs, 1, hallOut, 256, 1, 44100);
    // Hall should produce non-zero samples after the impulse (delay ~44 frames):
    float tailEnergy = 0.0f;
    for (int i = 50; i < 256; ++i) tailEnergy += std::abs(hallOut[i]);
    CHECK(tailEnergy > 0.0f);

    mixer.reset();
}

static void testOggDecoderAvailability() {
    // Just verify the API doesn't crash; actual OGG decoding needs a real file.
    bool avail = oggDecoderAvailable();
    (void)avail;
    Sound dummy;
    CHECK(!decodeOggMemory({}, 44100, dummy));
}

int main() {
    testNullDevice();
    testMixer();
    testSoundGeneratorDeterminism();
    testSoundGeneratorTypes();
    testStoredSound();
    testAudioEngine();
    testMixerBusGains();
    testWavDecoder();
    testOcclusion();
    testLatencyMeasurement();
    testAudioEvents();
    testVoiceClock();
    testMixerEffects();
    testOggDecoderAvailability();

    if (failures == 0) {
        std::printf("All audio tests passed.\n");
        return 0;
    }
    std::fprintf(stderr, "%d audio test(s) failed.\n", failures);
    return 1;
}

#pragma once

#include <fuhgame/audio/sound.hpp>

#include <cstdint>
#include <vector>

namespace fuhgame::audio {

/// Types of procedurally generated sounds. Each maps to a synthesis method
/// in SoundGenerator.
enum class GeneratorType {
    /// Short percussive burst (impact, click, explosion). Uses filtered noise
    /// with fast decay envelope.
    Impact,
    /// Pitched tone with harmonic overtones (beep, chime, synth note).
    Tone,
    /// Continuous filtered noise (rain, wind, fire crackle).
    Noise,
    /// Simple melodic sequence (music loop). Uses Tone synthesis with a scale.
    Melody,
    /// Environmental ambience: mix of Noise + occasional Tone events
    /// (birds, distant wind). For 3D world-bound sources (AUD-5).
    Ambience,
    // --- World sounds (AUD-5). The first four are seamless loops: the last sample
    // flows into the first without a click (circular filtering, wrapped events).
    /// Rain loop: hiss bed + droplets; `intensity` sets the droplet density (light .. downpour).
    Rain,
    /// Wind loop: gusting low rumble plus a slowly wandering whistle band.
    Wind,
    /// Fire loop: flickering rumble, hiss and random crackles/pops.
    Fire,
    /// Water loop: murmuring bed plus rising bubbles; `intensity` 0 = brook .. 1 = waterfall.
    Water,
    /// One-shot thunder: crack (near only) + rolling rumble, darker and longer with `distanceMeters`.
    Thunder,
    /// Loop of sparse bird phrases (chirps with vibrato); `intensity` sets how busy it is.
    Birds,
    /// Loop of a cricket chorus (pulsed 4-5 kHz chirps), the night counterpart of Birds.
    Crickets
};

/// Parameters for the sound generator. All fields have sensible defaults.
struct GeneratorParams {
    GeneratorType type = GeneratorType::Tone;
    unsigned sampleRate = 44100;
    unsigned channels = 1;
    float durationSeconds = 1.0f;

    // Tone / Melody:
    float baseFrequency = 440.0f; ///< Hz
    float frequencySweep = 0.0f;  ///< Hz added over duration (chirp)
    int harmonics = 4;             ///< number of overtones (1 = pure sine)
    float harmonicDecay = 0.5f;   ///< amplitude falloff per harmonic

    // Impact / Noise:
    float decaySeconds = 0.3f;    ///< envelope decay time
    float noiseLowpass = 2000.0f; ///< Hz, simple one-pole lowpass cutoff
    uint64_t seed = 42;            ///< deterministic RNG seed

    // Melody:
    int notesPerBar = 4;
    float tempoBpm = 120.0f;
    int scaleRoot = 0;             ///< MIDI note offset
    int scalePattern = 0;          ///< index into common scales (0=major, 1=minor, 2=pentatonic)

    // Ambience:
    float eventProbability = 0.1f; ///< chance of a Tone event per second

    // World sounds (Rain, Wind, Fire, Water, Thunder, Birds, Crickets):
    float intensity = 0.5f;        ///< 0..1: density/heaviness of the texture (meaning per type, see GeneratorType)
    float distanceMeters = 500.0f; ///< Thunder: distance of the strike (darker, longer, quieter crack when far)
    /// Peak the result is normalised to (0 = leave as generated). Impact/Tone/... keep 0.8.
    float normalizePeak = 0.8f;
};

/// Procedural sound generator: creates Sound objects without asset files.
/// Deterministic for a given seed (P4). Used for tests, prototypes, UI sounds
/// and as fallback when no audio assets exist.
class SoundGenerator {
public:
    /// Generates a sound into `out`. Returns false if parameters are invalid
    /// (e.g. duration <= 0, sampleRate == 0).
    static bool generate(const GeneratorParams& params, Sound& out);

    /// Convenience: generate an impact sound (short noise burst).
    static Sound impact(float durationSeconds = 0.2f, float lowpassHz = 1500.0f,
                        uint64_t seed = 42, unsigned sampleRate = 44100);

    /// Convenience: generate a tone (sine + harmonics with decay).
    static Sound tone(float frequencyHz = 440.0f, float durationSeconds = 0.5f,
                      int harmonics = 3, unsigned sampleRate = 44100);

    /// Convenience: generate filtered noise (rain/wind-like).
    static Sound noise(float durationSeconds = 2.0f, float lowpassHz = 800.0f,
                       uint64_t seed = 42, unsigned sampleRate = 44100);

    /// Convenience: generate a short melody loop.
    static Sound melody(float bpm = 120.0f, int bars = 2, int rootMidi = 60,
                        unsigned sampleRate = 44100);

    /// Convenience: generate ambience (noise bed + sparse events).
    static Sound ambience(float durationSeconds = 10.0f, uint64_t seed = 42,
                          unsigned sampleRate = 44100);

    // --- World sounds (AUD-5): all deterministic per seed, mono unless noted.
    /// Seamless rain loop (stereo, decorrelated channels). intensity 0.. light drizzle, 1 = downpour.
    static Sound rain(float intensity, float durationSeconds = 4.0f, uint64_t seed = 42,
                      unsigned sampleRate = 22050);
    /// Seamless wind loop (stereo). intensity 0 = breeze, 1 = gale.
    static Sound wind(float intensity, float durationSeconds = 6.0f, uint64_t seed = 42,
                      unsigned sampleRate = 22050);
    /// Seamless fire loop (mono, it is a point source). intensity 0 = embers, 1 = bonfire.
    static Sound fire(float intensity, float durationSeconds = 4.0f, uint64_t seed = 42,
                      unsigned sampleRate = 22050);
    /// Seamless water loop (mono). intensity 0 = brook, 1 = waterfall.
    static Sound water(float intensity, float durationSeconds = 4.0f, uint64_t seed = 42,
                       unsigned sampleRate = 22050);
    /// One-shot thunder at `distanceMeters` (mono). Longer and darker the farther away.
    static Sound thunder(float distanceMeters, float durationSeconds = 6.0f, uint64_t seed = 42,
                         unsigned sampleRate = 22050);
    /// Seamless bird phrases loop (mono).
    static Sound birds(float intensity = 0.5f, float durationSeconds = 10.0f, uint64_t seed = 42,
                       unsigned sampleRate = 22050);
    /// Seamless cricket chorus loop (mono).
    static Sound crickets(float intensity = 0.5f, float durationSeconds = 8.0f, uint64_t seed = 42,
                          unsigned sampleRate = 22050);
};

} // namespace fuhgame::audio

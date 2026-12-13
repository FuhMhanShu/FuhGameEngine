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
    Ambience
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
};

} // namespace fuhgame::audio

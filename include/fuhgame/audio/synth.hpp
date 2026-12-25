#pragma once

/// @file synth.hpp
/// @brief Sounds and music from a short description (a "recipe" in a .sound.json): layers of waves, noise, strings,
/// metal, wood and voices, or notes for instruments. Deterministic per seed, no files, no graphics context.
/// Format and examples: docs/concepts/audio-erzeugen.md.

#include <fuhgame/audio/sound.hpp>
#include <fuhglgraphics/io/json.hpp>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace fuhgame::audio {

/// A value over time: (seconds, value) points, straight lines between them. Empty = not set.
struct SynthCurve {
    std::vector<std::pair<float, float>> points;
    bool empty() const noexcept { return points.empty(); }
    float at(float seconds) const noexcept;
    float highest() const noexcept;
};

enum class SynthWave { Sine, Triangle, Saw, Square, Noise, Pluck, Bell, Metal, Wood, Drum, Voice, Grains };

struct SynthLayer {
    SynthWave wave = SynthWave::Sine;
    float start = 0.f, seconds = 0.5f, gain = 1.f, pan = 0.f; ///< pan -1 (left) .. 1
    SynthCurve frequency{{{0.f, 440.f}}}, envelope, lowpass, highpass;
    float attack = 0.004f, decay = 0.f, release = 0.02f;  ///< seconds; decay 0 = holds
    std::vector<float> harmonics;                          ///< of a sine: level of partial 1, 2, 3 ...
    float vibratoHz = 5.f, vibrato = 0.f;                  ///< depth as a share of the pitch
    float tremoloHz = 5.f, tremolo = 0.f;                  ///< depth 0..1
    int voices = 1;
    float detune = 0.004f;                                 ///< spread of the voices, share of the pitch
    float drive = 0.f;
    int repeat = 1;
    float every = 0.2f, vary = 0.f;                        ///< seconds between repeats; how much each differs, 0..1
    std::string vowels = "a";                              ///< Voice: a e i o u, one after the other
    float rough = 0.3f, breath = 0.2f;                     ///< Voice
    int count = 30;                                        ///< Grains
};

struct SynthReverb { float wet = 0.f, seconds = 1.2f, damp = 4000.f; };

struct SynthRecipe {
    float seconds = 1.f, peak = 0.9f;
    bool loop = false;    ///< the end flows into the start
    std::uint64_t seed = 1;
    SynthReverb reverb;
    std::vector<SynthLayer> layers;
};

struct MusicNote { float beat = 0.f, beats = 1.f; int pitch = 60; }; ///< MIDI number
struct MusicTrack {
    std::string instrument = "lute";
    std::vector<MusicNote> notes;
    float gain = 0.5f, pan = 0.f, reverb = 0.3f;
    SynthCurve lowpass; ///< darker than the instrument is
};
/// Always a loop: what rings on past the end sounds at the start.
struct MusicRecipe {
    float bpm = 100.f, beats = 32.f, peak = 0.8f;
    std::uint64_t seed = 1;
    SynthReverb reverb{1.f, 2.f, 4000.f};
    std::vector<MusicTrack> tracks;
};

/// Names of the instruments a track may use.
const std::vector<std::string>& musicInstruments();

/// Strict: unknown fields and values out of range fail with a message that names the place.
bool parseSynth(const fuhglgraphics::io::Json& recipe, SynthRecipe& output, std::string& error);
bool parseMusic(const fuhglgraphics::io::Json& recipe, MusicRecipe& output, std::string& error);

/// Stereo when a layer has a pan or there is reverb, else mono.
Sound renderSynth(const SynthRecipe& recipe, unsigned sampleRate = 44100);
Sound renderMusic(const MusicRecipe& recipe, unsigned sampleRate = 44100);

/// What a sound is like, for tools and AI models that cannot listen.
struct SoundReport {
    float seconds = 0.f, peak = 0.f;
    float loudness = -100.f;    ///< RMS in dB of the loudest 0.4 s
    float brightness = 0.f;     ///< Hz: where the energy lies; a drum about 100, a voice 500, metal 4000
    float low = 0.f, middle = 0.f, high = 0.f; ///< shares below 250 Hz, up to 2500 Hz and above
    float silentStart = 0.f, silentEnd = 0.f;  ///< seconds
    float seam = 0.f;           ///< jump from the last to the first sample; matters for loops
    std::vector<float> course;  ///< loudness in ten equal parts, 0..1 of the loudest
};
SoundReport measureSound(const Sound& sound);

} // namespace fuhgame::audio

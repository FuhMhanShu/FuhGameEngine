#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace fuhgame::audio {

/// Mixer buses (AUD-3). Order is stable; index into Mixer::bus().
enum class Bus : std::size_t {
    Master = 0,
    Music,
    Effects,
    Voice,
    Ambient,
    Count
};

inline constexpr std::size_t busCount() {
    return static_cast<std::size_t>(Bus::Count);
}

inline const char* busName(Bus bus) {
    switch (bus) {
        case Bus::Master:  return "master";
        case Bus::Music:   return "music";
        case Bus::Effects: return "effects";
        case Bus::Voice:   return "voice";
        case Bus::Ambient: return "ambient";
        default:           return "unknown";
    }
}

/// Per-bus settings: linear gain (0 = silent, 1 = unity) and mute flag.
struct BusSettings {
    float gain = 1.0f;
    bool muted = false;
};

/// Per-bus audio effects (AUD-3): ducking, lowpass filter and a simple
/// feedback-delay hall. All are optional and default to off/identity.
struct BusEffects {
    // Ducking: when `duckTarget` bus has signal, this bus is attenuated by
    // up to `duckAmount` (0..1). E.g. Music ducks when Voice plays.
    bool duckingEnabled = false;
    Bus duckTarget = Bus::Voice;
    float duckAmount = 0.7f;       ///< max attenuation (0..1)
    float duckAttack = 0.01f;      ///< seconds to reach full duck
    float duckRelease = 0.2f;      ///< seconds to recover

    // Lowpass: simple one-pole filter, cutoff in Hz.
    bool lowpassEnabled = false;
    float lowpassCutoffHz = 2000.0f;

    // Hall: simple feedback delay (mono, applied per channel).
    bool hallEnabled = false;
    float hallDelaySeconds = 0.08f;
    float hallFeedback = 0.3f;     ///< 0..0.95
    float hallMix = 0.2f;          ///< wet/dry mix 0..1
};

/// A mono or stereo audio buffer that the mixer sums into the output.
/// `frames` is the number of sample frames; `channels` is 1 or 2.
/// `gain` is a per-source linear multiplier applied before the bus gain.
struct AudioBuffer {
    const float* samples = nullptr; ///< interleaved, frames * channels floats
    std::size_t frames = 0;
    unsigned channels = 1;
    float gain = 1.0f;
    Bus bus = Bus::Effects;
};

/// Mixer: sums AudioBuffers into an output frame buffer, applying per-bus
/// gain and mute. The master bus is always applied last. Thread-safe for
/// single-producer (audio thread) / single-consumer (game thread) usage when
/// the caller locks externally; the mixer itself is not internally locked.
class Mixer {
public:
    Mixer();

    /// Sets the gain (clamped to 0..10) and mute for a bus.
    void setBus(Bus bus, float gain, bool muted = false);
    BusSettings bus(Bus bus) const;

    /// Sets the effects for a bus.
    void setBusEffects(Bus bus, const BusEffects& effects);
    BusEffects busEffects(Bus bus) const;

    /// Convenience: set gain for a bus by name (e.g. "music"). Returns false
    /// for unknown names.
    bool setBusByName(const std::string& name, float gain, bool muted = false);

    /// Master gain convenience.
    void setMasterGain(float gain);
    float masterGain() const { return buses_[0].settings.gain; }

    /// Mixes `inputs` into `output` (interleaved float, `frameCount` frames,
    /// `outChannels` channels). Clears output first. Applies per-bus effects
    /// (ducking, lowpass, hall). Returns the peak sample value (0..inf).
    /// `sampleRate` is needed for filter/delay state; pass the device rate.
    float mix(const AudioBuffer* inputs, std::size_t inputCount,
              float* output, std::size_t frameCount, unsigned outChannels,
              unsigned sampleRate = 44100);

    /// Resets all buses to defaults (gain 1, not muted, effects off).
    void reset();

private:
    struct BusState {
        BusSettings settings;
        BusEffects effects;
        // Ducking envelope state:
        float duckLevel = 0.0f; // how much is taken away now, 0..1
        // Lowpass state (per channel, max 8):
        float lpState[8] = {};
        // Hall delay line (per channel, ring buffer):
        static constexpr std::size_t maxDelay = 4096;
        float delay[8][maxDelay] = {};
        std::size_t delayPos = 0;
    };

    std::array<BusState, busCount()> buses_{};

    void applyLowpass(BusState& state, Bus bus, float* samples,
                      std::size_t frameCount, unsigned channels,
                      unsigned sampleRate);
    void applyHall(BusState& state, float* samples,
                   std::size_t frameCount, unsigned channels,
                   unsigned sampleRate);
    float computeDuckLevel(BusState& state, Bus targetBus,
                           const float* mixed, std::size_t frameCount,
                           unsigned channels, float sampleRate, float dt);
};

} // namespace fuhgame::audio

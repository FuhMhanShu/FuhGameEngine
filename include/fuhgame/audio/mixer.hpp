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

    /// Convenience: set gain for a bus by name (e.g. "music"). Returns false
    /// for unknown names.
    bool setBusByName(const std::string& name, float gain, bool muted = false);

    /// Master gain convenience.
    void setMasterGain(float gain);
    float masterGain() const { return buses_[0].gain; }

    /// Mixes `inputs` into `output` (interleaved float, `frameCount` frames,
    /// `outChannels` channels). Clears output first. Returns the peak sample
    /// value (0..inf) for metering.
    float mix(const AudioBuffer* inputs, std::size_t inputCount,
              float* output, std::size_t frameCount, unsigned outChannels);

    /// Resets all buses to defaults (gain 1, not muted).
    void reset();

private:
    std::array<BusSettings, busCount()> buses_{};
};

} // namespace fuhgame::audio

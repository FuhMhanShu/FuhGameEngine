#pragma once

#include <fuhgame/audio/device.hpp>
#include <fuhgame/audio/mixer.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace fuhgame::audio {

/// A decoded audio asset: interleaved float samples in memory.
/// Loaded from WAV (PCM) or generated procedurally (AUD-2).
struct Sound {
    std::vector<float> samples; ///< interleaved
    unsigned sampleRate = 44100;
    unsigned channels = 1;
    float durationSeconds() const {
        return samples.empty() ? 0.0f
                               : static_cast<float>(samples.size()) /
                                     static_cast<float>(channels) /
                                     static_cast<float>(sampleRate);
    }
};

/// 3D position for a sound emitter (AUD-4). Uses the same coordinate system
/// as the world (metres, Y up).
struct Vec3 {
    float x = 0, y = 0, z = 0;
};

/// Listener position/orientation for 3D audio. `forward` and `up` define
/// the listener's orientation (right = forward × up).
struct Listener {
    Vec3 position{};
    Vec3 forward{0, 0, -1};
    Vec3 up{0, 1, 0};
};

/// Settings for a playing sound instance.
struct PlaySettings {
    float gain = 1.0f;          ///< linear, multiplied with bus gain
    float pitch = 1.0f;       ///< playback rate multiplier (0.5..2.0)
    bool loop = false;
    Bus bus = Bus::Effects;
    // 3D audio (ignored for 2D sounds):
    bool is3D = false;
    Vec3 position{};
    float minDistance = 1.0f;  ///< full volume within this distance
    float maxDistance = 100.0f;///< silent beyond this distance
    float rolloff = 1.0f;      ///< distance attenuation exponent
    float occlusion = 0.0f;    ///< 0 = clear line of sight, 1 = fully occluded (AUD-4)
};

/// Handle to a playing sound. Default-constructed handle is invalid.
struct SoundHandle {
    std::uint32_t id = 0;
    std::uint32_t generation = 0;
    bool valid() const { return id != 0; }
    bool operator==(const SoundHandle& other) const {
        return id == other.id && generation == other.generation;
    }
};

/// Voice-management limits (AUD-6): at most `maxVoices` simultaneous sounds;
/// when exceeded, the quietest / lowest-priority voice is stolen.
struct VoiceLimits {
    std::size_t maxVoices = 48;
    std::size_t maxSources = 200; ///< total tracked sources
};

/// Audio engine: owns the device, mixer and all playing voices. Call
/// `update()` once per frame from the game thread; the device callback runs
/// on the audio thread and pulls mixed samples.
///
/// Threading model: the game thread calls play/stop/setListener/update.
/// The audio thread reads the current voice list. Voices are double-buffered
/// (command queue) so no locks are needed on the audio thread.
class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    /// Starts the output device (default 44100 Hz, stereo, float32).
    /// If no real device is available, falls back to NullDevice so the engine
    /// still works headless.
    bool start(Device* device = nullptr, unsigned sampleRate = 44100,
               unsigned channels = 2);
    void stop();
    bool isRunning() const;

    Device& device() { return *device_; }
    Mixer& mixer() { return mixer_; }

    /// Loads a WAV file from disk (PCM 16-bit or float32, mono/stereo).
    /// Returns false on failure. The sound is resampled to the device rate.
    bool loadWav(const std::string& path, Sound& out);

    /// Adds a pre-decoded sound to the engine's sound table and returns its ID.
    using SoundId = std::uint32_t;
    SoundId addSound(Sound sound);
    const Sound* sound(SoundId id) const;
    /// Swaps the samples behind `id` (hot reload of a changed sound file, AUD-7). Voices playing it go on
    /// from the same position at the new sound's rate and channel count: a loop wraps, a one-shot that is now
    /// past its end finishes. False for an unknown id or an empty sound. Like `addSound`, call it from the
    /// game thread between audio blocks (the device callback reads the sound table without a lock).
    bool replaceSound(SoundId id, Sound sound);

    /// Plays a sound. Returns an invalid handle on failure (unknown id,
    /// voice limit reached and nothing to steal).
    SoundHandle play(SoundId id, const PlaySettings& settings = {});

    /// Stops a playing sound. Returns false if the handle is stale.
    bool stop(SoundHandle handle);

    /// Renders one block exactly like the device callback would (offline rendering, tests with a
    /// `NullDevice`). Never call it while a real device is running: that one calls the same code.
    void renderBlock(float* output, std::size_t frameCount, unsigned channels) {
        audioCallback(output, frameCount, channels);
    }

    /// True while the voice behind `handle` exists (also when its play command is still queued).
    /// False once it ended, was stopped or was stolen by the voice limit (e.g. a looped sound
    /// that a caller must restart).
    bool isPlaying(SoundHandle handle) const;

    /// Sets gain/pitch/position of a playing sound.
    bool setGain(SoundHandle handle, float gain);
    bool setPitch(SoundHandle handle, float pitch);
    bool setPosition(SoundHandle handle, Vec3 position);
    bool setLoop(SoundHandle handle, bool loop);
    /// Sets occlusion factor 0..1 for a 3D sound (AUD-4). Typically driven
    /// by a collision raycast from listener to emitter.
    bool setOcclusion(SoundHandle handle, float occlusion);

    /// Listener for 3D audio (AUD-4). Call once per frame.
    void setListener(const Listener& listener);
    Listener listener() const { return listener_; }

    /// Per-frame update: processes command queue, updates 3D gains,
    /// enforces voice limits. Call from the game thread at frame rate.
    void update(float deltaSeconds);

    /// Number of currently playing voices.
    std::size_t voiceCount() const;

    /// Voice limits (AUD-6).
    void setVoiceLimits(const VoiceLimits& limits);
    VoiceLimits voiceLimits() const { return voiceLimits_; }

    /// Current output peak (for metering). Updated by the audio callback.
    float outputPeak() const { return outputPeak_; }

    /// Measured input→output latency in milliseconds (AUD-9). Updated when
    /// `measureLatency()` is called with a test signal. Returns -1 if no
    /// measurement has been taken yet.
    float latencyMs() const { return latencyMs_; }

    /// Injects a short test impulse and schedules a latency measurement on
    /// the next audio callback. The result is available via `latencyMs()`
    /// after a few frames. Returns false if the engine is not running.
    bool measureLatency();

private:
    struct Voice {
        SoundHandle handle;
        SoundId soundId = 0;
        PlaySettings settings;
        double position = 0.0;    ///< read position in source frames (advances by pitch * rate ratio)
        float currentGain = 1.0f; ///< after 3D attenuation
        float renderedGain = 1.0f;///< gain at the end of the last audio block (ramped to currentGain)
        bool started = false;     ///< false until the first audio block (no fade-in from silence)
        bool active = false;
    };

    void audioCallback(float* output, std::size_t frameCount, unsigned channels);
    float compute3DDistanceGain(const Voice& voice) const;
    void enforceVoiceLimits();

    Device* device_ = nullptr;
    std::unique_ptr<Device> ownedDevice_;
    Mixer mixer_;
    Listener listener_;
    VoiceLimits voiceLimits_;

    std::vector<Sound> sounds_;
    std::vector<Voice> voices_;
    std::uint32_t nextHandleId_ = 1;
    std::uint32_t nextGeneration_ = 1;

    // Command queue (game thread → audio thread):
    struct Command {
        enum class Type { Play, Stop, SetGain, SetPitch, SetPosition, SetLoop, SetOcclusion } type;
        SoundHandle handle;
        SoundId soundId = 0;
        PlaySettings settings;
        float floatValue = 0;
        Vec3 vecValue{};
        bool boolValue = false;
    };
    std::vector<Command> pendingCommands_;
    std::vector<Command> executingCommands_; ///< swapped on update

    float outputPeak_ = 0.0f;
    unsigned sampleRate_ = 44100;

    // Latency measurement (AUD-9):
    float latencyMs_ = -1.0f;
    bool latencyPending_ = false;
    std::uint64_t latencyStartFrame_ = 0;
    std::uint64_t audioFrameCounter_ = 0;
};

} // namespace fuhgame::audio

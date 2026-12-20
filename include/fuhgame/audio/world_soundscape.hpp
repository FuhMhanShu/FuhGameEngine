#pragma once

#include <fuhgame/audio/sound.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace fuhgame::audio {

/// Weather and time of day as the soundscape needs them (AUD-5). GL-free and independent of the
/// graphics library: `world_audio_bridge.hpp` fills it from a `WeatherSystem`.
struct WeatherAudioInput {
    float rain = 0.0f;           ///< 0..1 (WeatherParams::rainIntensity, SimInputs::rain)
    float windSpeed = 0.0f;      ///< m/s
    float storm = 0.0f;          ///< 0..1 lightning activity (WeatherParams::stormIntensity)
    float lightningFlash = 0.0f; ///< flash envelope; a rising edge over 0.5 is one strike
    float nightFactor = 0.0f;    ///< 0 = day .. 1 = night (WeatherSystem::nightFactor)
    float biomeLife = 1.0f;      ///< 0 = desert/ice .. 1 = forest/meadow: scales birds and crickets
};

/// One fire (FireSource, a burning cell cluster, a campfire prop). `id` must stay stable per fire.
struct FireEmitter {
    std::uint32_t id = 0;
    Vec3 position{};
    float loudness = 0.5f; ///< 0..1: ember (0.2) .. bonfire (1)
};

/// One water source: brook, rapids, waterfall, shore. `id` must stay stable per source.
struct WaterEmitter {
    std::uint32_t id = 0;
    Vec3 position{};
    float loudness = 0.4f;     ///< 0..1: brook (0.3) .. big waterfall (1); >= 0.6 uses the waterfall sound
    float minDistance = 2.0f;  ///< full volume within this distance (m)
    float maxDistance = 60.0f; ///< silent beyond this distance (m)
};

struct WorldSoundscapeConfig {
    unsigned sampleRate = 22050;   ///< rate the loops are synthesised at (the engine resamples on playback)
    std::uint64_t seed = 1;        ///< all sounds and the strike distances derive from it
    float speedOfSound = 343.0f;   ///< m/s: thunder arrives `distance / speedOfSound` after the flash
    Bus bus = Bus::Ambient;        ///< bus of every world sound

    // Gains (multiplied with a per-sound loudness match, so 1.0 means "same perceived level" for all).
    float masterGain = 1.0f;
    float rainGain = 0.9f, windGain = 0.8f, thunderGain = 1.0f, fireGain = 0.9f, waterGain = 0.9f;
    float birdGain = 0.55f, cricketGain = 0.45f;
    float targetRms = 0.10f;       ///< loudness every generated sound is matched to at gain 1

    // Smoothing time constants (s): the weather moves slowly, so does the sound.
    float rainSmoothing = 1.5f, windSmoothing = 0.8f, ambienceSmoothing = 4.0f;

    // Voice budget (AUD-6): only the nearest emitters get a voice.
    std::size_t maxFires = 6, maxWaters = 6;

    // Strikes without a known position are placed deterministically in this range (m).
    float thunderMinDistance = 250.0f, thunderMaxDistance = 6000.0f;
};

/// Procedural sounds of the world, bound to its state (AUD-5). Rain, wind, birds and crickets
/// are looped beds whose level follows the weather; thunder follows a flash after
/// `distance / speed of sound`; fire and water are 3D loops at their emitters. Everything is
/// generated at `build()` (deterministic per seed, no asset files) and then only gains, pitches and
/// positions change, so the per-frame cost is a handful of voice commands.
///
/// Per frame: `setWeather()` (+ `setFires()` / `setWaters()` when they change), `update(dt)`, then
/// `AudioEngine::update(dt)`. Call `build()` once after `AudioEngine::start()`; the sounds are added
/// to the engine's sound table then, never while it plays.
class WorldSoundscape {
public:
    explicit WorldSoundscape(AudioEngine& engine, const WorldSoundscapeConfig& config = {});
    ~WorldSoundscape();

    WorldSoundscape(const WorldSoundscape&) = delete;
    WorldSoundscape& operator=(const WorldSoundscape&) = delete;

    /// Generates all sounds and registers them with the engine. False when called twice.
    bool build();
    bool built() const { return built_; }

    /// Current weather. A rising flash edge over 0.5 schedules one thunder.
    void setWeather(const WeatherAudioInput& weather);
    /// Replaces the set of fires / water sources (the nearest `maxFires` / `maxWaters` get voices).
    void setFires(const std::vector<FireEmitter>& fires);
    void setWaters(const std::vector<WaterEmitter>& waters);

    /// Schedules a thunder for a strike at a known distance from the listener (e.g. from the world
    /// simulation): it is heard after `distance / speedOfSound`.
    void strike(float distanceMeters);

    /// Advances levels, thunder timers and voices. Call once per frame before `AudioEngine::update`.
    void update(float deltaSeconds);

    /// Stops every voice of the soundscape (e.g. when leaving the level).
    void stopAll();

    /// Seconds between a flash and its thunder.
    static float thunderDelaySeconds(float distanceMeters, float speedOfSound = 343.0f) {
        return distanceMeters <= 0.0f ? 0.0f : distanceMeters / speedOfSound;
    }

    // --- Introspection (tests, debug HUD) ---
    struct Levels {
        float rain = 0, wind = 0, birds = 0, crickets = 0; ///< smoothed bed levels 0..1
    };
    Levels levels() const;
    std::size_t activeFires() const { return fires_.size(); }
    std::size_t activeWaters() const { return waters_.size(); }
    std::size_t pendingThunder() const { return thunder_.size(); }
    std::size_t thunderPlayed() const { return thunderPlayed_; }
    std::size_t strikes() const { return strikes_; }
    float lastStrikeDistance() const { return lastStrikeDistance_; }

private:
    struct Loop {
        AudioEngine::SoundId id = 0;
        float base = 1.0f;  ///< loudness match of this sound
        float level = 0.0f; ///< smoothed 0..1
        float lastGain = -1.0f, lastPitch = -1.0f;
        SoundHandle handle;
    };
    struct Active {
        std::uint32_t id = 0;
        int variant = 0;
        SoundHandle handle;
        float lastGain = -1.0f;
        Vec3 lastPos{};
    };
    struct PendingThunder {
        float remaining = 0.0f;
        float distance = 0.0f;
        std::uint64_t salt = 0;
    };

    AudioEngine::SoundId addSound(Sound sound, float& baseGain);
    void driveLoop(Loop& loop, float target, float smoothing, float gainScale, float pitch, float dt);
    void stopLoop(Loop& loop);
    void playThunder(const PendingThunder& t);

    template <class Emitter, class VariantFn, class SettingsFn>
    void reconcile(std::vector<Active>& active, const std::vector<Emitter>& wanted, std::size_t maxCount,
                   const AudioEngine::SoundId* ids, VariantFn variantFor, SettingsFn settingsFor);

    AudioEngine& engine_;
    WorldSoundscapeConfig cfg_;
    bool built_ = false;

    Loop rainLight_, rainHeavy_, wind_, birds_, crickets_;
    AudioEngine::SoundId fireIds_[2]{}, waterIds_[2]{}, thunderIds_[4]{};
    float fireBase_[2]{1, 1}, waterBase_[2]{1, 1}, thunderBase_[4]{1, 1, 1, 1};
    static constexpr float kThunderDistances[4] = {300.0f, 1200.0f, 3000.0f, 6000.0f};

    WeatherAudioInput weather_;
    float prevFlash_ = 0.0f;
    std::vector<FireEmitter> wantedFires_;
    std::vector<WaterEmitter> wantedWaters_;
    std::vector<Active> fires_, waters_;
    std::vector<PendingThunder> thunder_;
    std::size_t thunderPlayed_ = 0, strikes_ = 0;
    float lastStrikeDistance_ = 0.0f;
};

} // namespace fuhgame::audio

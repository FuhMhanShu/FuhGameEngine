#pragma once

#include <fuhgame/audio/sound.hpp>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace fuhgame::audio {

/// One variant of an audio event: a sound ID plus randomisation ranges.
/// When the event fires, one variant is picked (uniformly) and its pitch/gain
/// are randomised within the given ranges (AUD-8).
struct EventVariant {
    AudioEngine::SoundId soundId = 0;
    float pitchMin = 1.0f;  ///< inclusive
    float pitchMax = 1.0f;  ///< inclusive
    float gainMin = 1.0f;
    float gainMax = 1.0f;
};

/// A named audio event with multiple variants, cooldown and bus.
struct AudioEvent {
    std::string name;              ///< e.g. "axt_treffer"
    std::vector<EventVariant> variants;
    float cooldownSeconds = 0.0f; ///< minimum time between triggers (0 = none)
    Bus bus = Bus::Effects;
    bool is3D = false;
    Vec3 position{};               ///< used when is3D
    float minDistance = 1.0f;
    float maxDistance = 100.0f;
};

/// Bank of audio events. Events are registered with `add()`, triggered via
/// `play()`. Cooldowns are tracked per event name (AUD-8).
class AudioBank {
public:
    /// Registers an event. If an event with the same name exists, it is
    /// replaced. Returns false if the event has no variants.
    bool add(AudioEvent event);

    /// Removes an event by name. Returns false if not found.
    bool remove(const std::string& name);

    /// Returns the event definition, or nullptr if not found.
    const AudioEvent* event(const std::string& name) const;

    /// Triggers an event on the given engine: picks a random variant,
    /// applies pitch/gain randomisation, respects cooldown. Returns the
    /// handle of the playing sound, or an invalid handle if the event is
    /// unknown, on cooldown, or has no variants.
    SoundHandle play(AudioEngine& engine, const std::string& name,
                     uint64_t seed = 0);

    /// Same as play() but overrides the 3D position (for world events).
    SoundHandle playAt(AudioEngine& engine, const std::string& name,
                       Vec3 position, uint64_t seed = 0);

    /// Resets all cooldowns (e.g. on level restart).
    void resetCooldowns();

    /// Updates cooldown timers. Call once per frame with delta seconds.
    void update(float deltaSeconds);

    /// Number of registered events.
    std::size_t size() const { return events_.size(); }

    /// All event names (for UI/debugging).
    std::vector<std::string> names() const;

private:
    struct CooldownEntry {
        float remaining = 0.0f;
    };
    std::unordered_map<std::string, AudioEvent> events_;
    std::unordered_map<std::string, CooldownEntry> cooldowns_;
};

} // namespace fuhgame::audio

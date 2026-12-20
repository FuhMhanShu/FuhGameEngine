#pragma once

/// @file play_audio.hpp
/// @brief Sounds in the world at play time: "audio.source" components become
/// 3D voices that follow their body, and walls or bodies between the listener
/// and a source muffle it automatically (AUD-5, AUD-7, AUD-4). GL-free.

#include <fuhgame/audio/sound.hpp>
#include <fuhgame/project/game_components.hpp>
#include <fuhgame/project/manifest.hpp>
#include <fuhgame/runtime/play_objects.hpp>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace fuhgame::runtime {

/// Decode one sound asset of a project (AUD-7). The manifest path decides the
/// kind: ".wav", ".ogg" or ".sound.json", a small generator recipe
/// {"type":"impact|tone|noise|melody|ambience","seconds":0.1..30,
/// "frequency":20..8000,"seed":n,"lowpassHz":50..20000,"decaySeconds":0.01..10}.
/// The result is resampled to `sampleRate`. Never reads outside the project.
bool loadSoundAsset(const std::filesystem::path& projectRoot, const project::Manifest& manifest,
                    const std::string& assetId, unsigned sampleRate, audio::Sound& output, std::string& error);

/// The audio of one play run. Owns an engine; with no sources it stays idle
/// and never touches an audio device.
class PlayAudio {
public:
    /// Occlusion strength for a blocked source (0 = clear, 1 = silent) and how
    /// fast it follows (per second), so walking behind a wall fades, not clicks.
    static constexpr float blockedOcclusion = 0.8f;
    static constexpr float occlusionRate = 6.f;
    /// Listener ear height above the feet, and how close behind an obstacle a
    /// source still counts as visible (a source sitting on or in a body).
    static constexpr float earHeight = 1.6f;
    static constexpr float selfMargin = 0.75f;
    static constexpr std::size_t maxSources = 64;

    struct Source {
        std::string placement, entity;
        project::GameAudioSource spec;
        fuhgl::math::Vec3 origin{};   ///< rest position
        fuhgl::math::Vec3 position{}; ///< current position (follows the body)
        audio::SoundHandle handle;
        float occlusion = 0.f;        ///< current 0..1
        float distance = 0.f;         ///< to the listener
    };

    PlayAudio();
    ~PlayAudio();
    PlayAudio(const PlayAudio&) = delete;
    PlayAudio& operator=(const PlayAudio&) = delete;

    /// Load every source's sound and start it. `device` null = the real
    /// output if there is one, else a silent headless device; a given device
    /// must outlive this. Failure leaves nothing playing.
    bool build(const std::filesystem::path& projectRoot, const project::Manifest& manifest,
               const std::vector<project::PlacedAudioSource>& sources, audio::Device* device, std::string& error);
    void stop();
    bool active() const noexcept { return static_cast<bool>(engine_); }

    /// Once per tick after the bodies moved: listener to the player's head,
    /// sources to their bodies, occlusion by a physics ray.
    void update(const PlayObjects& objects, const physics::CollisionWorld& world, fuhgl::math::Vec3 playerFeet,
                fuhgl::math::Vec3 forward, float seconds);

    const std::vector<Source>& sources() const noexcept { return sources_; }
    audio::AudioEngine* engine() noexcept { return engine_.get(); }

private:
    std::unique_ptr<audio::NullDevice> silent_; ///< fallback output; declared before the engine that uses it
    std::unique_ptr<audio::AudioEngine> engine_;
    std::vector<Source> sources_;
};

} // namespace fuhgame::runtime

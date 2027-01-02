#pragma once

/// @file play_audio.hpp
/// @brief Sounds in the world at play time: "audio.source" components become
/// 3D voices that follow their body, and walls or bodies between the listener
/// and a source muffle it automatically (AUD-5, AUD-7, AUD-4). GL-free.

#include <fuhgame/audio/sound.hpp>
#include <fuhgame/audio/world_soundscape.hpp>
#include <fuhgame/project/audio_definition.hpp>
#include <fuhgame/project/game_components.hpp>
#include <fuhgame/project/manifest.hpp>
#include <fuhgame/runtime/game_sounds.hpp>
#include <fuhgame/runtime/play_objects.hpp>
#include <fuhglgraphics/procedural/worldgen.hpp>

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace fuhgame::runtime {

/// Decode one sound asset of a project (AUD-7). The manifest path decides the
/// kind: ".wav", ".ogg" or ".sound.json", a small generator recipe
/// {"type":"impact|tone|noise|melody|ambience","seconds":0.1..30,
/// "frequency":20..8000,"seed":n,"lowpassHz":50..20000,"decaySeconds":0.01..10}.
/// The result is resampled to `sampleRate`, then the asset's import settings (manifest `sound`) are applied.
/// Never reads outside the project.
bool loadSoundAsset(const std::filesystem::path& projectRoot, const project::Manifest& manifest,
                    const std::string& assetId, unsigned sampleRate, audio::Sound& output, std::string& error);

/// Renders a recipe, see audio/synth.hpp for "synth" and "music"; the older types above work as well.
bool generateSound(const fuhglgraphics::io::Json& recipe, unsigned sampleRate, audio::Sound& output, std::string& error);
/// Decodes one .ogg, .wav or .sound.json by its project path; `sampleRate` 0 = keep that of an .ogg.
bool loadSoundPath(const std::filesystem::path& projectRoot, const std::string& path, unsigned sampleRate, audio::Sound& output, std::string& error);

/// Applies import settings to a decoded sound: mono mix-down, then peak normalisation to 0.9, then the gain in
/// dB; samples stay within -1..1. A silent sound stays silent.
void applySoundImport(audio::Sound& sound, const project::SoundImport& settings);

/// Level weather as the soundscape reads it (AUD-5): rain, wind, storm and night from the
/// authored weather, wind strength and time of day. `lightningFlash` stays 0: PlayAudio schedules
/// the strikes of a storm itself. Night fades in over the hour around 19:00 and out around 06:00.
audio::WeatherAudioInput weatherAudioFromAmbience(const project::LevelAmbience& ambience);

/// What the world around the player sounds like besides the placed audio sources.
struct WorldAudioSetup {
    std::optional<project::LevelAmbience> ambience; ///< none = no weather sounds
    std::uint32_t seed = 1;                         ///< storms and all procedural sounds derive from it
    bool combat = false;                            ///< prepare the `cue` sounds (starts the engine)
    std::vector<std::string> sounds;                ///< assets to decode now, such as those of effects (starts the engine)
    const project::AudioDefinition* game = nullptr; ///< the project's own sounds and music; they replace `combat`
    bool dungeon = false;                            ///< closed rooms: sounds echo
    /// The play terrain: its sea, lakes and rivers lap and rush near the player. Null = no water sounds.
    std::shared_ptr<const fuhglgraphics::procedural::GeneratedWorld> world;
};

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
               const std::vector<project::PlacedAudioSource>& sources, audio::Device* device, std::string& error,
               const WorldAudioSetup& world = {});
    /// Goes on in another level of the same game: engine, decoded sounds and music stay, only weather and echo
    /// change. False, with nothing changed, when that is not possible (placed sources, other sounds): build() then.
    bool nextLevel(const std::vector<project::PlacedAudioSource>& sources, const WorldAudioSetup& world);
    void stop();
    enum class Cue { Shot, Defeat };
    /// One-shot combat sound; nothing without `WorldAudioSetup::combat`. Returns whether it plays.
    bool cue(Cue which);
    /// Thunder of a lightning the picture shows, `metres` away. From then on no other thunder.
    void strike(float metres);
    /// Changes time of day, rain and wind of a level with "ambience"; without one nothing happens.
    void setSky(float day, float rain, float storm = 0.f);
    /// The project's own sounds and music; null without an audio document.
    GameSounds* game() noexcept { return game_.get(); }
    const GameSounds* game() const noexcept { return game_.get(); }
    /// The player's choice, 0..1, on top of the game's mix: music, and everything else.
    void setVolume(float music, float sounds);
    bool active() const noexcept { return static_cast<bool>(engine_); }
    /// Play a sound asset once, at a place or everywhere (rule and quest action "sound").
    bool playSound(const std::filesystem::path& projectRoot, const project::Manifest& manifest, const std::string& assetId,
                   const std::optional<fuhgl::math::Vec3>& at, std::string& error);
    /// A voice of a cutscene: a cue of the project or a sound asset on the voice bus, next to everything else or at a place.
    /// `duck` 0..1: how much music, effects and surroundings step back while it speaks. Invalid without output or when it is not there.
    audio::SoundHandle voice(const std::filesystem::path& projectRoot, const project::Manifest& manifest, const std::string& name,
                             const std::optional<fuhgl::math::Vec3>& at, float duck, std::string& error);
    /// The scene is over: nothing steps back any more. Its voices are ended by whoever holds the handles.
    void endVoices();
    /// Play a sound asset that was prepared (`WorldAudioSetup::sounds`) or played before. Invalid if it is unknown or silent.
    audio::SoundHandle play(const std::string& assetId, const audio::PlaySettings& settings);
    /// Assets of `WorldAudioSetup::sounds` that could not be read, with the reason; they stay silent.
    const std::vector<std::string>& notes() const noexcept { return notes_; }

    /// Once per tick after the bodies moved: listener to the player's head,
    /// sources to their bodies, occlusion by a physics ray.
    void update(const PlayObjects& objects, const physics::CollisionWorld& world, fuhgl::math::Vec3 playerFeet,
                fuhgl::math::Vec3 forward, float seconds);

    /// Hot reload (AUD-7): re-reads every loaded sound file that changed on disk since it was loaded (or
    /// since a failed attempt) and swaps it into the running engine; playing voices carry on. A file that
    /// no longer decodes keeps its old sound and is reported in `lastReloadError()`. Returns how many sounds
    /// were replaced. `update` calls this twice a second; tests and tools may call it directly.
    std::size_t reloadChanged();
    std::size_t reloadCount() const noexcept { return reloadCount_; }
    const std::string& lastReloadError() const noexcept { return reloadError_; }
    /// Number of sound files watched for changes.
    std::size_t watchedFiles() const noexcept { return watched_.size(); }

    const std::vector<Source>& sources() const noexcept { return sources_; }
    audio::AudioEngine* engine() noexcept { return engine_.get(); }
    /// The weather and water sounds of the level; null when the level has none.
    const audio::WorldSoundscape* soundscape() const noexcept { return soundscape_.get(); }
    /// All water sources of the level's world (shores, lakes, rivers).
    const std::vector<audio::WaterEmitter>& waters() const noexcept { return waters_; }

private:
    std::unique_ptr<audio::NullDevice> silent_; ///< fallback output; declared before the engine that uses it
    std::unique_ptr<audio::AudioEngine> engine_;
    std::unique_ptr<GameSounds> game_;                   ///< uses engine_; destroyed first
    const project::AudioDefinition* document_ = nullptr; ///< what game_ was loaded from
    std::map<std::string, double> mix_;                  ///< bus levels of the audio document
    std::unique_ptr<audio::WorldSoundscape> soundscape_; ///< uses engine_; destroyed first
    std::optional<project::LevelAmbience> ambience_;
    std::vector<audio::WaterEmitter> waters_; ///< every water source of the world (static); filtered by distance per tick
    float strikeTimer_ = 0.f; ///< seconds until the next lightning of a storm
    std::uint64_t strikeCount_ = 0;
    std::uint32_t seed_ = 1;
    std::vector<Source> sources_;

    /// A loaded sound file and the state of the file when it was loaded.
    struct Watched {
        project::AssetReference asset; ///< with its import settings
        std::filesystem::path file;
        std::filesystem::file_time_type time{};
        std::uintmax_t bytes = 0;
        audio::AudioEngine::SoundId sound = 0;
    };
    std::vector<Watched> watched_;
    /// Decoded once per asset, kept until stop().
    bool library(const std::filesystem::path& projectRoot, const project::Manifest& manifest, const std::string& assetId, std::string& error);
    std::map<std::string, audio::AudioEngine::SoundId> library_;
    std::vector<std::string> notes_;
    unsigned deviceRate_ = 44100;
    audio::AudioEngine::SoundId cues_[2] = {};
    bool hasCues_ = false, shownStrikes_ = false, levelStorm_ = false;
    float reloadTimer_ = 0.f;
    std::size_t reloadCount_ = 0;
    std::string reloadError_;
};

} // namespace fuhgame::runtime

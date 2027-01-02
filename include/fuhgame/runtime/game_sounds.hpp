#pragma once

/// @file game_sounds.hpp
/// @brief Plays the sounds and music of a game's audio document (project/audio_definition.hpp). What
/// happens in the level is watched, not reported: a shot, a hit, a death or a step asks for a cue by name,
/// and a game that has none for it stays silent there. GL-free.

#include <fuhgame/audio/audio_events.hpp>
#include <fuhgame/audio/sound.hpp>
#include <fuhgame/entity/registry.hpp>
#include <fuhgame/project/audio_definition.hpp>
#include <fuhgame/runtime/combat.hpp>
#include <fuhgame/runtime/hero.hpp>
#include <fuhgame/runtime/npc_agents.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace fuhgame::runtime {

/// A module asks for one sound, e.g. "chest.open". The host takes it and destroys the entity. With
/// neither `at` nor `point` it is heard at full level wherever the camera is.
struct PlaySound {
    std::string name;                       ///< cue of the audio document, see project::findCue
    std::string at;                         ///< placement of the level
    std::optional<fuhgl::math::Vec3> point; ///< used instead of `at`
};

/// A module's own entity: the track that plays now. Change `track` to fade over; empty = silence.
struct Music {
    std::string track;
};

class GameSounds {
public:
    /// Decodes every file into `engine`, which must outlive this and be started.
    bool load(const std::filesystem::path& root, const project::AudioDefinition& audio, audio::AudioEngine& engine, std::string& error);

    /// Somebody who is no NPC but may talk, e.g. scenery that strolls about. Heard only with a cue of his own.
    struct Speaker { std::string model; fuhgl::math::Vec3 at{}; };
    struct Tick {
        const NpcAgents* npcs = nullptr;
        const std::vector<Speaker>* speakers = nullptr; ///< in the same order every tick
        LocatePlacement locate;                    ///< position of a placement
        const std::vector<Shot>* shots = nullptr;  ///< of this tick
        const std::vector<Impact>* impacts = nullptr;
        fuhgl::math::Vec3 ear{};                   ///< the listener
    };
    /// The model of a spawned NPC, by its name: part of the names of its cues.
    void setModel(const std::string& npc, std::string model) { models_[npc] = std::move(model); }
    /// Whether the document has a cue "voice.<model>" or "greet.<model>" of exactly this name.
    bool talks(const std::string& model) const;
    /// Once per tick after the fight was carried out. The first call only looks around.
    void step(entity::Registry& registry, const Tick& tick, float seconds);
    /// The start screen's track, or back to the one of the module (`open` false).
    void menu(bool open);
    /// A cutscene takes the music over: its track ("" = silence), or nothing = back to the one of the module.
    void scene(std::optional<std::string> track, float fadeSeconds = 0.f); ///< 0: as the track says

    /// The game ended: cue "game.won" or "game.lost" and the document's `wonMusic` or `lostMusic`,
    /// which plays until the level starts again.
    void outcome(bool won);

    /// One cue at a place or, without one, everywhere. False when nothing plays: unknown, too far, too soon.
    bool play(const std::string& name, const std::optional<fuhgl::math::Vec3>& at = {});
    /// The same for a voice of a cutscene: always on the voice bus, as far away as it may be. Invalid when there is no such cue.
    audio::SoundHandle voice(const std::string& name, const std::optional<fuhgl::math::Vec3>& at = {});

    /// Another level begins with the same sounds: forgets who was there, the music plays on until step() wants another track.
    void nextLevel();

    /// How often each cue was started, e.g. for tests.
    const std::map<std::string, std::size_t>& played() const noexcept { return played_; }
    const std::string& track() const noexcept { return track_; }
    /// Names a module asked for that the document does not have, once each.
    const std::set<std::string>& missing() const noexcept { return missing_; }

private:
    struct Watched { float health = 0.f, wait = 0.f; bool seen = false, down = false; };
    struct Loop { audio::SoundHandle handle; bool seen = false; };
    /// Compares health with the last tick: 1 = hurt, 2 = down, 0 = neither.
    int watch(const std::string& id, float health, Watched*& entry);
    void music(const std::string& track, float fade = 0.f);
    std::uint64_t random();

    project::AudioDefinition audio_;
    audio::AudioEngine* engine_ = nullptr;
    audio::AudioBank bank_;
    std::map<std::string, audio::AudioEngine::SoundId> loops_;  ///< first file of a "roll" cue
    std::map<std::string, audio::AudioEngine::MusicId> tracks_;
    std::map<std::string, std::string> models_;                 ///< by NPC name
    std::map<std::string, Watched> watched_;
    std::map<std::string, std::string> fighters_;               ///< model of an Attacker, by placement
    std::map<std::uint64_t, Loop> rolling_;
    std::set<std::uint64_t> flying_;
    std::map<std::string, float> voices_;                       ///< seconds until the next one, by cue
    std::vector<float> greeted_;                                ///< by speaker: seconds until he greets again
    std::map<std::string, std::size_t> played_;
    std::set<std::string> missing_;
    std::string track_, wanted_;
    std::optional<std::string> scene_;
    fuhgl::math::Vec3 ear_{};
    float walked_ = 0.f, heroCooldown_ = 0.f;
    std::uint64_t count_ = 0;
    bool started_ = false, menu_ = false, over_ = false;
};

} // namespace fuhgame::runtime

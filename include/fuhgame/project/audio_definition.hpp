#pragma once

/// @file audio_definition.hpp
/// @brief The audio document of a project (`audio` in project.json, e.g. audio.json): named sounds and
/// music tracks with their files and mix. What plays them: runtime/game_sounds.hpp.

#include <fuhgame/project/manifest.hpp>
#include <fuhglgraphics/io/json.hpp>

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace fuhgame::project {

/// One named sound. Each time one of `files` is picked, a little different in level and pitch.
struct AudioCue {
    std::vector<std::string> files;  ///< project paths, .ogg, .wav or a recipe .sound.json
    double gain = 1.0;               ///< 0..4
    double gainSpread = 0.1;         ///< up to this share quieter, 0..1
    double pitch = 1.0;              ///< 0.25..4
    double pitchSpread = 0.05;       ///< up to this share higher or lower, 0..0.5
    double cooldown = 0.05;          ///< seconds until the same sound plays again
    double nearest = 14.0, farthest = 90.0;  ///< metres: full level up to `nearest`, silent from `farthest`
    double every = 0.0;              ///< only for "voice": seconds between two of all NPCs together
    std::string bus = "effects";     ///< effects, music, voice, ambient
    bool operator==(const AudioCue& o) const noexcept {
        return files == o.files && gain == o.gain && gainSpread == o.gainSpread && pitch == o.pitch && pitchSpread == o.pitchSpread &&
               cooldown == o.cooldown && nearest == o.nearest && farthest == o.farthest && every == o.every && bus == o.bus;
    }
};

/// One looping track.
struct AudioTrack {
    std::string file;  ///< .ogg (streamed), .wav or .sound.json (whole in memory)
    double gain = 1.0;
    double fade = 2.5; ///< seconds to fade over to it
    bool operator==(const AudioTrack& o) const noexcept { return file == o.file && gain == o.gain && fade == o.fade; }
};

struct AudioDefinition {
    static constexpr int kVersion = 1;
    static constexpr std::size_t maxCues = 256, maxFiles = 16, maxTracks = 32;
    std::map<std::string, AudioCue> cues;
    std::map<std::string, AudioTrack> music;
    std::string about;                    ///< a remark for people
    std::string menuMusic;                ///< track of the start screen; empty = the level's own
    std::string wonMusic, lostMusic;      ///< tracks after the end of the game; empty = no change
    std::map<std::string, double> buses;  ///< level of a bus in this game's mix, 0..2
    bool empty() const noexcept { return cues.empty() && music.empty(); }
};

/// Strict: unknown fields, missing references and values out of range fail.
bool parseAudioDefinition(const fuhglgraphics::io::Json& value, AudioDefinition& output, std::string& error);
/// The document as JSON, without the fields that have their default value.
fuhglgraphics::io::Json audioDefinitionJson(const AudioDefinition& audio);
/// .ogg, .wav or .sound.json
bool isAudioPath(const std::string& path);
/// Without `manifest.audio` an empty definition.
bool loadAudioDefinition(const std::filesystem::path& root, const Manifest& manifest, AudioDefinition& output, std::string& error);
/// Every file it names, once.
std::vector<std::string> audioFiles(const AudioDefinition& audio);

/// The cue for a name: "death.zombie-nurse" falls back to "death.zombie" and then "death".
/// Null when even the first word has none. A cue without files is an explicit silence.
const AudioCue* findCue(const AudioDefinition& audio, const std::string& name, std::string* found = nullptr);

} // namespace fuhgame::project

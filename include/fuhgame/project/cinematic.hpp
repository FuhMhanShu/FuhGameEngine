#pragma once

/// @file cinematic.hpp
/// @brief Versioned recipe of a cutscene, intro or end sequence (.cinematic.json, CIN-02): camera shots, fades, captions,
/// sounds, music and events on one time axis. Whole milliseconds from the start, windows are half open [start, end).
/// References are placements of a level, text keys, cue names and event names, never paths or executable code. GL-free.

#include <fuhgame/project/manifest.hpp>

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fuhgame::project {

/// A point the camera stands on or looks at: a placement or the hero, moved by `offset` metres. Without both it is a point of the level.
struct CinematicPoint {
    std::string place;                  ///< placement of the level
    bool hero = false;                  ///< follows him while he walks
    bool turned = false;                ///< `offset` turns with the placement
    std::array<double, 3> offset{{0.0, 0.0, 0.0}};
    bool operator==(const CinematicPoint& other) const noexcept { return place == other.place && hero == other.hero && turned == other.turned && offset == other.offset; }
};

enum class CinematicEase { Smooth, Linear, In, Out };

/// Where the camera is at one moment of a shot. `ease` shapes the way to the next key.
struct CinematicKey {
    int at = 0;                         ///< from the start of the shot
    CinematicPoint eye, look;
    double fov = 45.0;                  ///< vertical, degrees
    CinematicEase ease = CinematicEase::Smooth;
    bool operator==(const CinematicKey& other) const noexcept { return at == other.at && eye == other.eye && look == other.look && fov == other.fov && ease == other.ease; }
};

/// One setting of the camera. Shots do not overlap; in a gap the camera of the game shows.
struct CinematicShot {
    std::string id;
    int start = 0, end = 1000;
    int blend = 0;                      ///< glides in from what was seen before instead of a hard cut
    std::vector<CinematicKey> keys;     ///< 1..32, by time
    bool operator==(const CinematicShot& other) const noexcept { return id == other.id && start == other.start && end == other.end && blend == other.blend && keys == other.keys; }
};

/// Covers the picture with a colour, from opacity `from` to `to`. Outside of its window nothing is covered.
struct CinematicFade {
    std::string id;
    int start = 0, end = 1000;
    double from = 1.0, to = 0.0;
    std::array<double, 3> color{{0.0, 0.0, 0.0}};
    bool operator==(const CinematicFade& other) const noexcept { return id == other.id && start == other.start && end == other.end && from == other.from && to == other.to && color == other.color; }
};

enum class CinematicCaptionKind { Subtitle, Title };

/// Written words: what somebody says (bottom) or a large title (middle). Text keys or plain words, see runtime/texts.hpp.
struct CinematicCaption {
    std::string id;
    int start = 0, end = 1000;
    CinematicCaptionKind kind = CinematicCaptionKind::Subtitle;
    std::string speaker, text;          ///< `speaker`: with a title the line below it
    bool operator==(const CinematicCaption& other) const noexcept { return id == other.id && start == other.start && end == other.end && kind == other.kind && speaker == other.speaker && text == other.text; }
};

enum class CinematicCueKind { Event, Sound, Music };

/// Happens once at its moment. `name`: an event for the game, a cue or a track of the audio document (track "" = silence).
struct CinematicCue {
    std::string id;
    int at = 0;
    CinematicCueKind kind = CinematicCueKind::Event;
    std::string name;
    std::string place;                  ///< sounds only: heard from this placement
    int fade = 0;                       ///< music only: milliseconds to fade over; 0 = as the track itself says
    bool required = false;              ///< events only: also sent when the player skips before it
    bool operator==(const CinematicCue& other) const noexcept { return id == other.id && at == other.at && kind == other.kind && name == other.name && place == other.place && fade == other.fade && required == other.required; }
};

/// Where a figure is at one moment. Between two keys it walks; at the same place it stands and looks towards `turn`.
struct CinematicActorKey {
    int at = 0;                         ///< from the start of the actor
    CinematicPoint point;
    std::optional<double> turn;         ///< degrees around the vertical axis while it stands; absent = as it came
    CinematicEase ease = CinematicEase::Linear;
    bool operator==(const CinematicActorKey& other) const noexcept { return at == other.at && point == other.point && turn == other.turn && ease == other.ease; }
};

/// A model of the game that is there only for the scene, e.g. a messenger or the double of the hero. It touches nothing and nobody.
struct CinematicActor {
    std::string id;
    int start = 0, end = 1000;
    std::string model;                  ///< name of a mesh of the project or its modules
    int cycle = 0;                      ///< one round of its frames in milliseconds, e.g. a blow; 0 = by the way it walks, or still
    bool repeat = true;                 ///< with `cycle`: again and again; false = stays at the last frame
    bool ground = true;                 ///< stands on the ground, `offset` counts from there
    std::vector<CinematicActorKey> keys; ///< 1..32, by time
    bool operator==(const CinematicActor& other) const noexcept { return id == other.id && start == other.start && end == other.end && model == other.model && cycle == other.cycle && repeat == other.repeat && ground == other.ground && keys == other.keys; }
};

/// An effect recipe of the project (.vfx.json) that burns from `start` to `end`.
struct CinematicEffect {
    std::string id;
    int start = 0, end = 1000;
    std::string effect;                 ///< asset ID
    std::string actor;                  ///< goes along with this actor, `point.offset` turned with him (-Z is ahead); else it stays at `point`
    CinematicPoint point;
    bool operator==(const CinematicEffect& other) const noexcept { return id == other.id && start == other.start && end == other.end && effect == other.effect && actor == other.actor && point == other.point; }
};

struct CinematicDefinition {
    static constexpr int currentFormatVersion = 1;
    static constexpr int maxDuration = 30 * 60 * 1000;
    static constexpr std::size_t maxShots = 128, maxKeys = 32, maxFades = 64, maxCaptions = 256, maxCues = 512, maxActors = 32, maxEffects = 64;
    int formatVersion = currentFormatVersion;
    std::string name;
    int duration = 1000;
    bool holdWorld = true;              ///< the game stands still meanwhile; false: it goes on behind the picture
    bool skippable = true;
    bool once = false;                  ///< who saw it before is not shown it again: only its required events come
    bool hideHero = false;              ///< the hero is out of the picture, e.g. because an actor plays him
    double bars = 0.0;                  ///< black bars above and below, share of the height each, 0..0.25
    int release = 0;                    ///< the last of these milliseconds glide back to the camera of the game
    std::vector<CinematicShot> shots;
    std::vector<CinematicFade> fades;
    std::vector<CinematicCaption> captions;
    std::vector<CinematicActor> actors;
    std::vector<CinematicEffect> effects;
    std::vector<CinematicCue> cues;     ///< of the same moment: in this order
};

bool isCinematicPath(std::string_view path) noexcept; ///< .cinematic.json, any case
bool validateCinematic(const CinematicDefinition& cinematic, std::string& error);
/// Strict: unknown fields, versions and wrong types are refused; `output` changes only on success.
bool parseCinematic(const std::string& json, CinematicDefinition& output, std::string& error);
bool encodeCinematic(const CinematicDefinition& cinematic, std::string& json, std::string& error);

bool loadCinematic(const std::filesystem::path& root, const Manifest& manifest, const std::string& assetId, CinematicDefinition& output, std::string& error);
bool saveCinematic(const std::filesystem::path& root, const Manifest& manifest, const std::string& assetId, const CinematicDefinition& cinematic, std::string& error);
/// A new scene of five seconds with a title as scenes/<id>.cinematic.json, never over an existing file. `output` has it registered.
bool createCinematicAsset(const std::filesystem::path& root, const Manifest& manifest, const std::string& id, const std::string& name, Manifest& output, std::string& error);
/// Every registered .cinematic.json of the project.
bool validateCinematicAssets(const std::filesystem::path& root, const Manifest& manifest, std::string& error);

} // namespace fuhgame::project

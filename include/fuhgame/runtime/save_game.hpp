#pragma once

/// @file save_game.hpp
/// @brief Save games of a play run (M9 basis): the player, the dynamic bodies,
/// trigger zones, dungeon doors, NPCs, the rule state (variables, timers, hidden
/// things, outcome) and the state of the whole game (items, game variables) as a
/// versioned JSON file. `levelId` names the level the game was in. `levelFingerprint` tells whether the
/// level has changed since; fitSaveGame() then makes the save fit, so updates never cost a player the game.
/// Not saved: joint fractures and motors set by hand at run time, sounds.

#include <fuhgame/project/level.hpp>
#include <fuhgame/runtime/game_logic.hpp>
#include <fuhgame/runtime/npc_agents.hpp>
#include <fuhgame/runtime/play_objects.hpp>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace fuhgame::runtime {

class DungeonDoors;

struct SaveGame {
    static constexpr int formatVersion = 1;
    std::string projectId, levelId, levelFingerprint;
    std::uint64_t tick = 0;
    physics::CharacterState player;
    struct Body { std::string placement; physics::BodyState state; };
    std::vector<Body> bodies;                ///< in PlayObjects body order
    struct Zone { std::string placement; bool occupied = false; unsigned fired = 0; };
    std::vector<Zone> zones;                 ///< in PlayObjects trigger order
    std::vector<bool> doors;                 ///< open flags of dungeon doors
    fuhglgraphics::io::Json logic;           ///< GameLogic::snapshot()
    std::vector<NpcState> npcs;              ///< NPC places and modes ("npcs", only written when there are any)
    /// GameState::snapshot() of a game with game.json (items, game variables);
    /// null when the project has none ("game", only written when set).
    fuhglgraphics::io::Json game;
    /// QuestHost::snapshot(): running quests, delayed consequences, journal and
    /// narrative facts; null without them ("narrative", only written when set).
    fuhglgraphics::io::Json narrative;
    /// A cutscene that was running: CinematicHost::snapshot() as "running" and what the rules have not heard yet as "news";
    /// null without one ("scene", only written when set).
    fuhglgraphics::io::Json scene;
    bool fromBackup = false;                 ///< readSaveGame: the file was damaged, this is the save before it
};

/// Short hex hash of the encoded level document; changes with every edit.
std::string levelFingerprint(const project::LevelDocument& level, const project::Manifest& manifest);

/// Take the state of a running game. `doors` may be null.
SaveGame captureSaveGame(const PlayObjects& objects, const GameLogic& logic, const DungeonDoors* doors,
                         const physics::CharacterState& player, std::uint64_t tick);
/// Put a save into a freshly started run of the same level: bodies, zones,
/// doors and rules. The caller moves the player (save.player) and sets the tick.
bool applySaveGame(const SaveGame& save, PlayObjects& objects, physics::CollisionWorld& world, GameLogic& logic,
                   DungeonDoors* doors, std::string& error);

/// Make a save of an older version of the level or game fit the freshly started one: things that are gone
/// are left out, new ones stay as they start, everything is put in today's order. Call it before
/// applySaveGame, NpcAgents::restore and GameState::restore. `npcs` are the states of the fresh run,
/// `game` and `doors` may be null. Returns how many things were gone or new; 0 = nothing was changed.
std::size_t fitSaveGame(SaveGame& save, const PlayObjects& objects, const GameLogic& logic, const DungeonDoors* doors,
                        const std::vector<NpcState>& npcs, const project::GameDefinition* game);

fuhglgraphics::io::Json saveGameJson(const SaveGame& save);
bool parseSaveGame(const fuhglgraphics::io::Json& value, SaveGame& output, std::string& error);

/// Folder for the save games of a project: $FUHGAME_SAVE_DIR/<project> when set,
/// else the user's data folder (Linux $XDG_DATA_HOME or ~/.local/share/FuhGame,
/// macOS ~/Library/Application Support/FuhGame, Windows %APPDATA%/FuhGame).
std::filesystem::path saveGameDirectory(const std::string& projectId);
/// Folder for what can be worked out again at any time, e.g. for project::cachedModels(), hud::cachedPictures() and
/// project::SimplifyCache: "cache" in the folder above, or $FUHGAME_CACHE_DIR/<project> when set, so that many test
/// runs with their own save games share one.
std::filesystem::path cacheDirectory(const std::string& projectId);
/// The player's volumes, 0..10, kept beside the save games for the next start.
struct SoundSettings { int music = 7, sounds = 10; };
SoundSettings loadSoundSettings(const std::filesystem::path& folder);
bool saveSoundSettings(const std::filesystem::path& folder, const SoundSettings& settings);

/// Slot names are IDs (a-z, 0-9, - _ .); the file is <slot>.json in the folder. Writing keeps the save
/// before it as <slot>.json.bak, reading falls back to that when <slot>.json is damaged (`fromBackup`).
bool writeSaveGame(const std::filesystem::path& folder, const std::string& slot, const SaveGame& save, std::string& error);
bool readSaveGame(const std::filesystem::path& folder, const std::string& slot, SaveGame& save, std::string& error);
/// Slots in the folder, sorted.
std::vector<std::string> listSaveGames(const std::filesystem::path& folder);

} // namespace fuhgame::runtime

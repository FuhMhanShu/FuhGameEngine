#pragma once

/// @file save_game.hpp
/// @brief Save games of a play run (M9 basis): the player, the dynamic bodies,
/// trigger zones, dungeon doors, NPCs, the rule state (variables, timers, hidden
/// things, outcome) and the state of the whole game (items, game variables) as a
/// versioned JSON file. `levelId` names the level the game was in. A save belongs to one level as it
/// was when saved (`levelFingerprint`); loading it into a changed level is refused.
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

fuhglgraphics::io::Json saveGameJson(const SaveGame& save);
bool parseSaveGame(const fuhglgraphics::io::Json& value, SaveGame& output, std::string& error);

/// Folder for the save games of a project: $FUHGAME_SAVE_DIR/<project> when set,
/// else the user's data folder (Linux $XDG_DATA_HOME or ~/.local/share/FuhGame,
/// macOS ~/Library/Application Support/FuhGame, Windows %APPDATA%/FuhGame).
std::filesystem::path saveGameDirectory(const std::string& projectId);
/// The player's volumes, 0..10, kept beside the save games for the next start.
struct SoundSettings { int music = 7, sounds = 10; };
SoundSettings loadSoundSettings(const std::filesystem::path& folder);
bool saveSoundSettings(const std::filesystem::path& folder, const SoundSettings& settings);

/// Slot names are IDs (a-z, 0-9, - _ .); the file is <slot>.json in the folder.
bool writeSaveGame(const std::filesystem::path& folder, const std::string& slot, const SaveGame& save, std::string& error);
bool readSaveGame(const std::filesystem::path& folder, const std::string& slot, SaveGame& save, std::string& error);
/// Slots in the folder, sorted.
std::vector<std::string> listSaveGames(const std::filesystem::path& folder);

} // namespace fuhgame::runtime

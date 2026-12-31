#pragma once

/// @file game_definition.hpp
/// @brief The game document (game.json, M8/M10 basis): what lasts across the
/// levels of a game. Game-wide variables and timers (health, lives, score,
/// money, a day clock ...), the items the player can carry (keys, coins,
/// potions, ammunition, quest objects ...) and game-wide rules (e.g. "when
/// game.health reaches 0: lose"). Nothing here is genre-specific: a game is
/// built from these values, items, rules and the levels of the manifest.
///
///     {"formatVersion": 1,
///      "variables": [{"id": "health", "initial": 100, "min": 0, "max": 100, "hud": true, "label": "Leben"}],
///      "timers": [], "items": [{"id": "key", "label": "Schlüssel"}],
///      "rules": [{"id": "dead", "when": {"event": "variable", "source": "game.health"},
///                 "if": [{"variable": "game.health", "compare": "<=", "value": 0}],
///                 "then": [{"do": "lose", "text": "Keine Kraft mehr"}]}]}
///
/// Inside game.json and in every level, game-wide variables and timers are
/// named "game.<id>"; items and levels by their plain IDs.

#include <fuhgame/project/level_logic.hpp>
#include <fuhgame/project/manifest.hpp>
#include <fuhgame/project/quest_graph.hpp>

#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace fuhgame::project {

/// Something the player can carry. Counts are whole numbers 0 .. `maximum`.
/// `hud` lists it on screen while the player has at least one; `usable` puts
/// it on a use key (1 .. 9 in item order) that fires the "item_use" event.
struct GameItem {
    std::string id;
    std::string label;      ///< shown name ("" = the ID)
    double initial = 0;     ///< count at the start of a game
    double maximum = 99;    ///< 1 .. 1000000
    bool hud = true;
    bool usable = false;
    bool operator==(const GameItem& o) const noexcept {
        return id == o.id && label == o.label && initial == o.initial && maximum == o.maximum && hud == o.hud &&
               usable == o.usable;
    }
};

/// Another way to play the same levels, chosen on the start screen, with a save game of its own.
struct GameMode {
    struct Start { std::string level, title; bool operator==(const Start& o) const noexcept { return level == o.level && title == o.title; } };
    std::string id, title;
    std::vector<Start> starts; ///< where it can begin, 1 to 12
    bool operator==(const GameMode& o) const noexcept { return id == o.id && title == o.title && starts == o.starts; }
};

/// A key the player may change (runtime/key_map.hpp): the one it has at first and what it does.
struct GameControl {
    std::string key, title;
    std::string pad; ///< button of a controller, "" = none (runtime/pad_pilot.hpp)
    bool operator==(const GameControl& o) const noexcept { return key == o.key && title == o.title && pad == o.pad; }
};

struct GameDefinition {
    static constexpr std::size_t maxControls = 32;
    std::vector<GameControl> controls; ///< in the order of the menu; empty: the menu has no such page
    static constexpr int currentFormatVersion = 1;
    static constexpr std::size_t maxItems = 64;
    LevelLogic logic;               ///< game-wide variables, timers and rules
    std::vector<GameItem> items;
    /// "keepLevels": a level left by level_load keeps its rule state (level
    /// variables, timers, rule runs, hidden things) and goes on from there when
    /// the player comes back; its "start" event then does not run again.
    /// false: every visit starts the level fresh. Bodies are always fresh.
    bool keepLevels = false;
    /// "credits": sources and licences for the start screen, at most 8 lines of 120 bytes.
    static constexpr std::size_t maxCredits = 8;
    std::vector<std::string> credits;
    /// "modes": besides the game itself, at most 4.
    static constexpr std::size_t maxModes = 4, maxStarts = 24;
    std::vector<GameMode> modes;
    const GameItem* item(const std::string& id) const noexcept;
    bool empty() const noexcept { return logic.empty() && items.empty(); }
    bool operator==(const GameDefinition& o) const noexcept {
        return controls == o.controls && logic == o.logic && items == o.items && keepLevels == o.keepLevels && credits == o.credits && modes == o.modes;
    }
};

fuhglgraphics::io::Json gameItemJson(const GameItem& item);
bool parseGameItem(const fuhglgraphics::io::Json& value, GameItem& output, std::string& error);
fuhglgraphics::io::Json gameDefinitionJson(const GameDefinition& game);
bool parseGameDefinition(const fuhglgraphics::io::Json& value, GameDefinition& output, std::string& error);
/// Limits, unique IDs and every reference of the game rules; `levels` are the
/// level IDs level_load may name (null: only their form is checked).
bool validateGameDefinition(const GameDefinition& game, const std::set<std::string>* levels, std::string& error);

/// Read/write the manifest's game document. Without one (manifest.game empty)
/// load gives an empty definition and save refuses.
bool loadGameDefinition(const std::filesystem::path& root, const Manifest& manifest, GameDefinition& output,
                        std::string& error);
bool saveGameDefinition(const std::filesystem::path& root, const Manifest& manifest, const GameDefinition& game,
                        std::string& error);

/// The whole game of a project, checked across documents: the game document
/// and every playable level (unique level IDs; every "game.*" name, item,
/// level_load target and its `at` placement exists).
struct GameProject {
    GameDefinition game;
    std::map<std::string, std::string> levelPaths; ///< level ID -> project-relative path
    std::string startLevelId;
    QuestCatalog quests; ///< validated opt-in definitions; loading never starts a quest
    std::map<std::string, std::set<std::string>> levelEntryPlacements{}; ///< authored destination IDs, indexed at project load
};
bool loadGameProject(const std::filesystem::path& root, const Manifest& manifest, GameProject& output,
                     std::string& error, const QuestNodeRegistry& registry = {});

} // namespace fuhgame::project


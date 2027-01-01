#pragma once

/// @file level_logic.hpp
/// @brief Game rules of a level without C++ (M5): numbered variables, timers
/// and "when ... if ... then ..." rules. The level stores data only; the
/// runtime (runtime::GameLogic) runs them deterministically in fixed ticks,
/// the same way in a headless test, the editor's play session and the player.

#include <fuhglgraphics/io/json.hpp>

#include <optional>
#include <set>
#include <string>
#include <vector>

namespace fuhgame::project {

/// Names that start with "game." mean the game-wide variable or timer of the
/// game document (game.json), e.g. "game.health": it keeps its value across
/// levels and is saved with the game. Items and level targets are always
/// game-wide. A level checks these names only for their form; the project
/// check (loadGameProject in game_definition.hpp) checks that they exist.
inline constexpr const char* gameScopePrefix = "game.";
bool isGameScoped(const std::string& id) noexcept;
/// "game.health" -> "health" (other names unchanged).
std::string gameScopedName(const std::string& id);

/// A named number, e.g. "coins" or "lives". `hud` shows it on screen while
/// playing, as "label: value". Values are clamped to [minimum, maximum].
struct LogicVariable {
    std::string id;
    double initial = 0;
    std::string label;                ///< shown on the HUD ("" = the ID)
    bool hud = false;
    std::optional<double> minimum, maximum;
    bool operator==(const LogicVariable& o) const noexcept {
        return id == o.id && initial == o.initial && label == o.label && hud == o.hud &&
               minimum == o.minimum && maximum == o.maximum;
    }
};

/// A countdown in seconds. It fires the event "timer" when it runs out and,
/// with `repeat`, starts again. `autostart` starts it when play begins.
/// `hud` shows the remaining seconds while it runs.
struct LogicTimer {
    std::string id;
    double seconds = 1;               ///< 0.05 .. 86400
    bool repeat = false;
    bool autostart = false;
    bool hud = false;
    std::string label;                ///< shown on the HUD ("" = the ID)
    bool operator==(const LogicTimer& o) const noexcept {
        return id == o.id && seconds == o.seconds && repeat == o.repeat && autostart == o.autostart &&
               hud == o.hud && label == o.label;
    }
};

/// What starts a rule.
///  - "start": once, on the first tick of a play run (source empty)
///  - "zone_enter" / "zone_exit": a trigger zone of placement `source`
///  - "npc_touch": the NPC ("npc.agent") of placement `source` touched the player
///  - "timer": timer `source` ran out
///  - "variable": variable `source` changed its value
///  - "zone_use": the player pressed "use" (E) inside trigger zone `source`
///  - "zone_stay": every tick while the player is inside trigger zone `source`
///    (give the rule a cooldown, e.g. damage once a second)
///  - "item": the player's count of item `source` changed
///  - "cinematic_event", "cinematic_end": a scene sent the event `source`, or the scene `source` is over
///  - "item_use": the player used item `source` (keys 1..9 in the player)
struct LogicEvent {
    std::string event = "start";
    std::string source;
    bool operator==(const LogicEvent& o) const noexcept { return event == o.event && source == o.source; }
};

/// "variable compare value", compare is one of == != < <= > >=. With `item`
/// instead of `variable` it compares how many of that item the player has.
struct LogicCondition {
    std::string variable;
    std::string item;
    std::string compare = "==";
    double value = 0;
    bool operator==(const LogicCondition& o) const noexcept {
        return variable == o.variable && item == o.item && compare == o.compare && value == o.value;
    }
};

/// One step of a rule. Which fields count depends on `kind`:
///  - "set" / "add": variable `target`, number `value`
///  - "message": `text` (shown on the HUD for a few seconds)
///  - "timer_start" / "timer_stop": timer `target`
///  - "win" / "lose": ends the game; optional `text`
///  - "hide" / "show": placement `target` (its look and trigger zones)
///  - "teleport": puts the player on placement `target`
///  - "servo": joint `target` moves to `value` (degrees for hinges, metres for sliders)
///  - "item_give" / "item_take": `value` pieces of item `target` (game.json)
///  - "level_load": switch to the level with ID `target` (a playable level of
///    the project); optional `at`: the placement there to start on
///  - "effect": start effect asset `target`; optional `at`: a placement whose
///    position the effect appears at (empty: the event's source placement)
///  - "effect_stop": stop all running instances of effect asset `target`
///  - "sound": play sound asset `target` once; optional `at`: a placement for
///    the 3D position (empty: the event's source placement)
struct LogicAction {
    std::string kind;
    std::string target;
    double value = 0;
    std::string text;
    std::string at;
    bool operator==(const LogicAction& o) const noexcept {
        return kind == o.kind && target == o.target && value == o.value && text == o.text && at == o.at;
    }
};

/// When `when` happens and every condition holds, run the actions in order.
/// A `once` rule runs at most one time per play run (per game for the rules
/// of game.json). After running, a rule with `cooldown` waits that many
/// seconds before it can run again (0 .. 3600).
struct LogicRule {
    std::string id;
    LogicEvent when;
    std::vector<LogicCondition> conditions;
    std::vector<LogicAction> actions;
    bool once = false;
    double cooldown = 0;
    bool operator==(const LogicRule& o) const noexcept {
        return id == o.id && when == o.when && conditions == o.conditions && actions == o.actions && once == o.once &&
               cooldown == o.cooldown;
    }
};

struct LevelLogic {
    static constexpr std::size_t maxVariables = 64, maxTimers = 32, maxRules = 128;
    static constexpr std::size_t maxConditions = 8, maxActions = 16, maxText = 200;
    std::vector<LogicVariable> variables;
    std::vector<LogicTimer> timers;
    std::vector<LogicRule> rules;
    bool empty() const noexcept { return variables.empty() && timers.empty() && rules.empty(); }
    const LogicVariable* variable(const std::string& id) const noexcept;
    const LogicTimer* timer(const std::string& id) const noexcept;
    const LogicRule* rule(const std::string& id) const noexcept;
    bool operator==(const LevelLogic& o) const noexcept {
        return variables == o.variables && timers == o.timers && rules == o.rules;
    }
};

bool validLogicEvent(const std::string& name) noexcept;
bool validLogicCompare(const std::string& name) noexcept;
bool validLogicAction(const std::string& name) noexcept;

/// Strict JSON for the level document and the editor/MCP commands.
fuhglgraphics::io::Json logicVariableJson(const LogicVariable& variable);
fuhglgraphics::io::Json logicTimerJson(const LogicTimer& timer);
fuhglgraphics::io::Json logicRuleJson(const LogicRule& rule);
fuhglgraphics::io::Json levelLogicJson(const LevelLogic& logic);
bool parseLogicVariable(const fuhglgraphics::io::Json& value, LogicVariable& output, std::string& error);
bool parseLogicTimer(const fuhglgraphics::io::Json& value, LogicTimer& output, std::string& error);
bool parseLogicRule(const fuhglgraphics::io::Json& value, LogicRule& output, std::string& error);
bool parseLevelLogic(const fuhglgraphics::io::Json& value, LevelLogic& output, std::string& error);

struct GameDefinition;

/// What a logic may refer to beyond its own variables and timers.
struct LogicScope {
    const std::set<std::string>* placements = nullptr; ///< trigger, NPC and target placements
    const std::set<std::string>* joints = nullptr;
    /// Set: "game.*" names, items and level targets must exist there and in `levels`
    /// (level IDs). Unset: they are only checked for their form.
    const GameDefinition* game = nullptr;
    const std::set<std::string>* levels = nullptr;
    /// The rules of game.json itself: no placements, joints or level-local
    /// names; its own variables and timers are named "game.<id>".
    bool gameDocument = false;
};

/// Checks limits, unique IDs and every reference: variables and timers of
/// this logic, trigger placements in `placements` and joints in `joints`.
bool validateLevelLogic(const LevelLogic& logic, const std::set<std::string>& placements,
                        const std::set<std::string>& joints, std::string& error);
bool validateLevelLogic(const LevelLogic& logic, const LogicScope& scope, std::string& error);

/// After a placement or joint was deleted: drop the actions aimed at it, the
/// rules started by its trigger zones, and rules left without an action.
/// Returns the number of rules removed or changed.
std::size_t forgetLogicPlacement(LevelLogic& logic, const std::string& placement);
std::size_t forgetLogicJoint(LevelLogic& logic, const std::string& joint);

/// One short German sentence for a rule, for the editor ("Wenn ... dann ...").
std::string describeLogicRule(const LogicRule& rule);

} // namespace fuhgame::project

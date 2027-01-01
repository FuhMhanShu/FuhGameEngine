#include <fuhgame/project/level_logic.hpp>
#include <fuhgame/project/game_definition.hpp>
#include "document_validation.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>

namespace fuhgame::project {
using namespace detail;

namespace {
constexpr double valueLimit = 1e9;

Json boolValue(bool value) { Json out; out.type = Json::Type::Bool; out.boolean = value; return out; }

bool finiteNumber(const Json& value, double limit = valueLimit) {
    return value.isNumber() && std::isfinite(value.number) && std::abs(value.number) <= limit;
}
/// Every member of `value` is one of `allowed` and every `required` member is there.
bool members(const Json& value, std::initializer_list<const char*> allowed, std::initializer_list<const char*> required,
             const std::string& what, std::string& error) {
    if (!value.isObject()) return fail(error, what + " must be an object");
    for (const auto& member : value.obj) {
        bool known = false;
        for (const auto* name : allowed) known = known || member.first == name;
        if (!known) return fail(error, what + ": unknown field " + member.first);
    }
    for (const auto* name : required)
        if (!value.contains(name)) return fail(error, what + ": missing field " + std::string(name));
    return true;
}
bool optionalBool(const Json& value, const char* name, bool& output, const std::string& what, std::string& error) {
    if (!value.contains(name)) return true;
    if (!value.at(name).isBool()) return fail(error, what + ": " + name + " must be true or false");
    output = value.at(name).boolean;
    return true;
}
bool optionalText(const Json& value, const char* name, std::string& output, const std::string& what, std::string& error) {
    if (!value.contains(name)) return true;
    const auto& text = value.at(name);
    if (!text.isString() || (!text.str.empty() && !validText(text.str, LevelLogic::maxText)))
        return fail(error, what + ": " + name + " must be a text of at most 200 bytes");
    output = text.str;
    return true;
}
bool idField(const Json& value, const char* name, std::string& output, const std::string& what, std::string& error) {
    if (!value.at(name).isString() || !validId(value.at(name).str))
        return fail(error, what + ": " + name + " must be an ID (a-z, 0-9, - _ .)");
    output = value.at(name).str;
    return true;
}

/// Which action fields are used: target (and what it names), value, text.
struct ActionShape { char target; bool value; bool text; bool at; };
// target: 'v' variable, 't' timer, 'p' placement, 'j' joint, 'i' item, 'l' level, 'e' effect, 's' sound, 'c' cinematic, 0 none.
const std::map<std::string, ActionShape>& actionShapes() {
    static const std::map<std::string, ActionShape> shapes{
        {"set", {'v', true, false, false}}, {"add", {'v', true, false, false}}, {"message", {0, false, true, false}},
        {"timer_start", {'t', false, false, false}}, {"timer_stop", {'t', false, false, false}},
        {"win", {0, false, true, false}}, {"lose", {0, false, true, false}},
        {"hide", {'p', false, false, false}}, {"show", {'p', false, false, false}}, {"teleport", {'p', false, false, false}},
        {"servo", {'j', true, false, false}}, {"item_give", {'i', true, false, false}}, {"item_take", {'i', true, false, false}},
        {"level_load", {'l', false, false, true}}, {"effect", {'e', false, false, true}}, {"effect_stop", {'e', false, false, false}},
        {"sound", {'s', false, false, true}}, {"cinematic", {'c', false, false, false}}};
    return shapes;
}
bool placementEvent(const std::string& e) {
    return e == "zone_enter" || e == "zone_exit" || e == "npc_touch" || e == "zone_use" || e == "zone_stay";
}
std::string number(double value) {
    std::ostringstream out;
    out << value;
    return out.str();
}
} // namespace

bool isGameScoped(const std::string& id) noexcept { return id.rfind(gameScopePrefix, 0) == 0; }
std::string gameScopedName(const std::string& id) {
    return isGameScoped(id) ? id.substr(std::char_traits<char>::length(gameScopePrefix)) : id;
}

const LogicVariable* LevelLogic::variable(const std::string& id) const noexcept {
    for (const auto& item : variables) if (item.id == id) return &item;
    return nullptr;
}
const LogicTimer* LevelLogic::timer(const std::string& id) const noexcept {
    for (const auto& item : timers) if (item.id == id) return &item;
    return nullptr;
}
const LogicRule* LevelLogic::rule(const std::string& id) const noexcept {
    for (const auto& item : rules) if (item.id == id) return &item;
    return nullptr;
}

bool validLogicEvent(const std::string& name) noexcept {
    return name == "start" || placementEvent(name) || name == "timer" || name == "variable" || name == "item" ||
           name == "item_use" || name == "cinematic_event" || name == "cinematic_end";
}
bool validLogicCompare(const std::string& name) noexcept {
    return name == "==" || name == "!=" || name == "<" || name == "<=" || name == ">" || name == ">=";
}
bool validLogicAction(const std::string& name) noexcept { return actionShapes().count(name) > 0; }

Json logicVariableJson(const LogicVariable& variable) {
    auto out = objectValue();
    out.obj["id"] = stringValue(variable.id);
    out.obj["initial"] = numberValue(variable.initial);
    if (!variable.label.empty()) out.obj["label"] = stringValue(variable.label);
    if (variable.hud) out.obj["hud"] = boolValue(true);
    if (variable.minimum) out.obj["min"] = numberValue(*variable.minimum);
    if (variable.maximum) out.obj["max"] = numberValue(*variable.maximum);
    return out;
}
Json logicTimerJson(const LogicTimer& timer) {
    auto out = objectValue();
    out.obj["id"] = stringValue(timer.id);
    out.obj["seconds"] = numberValue(timer.seconds);
    if (timer.repeat) out.obj["repeat"] = boolValue(true);
    if (timer.autostart) out.obj["autostart"] = boolValue(true);
    if (timer.hud) out.obj["hud"] = boolValue(true);
    if (!timer.label.empty()) out.obj["label"] = stringValue(timer.label);
    return out;
}
Json logicRuleJson(const LogicRule& rule) {
    auto out = objectValue(), when = objectValue(), conditions = arrayValue(), actions = arrayValue();
    when.obj["event"] = stringValue(rule.when.event);
    if (!rule.when.source.empty()) when.obj["source"] = stringValue(rule.when.source);
    for (const auto& condition : rule.conditions) {
        auto c = objectValue();
        if (!condition.item.empty()) c.obj["item"] = stringValue(condition.item);
        else c.obj["variable"] = stringValue(condition.variable);
        c.obj["compare"] = stringValue(condition.compare);
        c.obj["value"] = numberValue(condition.value);
        conditions.arr.push_back(std::move(c));
    }
    for (const auto& action : rule.actions) {
        auto a = objectValue();
        a.obj["do"] = stringValue(action.kind);
        const auto shape = actionShapes().find(action.kind);
        if (shape != actionShapes().end()) {
            if (shape->second.target) a.obj["target"] = stringValue(action.target);
            if (shape->second.value) a.obj["value"] = numberValue(action.value);
            if (shape->second.text && !action.text.empty()) a.obj["text"] = stringValue(action.text);
            if (shape->second.at && !action.at.empty()) a.obj["at"] = stringValue(action.at);
        }
        actions.arr.push_back(std::move(a));
    }
    out.obj["id"] = stringValue(rule.id);
    out.obj["when"] = std::move(when);
    if (!rule.conditions.empty()) out.obj["if"] = std::move(conditions);
    out.obj["then"] = std::move(actions);
    if (rule.once) out.obj["once"] = boolValue(true);
    if (rule.cooldown > 0) out.obj["cooldown"] = numberValue(rule.cooldown);
    return out;
}
Json levelLogicJson(const LevelLogic& logic) {
    auto out = objectValue(), variables = arrayValue(), timers = arrayValue(), rules = arrayValue();
    for (const auto& item : logic.variables) variables.arr.push_back(logicVariableJson(item));
    for (const auto& item : logic.timers) timers.arr.push_back(logicTimerJson(item));
    for (const auto& item : logic.rules) rules.arr.push_back(logicRuleJson(item));
    out.obj["variables"] = std::move(variables);
    out.obj["timers"] = std::move(timers);
    out.obj["rules"] = std::move(rules);
    return out;
}

bool parseLogicVariable(const Json& value, LogicVariable& output, std::string& error) {
    const std::string what = "Logic variable";
    if (!members(value, {"id", "initial", "label", "hud", "min", "max"}, {"id"}, what, error)) return false;
    LogicVariable result;
    if (!idField(value, "id", result.id, what, error) || !optionalText(value, "label", result.label, what, error) ||
        !optionalBool(value, "hud", result.hud, what, error)) return false;
    if (value.contains("initial")) {
        if (!finiteNumber(value.at("initial"))) return fail(error, what + ": initial must be a number");
        result.initial = value.at("initial").number;
    }
    for (const char* name : {"min", "max"}) {
        if (!value.contains(name) || value.at(name).isNull()) continue;
        if (!finiteNumber(value.at(name))) return fail(error, what + ": " + name + " must be a number");
        (name[1] == 'i' ? result.minimum : result.maximum) = value.at(name).number;
    }
    output = std::move(result);
    return true;
}

bool parseLogicTimer(const Json& value, LogicTimer& output, std::string& error) {
    const std::string what = "Logic timer";
    if (!members(value, {"id", "seconds", "repeat", "autostart", "hud", "label"}, {"id", "seconds"}, what, error)) return false;
    LogicTimer result;
    if (!idField(value, "id", result.id, what, error) || !optionalBool(value, "repeat", result.repeat, what, error) ||
        !optionalBool(value, "autostart", result.autostart, what, error) ||
        !optionalBool(value, "hud", result.hud, what, error) || !optionalText(value, "label", result.label, what, error))
        return false;
    if (!finiteNumber(value.at("seconds"))) return fail(error, what + ": seconds must be a number");
    result.seconds = value.at("seconds").number;
    output = std::move(result);
    return true;
}

bool parseLogicRule(const Json& value, LogicRule& output, std::string& error) {
    std::string what = "Logic rule";
    if (!members(value, {"id", "when", "if", "then", "once", "cooldown"}, {"id", "when", "then"}, what, error)) return false;
    LogicRule result;
    if (!idField(value, "id", result.id, what, error)) return false;
    what += " " + result.id;
    if (!optionalBool(value, "once", result.once, what, error)) return false;
    if (value.contains("cooldown")) {
        if (!finiteNumber(value.at("cooldown"))) return fail(error, what + ": cooldown must be a number of seconds");
        result.cooldown = value.at("cooldown").number;
    }
    const auto& when = value.at("when");
    if (!members(when, {"event", "source"}, {"event"}, what + " when", error)) return false;
    if (!when.at("event").isString()) return fail(error, what + ": when.event must be a text");
    result.when.event = when.at("event").str;
    if (when.contains("source")) {
        if (!when.at("source").isString()) return fail(error, what + ": when.source must be an ID");
        result.when.source = when.at("source").str;
    }
    if (value.contains("if")) {
        const auto& list = value.at("if");
        if (!list.isArray() || list.arr.size() > LevelLogic::maxConditions)
            return fail(error, what + ": if must be a list of at most 8 conditions");
        for (const auto& item : list.arr) {
            if (!members(item, {"variable", "item", "compare", "value"}, {"compare", "value"}, what + " condition", error))
                return false;
            LogicCondition condition;
            if (item.contains("variable") == item.contains("item"))
                return fail(error, what + ": a condition names either a variable or an item");
            if (!idField(item, item.contains("item") ? "item" : "variable",
                         item.contains("item") ? condition.item : condition.variable, what + " condition", error))
                return false;
            if (!item.at("compare").isString()) return fail(error, what + ": compare must be a text");
            condition.compare = item.at("compare").str;
            if (!finiteNumber(item.at("value"))) return fail(error, what + ": condition value must be a number");
            condition.value = item.at("value").number;
            result.conditions.push_back(std::move(condition));
        }
    }
    const auto& list = value.at("then");
    if (!list.isArray() || list.arr.empty() || list.arr.size() > LevelLogic::maxActions)
        return fail(error, what + ": then must be a list of 1 to 16 actions");
    for (const auto& item : list.arr) {
        if (!item.isObject() || !item.at("do").isString())
            return fail(error, what + ": every action needs \"do\"");
        LogicAction action;
        action.kind = item.at("do").str;
        const auto shape = actionShapes().find(action.kind);
        if (shape == actionShapes().end())
            return fail(error, what + ": unknown action " + action.kind +
                " (set, add, message, timer_start, timer_stop, win, lose, hide, show, teleport, servo, item_give, "
                "item_take, level_load, effect, effect_stop, sound, cinematic)");
        const auto& s = shape->second;
        std::vector<const char*> allowed{"do"}, required;
        if (s.target) { allowed.push_back("target"); required.push_back("target"); }
        if (s.value) { allowed.push_back("value"); required.push_back("value"); }
        if (s.text) allowed.push_back("text");
        if (s.at) allowed.push_back("at");
        for (const auto& member : item.obj) {
            bool known = false;
            for (const auto* name : allowed) known = known || member.first == name;
            if (!known) return fail(error, what + ": action " + action.kind + " has no field " + member.first);
        }
        for (const auto* name : required)
            if (!item.contains(name)) return fail(error, what + ": action " + action.kind + " needs " + name);
        if (s.target && !idField(item, "target", action.target, what + " action " + action.kind, error)) return false;
        if (s.value) {
            if (!finiteNumber(item.at("value"))) return fail(error, what + ": action value must be a number");
            action.value = item.at("value").number;
        }
        if (s.text && !optionalText(item, "text", action.text, what, error)) return false;
        if (item.contains("at") && !idField(item, "at", action.at, what + " action " + action.kind, error)) return false;
        if (action.kind == "message" && action.text.empty()) return fail(error, what + ": message needs text");
        result.actions.push_back(std::move(action));
    }
    output = std::move(result);
    return true;
}

bool parseLevelLogic(const Json& value, LevelLogic& output, std::string& error) {
    if (!members(value, {"variables", "timers", "rules"}, {}, "Level logic", error)) return false;
    LevelLogic result;
    auto list = [&](const char* name, std::size_t limit, auto&& each) {
        if (!value.contains(name)) return true;
        const auto& items = value.at(name);
        if (!items.isArray() || items.arr.size() > limit)
            return fail(error, std::string("Level logic: ") + name + " must be a list (at most " + std::to_string(limit) + ")");
        for (const auto& item : items.arr) if (!each(item)) return false;
        return true;
    };
    if (!list("variables", LevelLogic::maxVariables, [&](const Json& item) {
            LogicVariable v; if (!parseLogicVariable(item, v, error)) return false;
            result.variables.push_back(std::move(v)); return true; }) ||
        !list("timers", LevelLogic::maxTimers, [&](const Json& item) {
            LogicTimer t; if (!parseLogicTimer(item, t, error)) return false;
            result.timers.push_back(std::move(t)); return true; }) ||
        !list("rules", LevelLogic::maxRules, [&](const Json& item) {
            LogicRule r; if (!parseLogicRule(item, r, error)) return false;
            result.rules.push_back(std::move(r)); return true; }))
        return false;
    output = std::move(result);
    return true;
}

bool validateLevelLogic(const LevelLogic& logic, const std::set<std::string>& placements,
                        const std::set<std::string>& joints, std::string& error) {
    LogicScope scope;
    scope.placements = &placements;
    scope.joints = &joints;
    return validateLevelLogic(logic, scope, error);
}

bool validateLevelLogic(const LevelLogic& logic, const LogicScope& scope, std::string& error) {
    if (logic.variables.size() > LevelLogic::maxVariables || logic.timers.size() > LevelLogic::maxTimers ||
        logic.rules.size() > LevelLogic::maxRules)
        return fail(error, "Level logic: at most 64 variables, 32 timers and 128 rules");
    const bool gameDoc = scope.gameDocument;
    const std::set<std::string> none;
    const auto& placements = scope.placements ? *scope.placements : none;
    const auto& joints = scope.joints ? *scope.joints : none;
    std::set<std::string> variables, timers, rules;
    const auto declared = [&](const std::string& id) {
        return validId(id) && !isGameScoped(id);
    };
    for (const auto& v : logic.variables) {
        if (!declared(v.id) || !variables.insert(v.id).second) return fail(error, "Invalid or duplicate logic variable: " + v.id);
        if (!std::isfinite(v.initial) || std::abs(v.initial) > valueLimit ||
            (v.minimum && (!std::isfinite(*v.minimum) || std::abs(*v.minimum) > valueLimit)) ||
            (v.maximum && (!std::isfinite(*v.maximum) || std::abs(*v.maximum) > valueLimit)))
            return fail(error, "Logic variable " + v.id + ": numbers must be finite (at most 1e9)");
        if (v.minimum && v.maximum && *v.minimum > *v.maximum)
            return fail(error, "Logic variable " + v.id + ": min is larger than max");
        if ((v.minimum && v.initial < *v.minimum) || (v.maximum && v.initial > *v.maximum))
            return fail(error, "Logic variable " + v.id + ": initial lies outside min..max");
        if (!v.label.empty() && !validText(v.label, LevelLogic::maxText)) return fail(error, "Logic variable " + v.id + ": bad label");
    }
    for (const auto& t : logic.timers) {
        if (!declared(t.id) || !timers.insert(t.id).second) return fail(error, "Invalid or duplicate logic timer: " + t.id);
        if (!(t.seconds >= 0.05 && t.seconds <= 86400)) return fail(error, "Logic timer " + t.id + ": seconds 0.05 .. 86400");
        if (!t.label.empty() && !validText(t.label, LevelLogic::maxText)) return fail(error, "Logic timer " + t.id + ": bad label");
    }
    // Names: level-local ones plain, game-wide ones "game.<id>".
    const auto variableKnown = [&](const std::string& id, std::string& why) {
        if (isGameScoped(id)) {
            const auto name = gameScopedName(id);
            if (!validId(name)) { why = "bad name \"" + id + "\""; return false; }
            if (gameDoc) { if (logic.variable(name)) return true; }
            else if (!scope.game || scope.game->logic.variable(name)) return true;
            why = "unknown game variable \"" + id + "\""; return false;
        }
        if (gameDoc) { why = "game rules name their variables \"game." + id + "\""; return false; }
        if (logic.variable(id)) return true;
        why = "unknown variable \"" + id + "\""; return false;
    };
    const auto timerKnown = [&](const std::string& id, std::string& why) {
        if (isGameScoped(id)) {
            const auto name = gameScopedName(id);
            if (!validId(name)) { why = "bad name \"" + id + "\""; return false; }
            if (gameDoc) { if (logic.timer(name)) return true; }
            else if (!scope.game || scope.game->logic.timer(name)) return true;
            why = "unknown game timer \"" + id + "\""; return false;
        }
        if (gameDoc) { why = "game rules name their timers \"game." + id + "\""; return false; }
        if (logic.timer(id)) return true;
        why = "unknown timer \"" + id + "\""; return false;
    };
    const auto itemKnown = [&](const std::string& id, std::string& why) {
        if (!validId(id)) { why = "bad item name \"" + id + "\""; return false; }
        if (!scope.game || scope.game->item(id)) return true;
        why = "unknown item \"" + id + "\" (items are defined in the game document)"; return false;
    };
    const auto placementKnown = [&](const std::string& id, const char* what, std::string& why) {
        if (gameDoc) { why = "game rules cannot name placements (\"" + id + "\")"; return false; }
        if (placements.count(id)) return true;
        why = std::string(what) + " \"" + id + "\" is not a placement of this level"; return false;
    };
    for (const auto& r : logic.rules) {
        const std::string what = "Logic rule " + r.id + ": ";
        std::string why;
        if (!validId(r.id) || !rules.insert(r.id).second) return fail(error, "Invalid or duplicate logic rule: " + r.id);
        if (!(r.cooldown >= 0 && r.cooldown <= 3600)) return fail(error, what + "cooldown must be 0 .. 3600 seconds");
        const auto& e = r.when;
        if (!validLogicEvent(e.event))
            return fail(error, what + "unknown event " + e.event +
                " (start, zone_enter, zone_exit, zone_use, zone_stay, npc_touch, timer, variable, item, item_use, cinematic_event, cinematic_end)");
        if (e.event == "start" && !e.source.empty()) return fail(error, what + "start has no source");
        if (placementEvent(e.event) &&
            !placementKnown(e.source, e.event == "npc_touch" ? "NPC" : "zone", why)) return fail(error, what + why);
        if ((e.event == "cinematic_event" || e.event == "cinematic_end") && !validId(e.source)) return fail(error, what + e.event + " needs the event or the cinematic as source");
        if (e.event == "timer" && !timerKnown(e.source, why)) return fail(error, what + why);
        if (e.event == "variable" && !variableKnown(e.source, why)) return fail(error, what + why);
        if ((e.event == "item" || e.event == "item_use") && !itemKnown(e.source, why)) return fail(error, what + why);
        if (r.conditions.size() > LevelLogic::maxConditions || r.actions.empty() || r.actions.size() > LevelLogic::maxActions)
            return fail(error, what + "up to 8 conditions and 1 to 16 actions");
        for (const auto& c : r.conditions) {
            if (c.item.empty() == c.variable.empty()) return fail(error, what + "a condition names either a variable or an item");
            if (!c.item.empty() ? !itemKnown(c.item, why) : !variableKnown(c.variable, why)) return fail(error, what + why);
            if (!validLogicCompare(c.compare)) return fail(error, what + "compare must be == != < <= > or >=");
            if (!std::isfinite(c.value) || std::abs(c.value) > valueLimit) return fail(error, what + "bad condition value");
        }
        for (const auto& a : r.actions) {
            const auto shape = actionShapes().find(a.kind);
            if (shape == actionShapes().end()) return fail(error, what + "unknown action " + a.kind);
            const auto kind = shape->second.target;
            if (kind == 'v' && !variableKnown(a.target, why)) return fail(error, what + why);
            if (kind == 't' && !timerKnown(a.target, why)) return fail(error, what + why);
            if (kind == 'p' && !placementKnown(a.target, "target", why)) return fail(error, what + why);
            if (kind == 'j') {
                if (gameDoc) return fail(error, what + "game rules cannot move joints");
                if (!joints.count(a.target)) return fail(error, what + "unknown joint \"" + a.target + "\"");
            }
            if (kind == 'i') {
                if (!itemKnown(a.target, why)) return fail(error, what + why);
                if (!(a.value >= 1 && a.value <= 1e6 && a.value == std::floor(a.value)))
                    return fail(error, what + a.kind + " needs a whole number of pieces (1 .. 1000000)");
            }
            if (kind == 'l') {
                if (!validId(a.target)) return fail(error, what + "level_load needs a level ID");
                if (scope.levels && !scope.levels->count(a.target))
                    return fail(error, what + "\"" + a.target + "\" is not a playable level of this project");
                if (!a.at.empty() && !validId(a.at)) return fail(error, what + "level_load at must be a placement ID");
            } else if (kind == 'e') {
                if (!validId(a.target)) return fail(error, what + a.kind + " needs an effect asset ID");
                if (!a.at.empty() && !validId(a.at)) return fail(error, what + a.kind + " at must be a placement ID");
            } else if (kind == 's') {
                if (!validId(a.target)) return fail(error, what + "sound needs a sound asset ID");
                if (!a.at.empty() && !validId(a.at)) return fail(error, what + "sound at must be a placement ID");
            } else if (kind == 'c' && !validId(a.target)) return fail(error, what + "cinematic needs a cinematic asset ID");
            else if (!a.at.empty()) return fail(error, what + "only level_load, effect and sound have \"at\"");
            if (!std::isfinite(a.value) || std::abs(a.value) > valueLimit) return fail(error, what + "bad action value");
            if (a.kind == "message" && !validText(a.text, LevelLogic::maxText)) return fail(error, what + "message needs text");
            if (!a.text.empty() && !validText(a.text, LevelLogic::maxText)) return fail(error, what + "bad text");
        }
    }
    return true;
}

namespace {
std::size_t forget(LevelLogic& logic, const std::string& id, bool placement) {
    std::size_t changed = 0;
    for (auto& rule : logic.rules) {
        const auto before = rule.actions.size();
        rule.actions.erase(std::remove_if(rule.actions.begin(), rule.actions.end(), [&](const LogicAction& a) {
            const auto shape = actionShapes().find(a.kind);
            const char kind = shape == actionShapes().end() ? 0 : shape->second.target;
            return a.target == id && (placement ? kind == 'p' : kind == 'j');
        }), rule.actions.end());
        if (rule.actions.size() != before) ++changed;
    }
    const auto before = logic.rules.size();
    logic.rules.erase(std::remove_if(logic.rules.begin(), logic.rules.end(), [&](const LogicRule& r) {
        return r.actions.empty() ||
               (placement && placementEvent(r.when.event) && r.when.source == id);
    }), logic.rules.end());
    return changed + (before - logic.rules.size());
}
} // namespace

std::size_t forgetLogicPlacement(LevelLogic& logic, const std::string& placement) { return forget(logic, placement, true); }
std::size_t forgetLogicJoint(LevelLogic& logic, const std::string& joint) { return forget(logic, joint, false); }

std::string describeLogicRule(const LogicRule& rule) {
    std::string out = "Wenn ";
    const auto& e = rule.when;
    if (e.event == "start") out += "das Spiel startet";
    else if (e.event == "zone_enter") out += "jemand \"" + e.source + "\" betritt";
    else if (e.event == "zone_exit") out += "jemand \"" + e.source + "\" verlässt";
    else if (e.event == "npc_touch") out += "\"" + e.source + "\" den Spieler berührt";
    else if (e.event == "timer") out += "Zeit \"" + e.source + "\" abläuft";
    else if (e.event == "variable") out += "sich \"" + e.source + "\" ändert";
    else if (e.event == "zone_use") out += "der Spieler in \"" + e.source + "\" etwas benutzt";
    else if (e.event == "zone_stay") out += "der Spieler in \"" + e.source + "\" ist";
    else if (e.event == "item") out += "sich die Zahl \"" + e.source + "\" ändert";
    else if (e.event == "cinematic_event") out += "eine Zwischenszene \"" + e.source + "\" meldet";
    else if (e.event == "cinematic_end") out += "die Zwischenszene \"" + e.source + "\" vorbei ist";
    else if (e.event == "item_use") out += "der Spieler \"" + e.source + "\" benutzt";
    else out += e.event;
    for (std::size_t i = 0; i < rule.conditions.size(); ++i) {
        const auto& c = rule.conditions[i];
        out += (i == 0 ? " und " : ", ") + (c.item.empty() ? c.variable : "Anzahl " + c.item) + " " + c.compare + " " +
               number(c.value);
    }
    out += ": ";
    for (std::size_t i = 0; i < rule.actions.size(); ++i) {
        const auto& a = rule.actions[i];
        if (i) out += ", ";
        if (a.kind == "set") out += a.target + " = " + number(a.value);
        else if (a.kind == "add") out += a.target + (a.value < 0 ? " - " + number(-a.value) : " + " + number(a.value));
        else if (a.kind == "message") out += "Meldung \"" + a.text + "\"";
        else if (a.kind == "timer_start") out += "Zeit \"" + a.target + "\" starten";
        else if (a.kind == "timer_stop") out += "Zeit \"" + a.target + "\" anhalten";
        else if (a.kind == "win") out += "gewonnen";
        else if (a.kind == "lose") out += "verloren";
        else if (a.kind == "hide") out += "\"" + a.target + "\" verstecken";
        else if (a.kind == "show") out += "\"" + a.target + "\" zeigen";
        else if (a.kind == "teleport") out += "Spieler zu \"" + a.target + "\"";
        else if (a.kind == "servo") out += "Gelenk \"" + a.target + "\" auf " + number(a.value);
        else if (a.kind == "item_give") out += number(a.value) + " × \"" + a.target + "\" bekommen";
        else if (a.kind == "item_take") out += number(a.value) + " × \"" + a.target + "\" abgeben";
        else if (a.kind == "level_load") out += "Level \"" + a.target + "\" laden" + (a.at.empty() ? "" : " (bei \"" + a.at + "\")");
        else if (a.kind == "effect") out += "Effekt \"" + a.target + "\" starten" + (a.at.empty() ? "" : " (bei \"" + a.at + "\")");
        else if (a.kind == "effect_stop") out += "Effekt \"" + a.target + "\" stoppen";
        else if (a.kind == "sound") out += "Klang \"" + a.target + "\" abspielen" + (a.at.empty() ? "" : " (bei \"" + a.at + "\")");
        else if (a.kind == "cinematic") out += "Zwischenszene \"" + a.target + "\" zeigen";
        else out += a.kind;
    }
    if (rule.once) out += " (nur einmal)";
    if (rule.cooldown > 0) out += " (höchstens alle " + number(rule.cooldown) + " s)";
    return out;
}

} // namespace fuhgame::project

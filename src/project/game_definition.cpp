#include <fuhgame/project/cinematic.hpp>
#include <fuhgame/project/game_definition.hpp>
#include <fuhgame/project/effect_definition.hpp>
#include <fuhgame/project/level.hpp>
#include "document_files.hpp"
#include "document_validation.hpp"

#include <cmath>

namespace fuhgame::project {
using namespace detail;

namespace {
constexpr std::size_t maxGameBytes = 1024 * 1024;
Json boolValue(bool value) { Json out; out.type = Json::Type::Bool; out.boolean = value; return out; }
bool known(const Json& value, std::initializer_list<const char*> allowed, const std::string& what, std::string& error) {
    if (!value.isObject()) return fail(error, what + " must be an object");
    for (const auto& member : value.obj) {
        bool found = false;
        for (const auto* name : allowed) found = found || member.first == name;
        if (!found) return fail(error, what + ": unknown field " + member.first);
    }
    return true;
}
} // namespace

const GameItem* GameDefinition::item(const std::string& id) const noexcept {
    for (const auto& entry : items) if (entry.id == id) return &entry;
    return nullptr;
}

Json gameItemJson(const GameItem& item) {
    auto out = objectValue();
    out.obj["id"] = stringValue(item.id);
    if (!item.label.empty()) out.obj["label"] = stringValue(item.label);
    if (item.initial != 0) out.obj["initial"] = numberValue(item.initial);
    if (item.maximum != 99) out.obj["max"] = numberValue(item.maximum);
    if (!item.hud) out.obj["hud"] = boolValue(false);
    if (item.usable) out.obj["usable"] = boolValue(true);
    return out;
}

bool parseGameItem(const Json& value, GameItem& output, std::string& error) {
    const std::string what = "Game item";
    if (!known(value, {"id", "label", "initial", "max", "hud", "usable"}, what, error)) return false;
    GameItem item;
    if (!value.at("id").isString()) return fail(error, what + ": id must be an ID (a-z, 0-9, - _ .)");
    item.id = value.at("id").str;
    if (value.contains("label")) {
        if (!value.at("label").isString()) return fail(error, what + " " + item.id + ": label must be a text");
        item.label = value.at("label").str;
    }
    for (const char* name : {"initial", "max"}) {
        if (!value.contains(name)) continue;
        const auto& number = value.at(name);
        if (!number.isNumber() || !std::isfinite(number.number)) return fail(error, what + " " + item.id + ": " + name + " must be a number");
        (name[0] == 'i' ? item.initial : item.maximum) = number.number;
    }
    for (const char* name : {"hud", "usable"}) {
        if (!value.contains(name)) continue;
        if (!value.at(name).isBool()) return fail(error, what + " " + item.id + ": " + name + " must be true or false");
        (name[0] == 'h' ? item.hud : item.usable) = value.at(name).boolean;
    }
    output = std::move(item);
    return true;
}

Json gameDefinitionJson(const GameDefinition& game) {
    auto out = levelLogicJson(game.logic), items = arrayValue();
    for (const auto& item : game.items) items.arr.push_back(gameItemJson(item));
    out.obj["formatVersion"] = numberValue(GameDefinition::currentFormatVersion);
    out.obj["items"] = std::move(items);
    if (game.keepLevels) out.obj["keepLevels"] = boolValue(true);
    if (!game.credits.empty()) {
        auto credits = arrayValue();
        for (const auto& line : game.credits) credits.arr.push_back(stringValue(line));
        out.obj["credits"] = std::move(credits);
    }
    if (!game.modes.empty()) {
        auto modes = arrayValue();
        for (const auto& mode : game.modes) {
            auto starts = arrayValue();
            for (const auto& start : mode.starts) {
                auto entry = objectValue();
                entry.obj["level"] = stringValue(start.level);
                entry.obj["title"] = stringValue(start.title);
                starts.arr.push_back(std::move(entry));
            }
            auto entry = objectValue();
            entry.obj["id"] = stringValue(mode.id);
            entry.obj["title"] = stringValue(mode.title);
            entry.obj["starts"] = std::move(starts);
            modes.arr.push_back(std::move(entry));
        }
        out.obj["modes"] = std::move(modes);
    }
    if (!game.controls.empty()) {
        Json controls;
        controls.type = Json::Type::Array;
        for (const auto& control : game.controls) {
            auto entry = objectValue();
            entry.obj["key"] = stringValue(control.key);
            entry.obj["title"] = stringValue(control.title);
            if (!control.pad.empty()) entry.obj["pad"] = stringValue(control.pad);
            controls.arr.push_back(std::move(entry));
        }
        out.obj["controls"] = std::move(controls);
    }
    return out;
}

bool parseGameDefinition(const Json& value, GameDefinition& output, std::string& error) {
    if (!known(value, {"formatVersion", "variables", "timers", "rules", "items", "keepLevels", "credits", "modes", "controls"}, "Game document", error)) return false;
    if (!value.at("formatVersion").isNumber() || value.at("formatVersion").number != GameDefinition::currentFormatVersion)
        return fail(error, "Game document: unsupported formatVersion (expected 1)");
    GameDefinition game;
    auto logic = value;
    logic.obj.erase("formatVersion");
    logic.obj.erase("items");
    logic.obj.erase("keepLevels");
    logic.obj.erase("credits");
    logic.obj.erase("modes");
    logic.obj.erase("controls");
    if (!parseLevelLogic(logic, game.logic, error)) return false;
    if (value.contains("keepLevels")) {
        if (!value.at("keepLevels").isBool()) return fail(error, "Game document: keepLevels must be true or false");
        game.keepLevels = value.at("keepLevels").boolean;
    }
    if (value.contains("credits")) {
        const auto& credits = value.at("credits");
        if (!credits.isArray() || credits.arr.size() > GameDefinition::maxCredits)
            return fail(error, "Game document: credits must be a list of at most 8 lines");
        for (const auto& line : credits.arr) {
            if (!line.isString() || !validText(line.str, 120)) return fail(error, "Game document: invalid credits line");
            game.credits.push_back(line.str);
        }
    }
    if (value.contains("modes")) {
        const auto& modes = value.at("modes");
        const auto text = [](const Json& from, const char* key, std::string& out) { return from.contains(key) && from.at(key).isString() && (out = from.at(key).str, true); };
        if (!modes.isArray() || modes.arr.size() > GameDefinition::maxModes) return fail(error, "Game document: modes must be a list of at most 4");
        for (const auto& entry : modes.arr) {
            GameMode mode;
            if (!known(entry, {"id", "title", "starts"}, "Game mode", error)) return false;
            if (!text(entry, "id", mode.id) || !text(entry, "title", mode.title) || !entry.contains("starts") || !entry.at("starts").isArray())
                return fail(error, "Game mode: id, title and starts are needed");
            for (const auto& from : entry.at("starts").arr) {
                GameMode::Start start;
                if (!known(from, {"level", "title"}, "Start of game mode " + mode.id, error)) return false;
                if (!text(from, "level", start.level) || !text(from, "title", start.title)) return fail(error, "Game mode " + mode.id + ": a start needs level and title");
                mode.starts.push_back(std::move(start));
            }
            game.modes.push_back(std::move(mode));
        }
    }
    if (value.contains("controls")) {
        const auto& controls = value.at("controls");
        if (!controls.isArray() || controls.arr.size() > GameDefinition::maxControls) return fail(error, "Game document: controls must be a list of at most 32");
        for (const auto& entry : controls.arr) {
            if (!known(entry, {"key", "title", "pad"}, "Control", error)) return false;
            if (!entry.contains("key") || !entry.at("key").isString() || !entry.contains("title") || !entry.at("title").isString() || !validText(entry.at("title").str, 60))
                return fail(error, "Control: key and title are needed");
            for (const auto& other : game.controls) if (other.key == entry.at("key").str) return fail(error, "Control: key " + other.key + " is there twice");
            const std::string pad = entry.contains("pad") ? entry.at("pad").str : "";
            if (!pad.empty()) for (const auto& other : game.controls) if (other.pad == pad) return fail(error, "Control: button " + pad + " is there twice");
            game.controls.push_back({entry.at("key").str, entry.at("title").str, pad});
        }
    }
    if (value.contains("items")) {
        const auto& items = value.at("items");
        if (!items.isArray() || items.arr.size() > GameDefinition::maxItems)
            return fail(error, "Game document: items must be a list of at most 64");
        for (const auto& entry : items.arr) {
            GameItem item;
            if (!parseGameItem(entry, item, error)) return false;
            game.items.push_back(std::move(item));
        }
    }
    output = std::move(game);
    return true;
}

bool validateGameDefinition(const GameDefinition& game, const std::set<std::string>* levels, std::string& error) {
    if (game.items.size() > GameDefinition::maxItems) return fail(error, "Game document: at most 64 items");
    std::set<std::string> ids;
    for (const auto& item : game.items) {
        if (!validId(item.id) || isGameScoped(item.id) || !ids.insert(item.id).second)
            return fail(error, "Invalid or duplicate game item: " + item.id);
        if (!item.label.empty() && !validText(item.label, LevelLogic::maxText))
            return fail(error, "Game item " + item.id + ": bad label");
        if (!(item.maximum >= 1 && item.maximum <= 1e6 && item.maximum == std::floor(item.maximum)))
            return fail(error, "Game item " + item.id + ": max must be a whole number 1 .. 1000000");
        if (!(item.initial >= 0 && item.initial <= item.maximum && item.initial == std::floor(item.initial)))
            return fail(error, "Game item " + item.id + ": initial must be a whole number 0 .. max");
    }
    std::set<std::string> modes;
    for (const auto& mode : game.modes) {
        if (!validId(mode.id) || !modes.insert(mode.id).second) return fail(error, "Invalid or duplicate game mode: " + mode.id);
        if (!validText(mode.title, 40)) return fail(error, "Game mode " + mode.id + ": bad title");
        if (mode.starts.empty() || mode.starts.size() > GameDefinition::maxStarts) return fail(error, "Game mode " + mode.id + ": 1 to 24 starts are needed");
        for (const auto& start : mode.starts) {
            if (!validText(start.title, 40)) return fail(error, "Game mode " + mode.id + ": bad title of a start");
            if (!validId(start.level) || (levels && !levels->count(start.level))) return fail(error, "Game mode " + mode.id + ": unknown level " + start.level);
        }
    }
    LogicScope scope;
    scope.game = &game;
    scope.levels = levels;
    scope.gameDocument = true;
    return validateLevelLogic(game.logic, scope, error);
}

bool loadGameDefinition(const std::filesystem::path& root, const Manifest& manifest, GameDefinition& output,
                        std::string& error) {
    if (manifest.game.empty()) { output = {}; error.clear(); return true; }
    std::string text;
    if (!readProjectDocument(root, manifest.game, maxGameBytes, text, error)) return false;
    Json value;
    if (!fuhglgraphics::io::parseJson(text, value, &error) || !uniqueObjectKeys(text, error))
        return fail(error, "Game document " + manifest.game + ": " + error);
    GameDefinition game;
    if (!parseGameDefinition(value, game, error) || !validateGameDefinition(game, nullptr, error)) {
        error = manifest.game + ": " + error;
        return false;
    }
    output = std::move(game);
    return true;
}

bool saveGameDefinition(const std::filesystem::path& root, const Manifest& manifest, const GameDefinition& game,
                        std::string& error) {
    if (manifest.game.empty()) return fail(error, "The project has no game document");
    if (!validateGameDefinition(game, nullptr, error)) return false;
    for (const auto& asset : manifest.assets)
        if (asset.path == manifest.game) return fail(error, "The game document cannot be a manifest asset");
    const auto text = fuhglgraphics::io::writeJson(gameDefinitionJson(game)) + "\n";
    if (text.size() > maxGameBytes) return fail(error, "Game document exceeds 1 MiB");
    return writeProjectDocument(root, manifest.game, text, error);
}

bool loadGameProject(const std::filesystem::path& root, const Manifest& manifest, GameProject& output,
                     std::string& error, const QuestNodeRegistry& registry) {
    GameProject project;
    if (!validateEffectAssets(root, manifest, error) || !validateCinematicAssets(root, manifest, error)) return false;
    if (!loadGameDefinition(root, manifest, project.game, error)) return false;
    if (!loadQuestCatalog(root, manifest, project.quests, error, registry)) return false;
    std::map<std::string, LevelDocument> levels;
    std::set<std::string> levelIds;
    for (const auto& path : playableLevels(manifest)) {
        LevelDocument level;
        if (!loadLevel(root, path, manifest, level, error)) return fail(error, path + ": " + error);
        if (!levelIds.insert(level.id).second) return fail(error, "Two playable levels share the ID " + level.id);
        if (path == manifest.startLevel) project.startLevelId = level.id;
        project.levelPaths[level.id] = path;
        auto& placements = project.levelEntryPlacements[level.id];
        for (const auto& placement : level.authored) placements.insert(placement.id);
        levels.emplace(level.id, std::move(level));
    }
    if (!validateGameDefinition(project.game, &levelIds, error)) return fail(error, manifest.game + ": " + error);
    const auto checkTargets = [&](const LevelLogic& logic, const std::string& where) {
        for (const auto& rule : logic.rules)
            for (const auto& action : rule.actions)
                if (action.kind == "level_load" && !action.at.empty()) {
                    const auto& target = levels.at(action.target);
                    bool found = false;
                    for (const auto& placement : target.authored) found = found || placement.id == action.at;
                    if (!found) return fail(error, where + ": rule " + rule.id + ": level " + action.target +
                                                       " has no placement \"" + action.at + "\"");
                }
        return true;
    };
    if (!checkTargets(project.game.logic, manifest.game)) return false;
    for (const auto& entry : levels) {
        const auto& level = entry.second;
        std::set<std::string> placements, joints;
        for (const auto& placement : level.authored) placements.insert(placement.id);
        for (const auto& joint : level.joints) joints.insert(joint.id);
        LogicScope scope;
        scope.placements = &placements;
        scope.joints = &joints;
        scope.game = &project.game;
        scope.levels = &levelIds;
        const auto& path = project.levelPaths.at(entry.first);
        if (!validateLevelLogic(level.logic, scope, error)) return fail(error, path + ": " + error);
        if (!checkTargets(level.logic, path)) return false;
    }
    output = std::move(project);
    error.clear();
    return true;
}

} // namespace fuhgame::project


#include <fuhgame/runtime/save_game.hpp>
#include <fuhgame/runtime/play_session.hpp>
#include "../project/document_validation.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>

namespace fuhgame::runtime {
using namespace project::detail;
using fuhgl::math::Quat;
using fuhgl::math::Vec3;

namespace {
constexpr std::size_t maxSaveBytes = 4u << 20;

Json boolValue(bool value) { Json out; out.type = Json::Type::Bool; out.boolean = value; return out; }
Json vec(Vec3 v) {
    auto out = arrayValue();
    out.arr = {numberValue(v.x), numberValue(v.y), numberValue(v.z)};
    return out;
}
Json quat(Quat q) {
    auto out = arrayValue();
    out.arr = {numberValue(q.x), numberValue(q.y), numberValue(q.z), numberValue(q.w)};
    return out;
}
bool readVec(const Json& value, Vec3& out) {
    if (!value.isArray() || value.size() != 3) return false;
    for (std::size_t i = 0; i < 3; ++i)
        if (!value[i].isNumber() || !std::isfinite(value[i].number) || std::abs(value[i].number) > 1e7) return false;
    out = {float(value[0].number), float(value[1].number), float(value[2].number)};
    return true;
}
bool readQuat(const Json& value, Quat& out) {
    if (!value.isArray() || value.size() != 4) return false;
    for (std::size_t i = 0; i < 4; ++i) if (!value[i].isNumber() || !std::isfinite(value[i].number)) return false;
    out.x = float(value[0].number); out.y = float(value[1].number); out.z = float(value[2].number); out.w = float(value[3].number);
    return true;
}
} // namespace

std::string levelFingerprint(const project::LevelDocument& level, const project::Manifest& manifest) {
    std::string text, error;
    if (!project::encodeLevel(level, manifest, text, error)) text = level.id;
    std::uint64_t hash = 1469598103934665603ull; // FNV-1a
    for (const unsigned char c : text) { hash ^= c; hash *= 1099511628211ull; }
    char out[17];
    std::snprintf(out, sizeof out, "%016llx", static_cast<unsigned long long>(hash));
    return out;
}

SaveGame captureSaveGame(const PlayObjects& objects, const GameLogic& logic, const DungeonDoors* doors,
                         const physics::CharacterState& player, std::uint64_t tick) {
    SaveGame save;
    save.tick = tick;
    save.player = player;
    for (std::size_t i = 0; i < objects.bodies().count(); ++i)
        save.bodies.push_back({objects.objects()[objects.bodyObject(i)].placement, objects.bodies().state(i)});
    for (std::size_t i = 0; i < objects.triggers().count(); ++i)
        save.zones.push_back({objects.objects()[objects.triggerObject(i)].placement, objects.triggers().occupied(i),
                              objects.triggers().fired(i)});
    if (doors) for (std::size_t i = 0; i < doors->count(); ++i) save.doors.push_back(doors->open(i));
    save.logic = logic.snapshot();
    return save;
}

bool applySaveGame(const SaveGame& save, PlayObjects& objects, physics::CollisionWorld& world, GameLogic& logic,
                   DungeonDoors* doors, std::string& error) {
    if (save.bodies.size() != objects.bodies().count() || save.zones.size() != objects.triggers().count() ||
        save.doors.size() != (doors ? doors->count() : 0))
        return fail(error, "The save game does not match this level (bodies, zones or doors differ)");
    for (std::size_t i = 0; i < save.bodies.size(); ++i)
        if (save.bodies[i].placement != objects.objects()[objects.bodyObject(i)].placement)
            return fail(error, "The save game does not match this level (body " + save.bodies[i].placement + ")");
    for (std::size_t i = 0; i < save.zones.size(); ++i)
        if (save.zones[i].placement != objects.objects()[objects.triggerObject(i)].placement)
            return fail(error, "The save game does not match this level (zone " + save.zones[i].placement + ")");
    if (!logic.restore(save.logic, error)) return false;
    for (std::size_t i = 0; i < save.bodies.size(); ++i)
        if (!objects.restoreBody(i, save.bodies[i].state, world))
            return fail(error, "Cannot restore body " + save.bodies[i].placement);
    for (std::size_t i = 0; i < save.zones.size(); ++i) objects.restoreTrigger(i, save.zones[i].occupied, save.zones[i].fired);
    for (std::size_t i = 0; i < save.doors.size(); ++i)
        if (!doors->setOpen(i, save.doors[i], world)) return fail(error, "Cannot restore a door");
    return true;
}

namespace {
/// `now` in its order, each entry replaced by the saved one of the same name. Names that occur several
/// times pair up in order.
template <class T>
std::size_t fitByName(std::vector<T>& saved, std::vector<T> now) {
    std::size_t changed = 0;
    std::vector<bool> used(saved.size());
    std::multimap<std::string, std::size_t> places;
    for (std::size_t i = 0; i < saved.size(); ++i) places.emplace(saved[i].placement, i);
    for (auto& entry : now) {
        const auto found = places.find(entry.placement);
        if (found == places.end()) { ++changed; continue; }
        entry = saved[found->second];
        used[found->second] = true;
        places.erase(found);
    }
    changed += std::size_t(std::count(used.begin(), used.end(), false));
    saved = std::move(now);
    return changed;
}
}

std::size_t fitSaveGame(SaveGame& save, const PlayObjects& objects, const GameLogic& logic, const DungeonDoors* doors,
                        const std::vector<NpcState>& npcs, const project::GameDefinition* game) {
    const auto fresh = captureSaveGame(objects, logic, doors, save.player, save.tick);
    std::size_t changed = fitByName(save.bodies, fresh.bodies) + fitByName(save.zones, fresh.zones);
    // Doors have no names: another number of them means another dungeon, all start closed again.
    if (save.doors.size() != fresh.doors.size()) save.doors = fresh.doors, ++changed;
    if (!save.npcs.empty() || !npcs.empty()) changed += fitByName(save.npcs, npcs);
    changed += logic.fit(save.logic);
    if (game && save.game.isObject()) changed += GameState::fit(save.game, *game);
    return changed;
}

Json saveGameJson(const SaveGame& save) {
    auto out = objectValue(), bodies = arrayValue(), zones = arrayValue(), doors = arrayValue();
    for (const auto& body : save.bodies) {
        auto b = objectValue();
        b.obj["placement"] = stringValue(body.placement);
        b.obj["center"] = vec(body.state.center);
        b.obj["orientation"] = quat(body.state.orientation);
        b.obj["velocity"] = vec(body.state.velocity);
        b.obj["angularVelocity"] = vec(body.state.angularVelocity);
        b.obj["lost"] = boolValue(body.state.lost);
        bodies.arr.push_back(std::move(b));
    }
    for (const auto& zone : save.zones) {
        auto z = objectValue();
        z.obj["placement"] = stringValue(zone.placement);
        z.obj["occupied"] = boolValue(zone.occupied);
        z.obj["fired"] = numberValue(zone.fired);
        zones.arr.push_back(std::move(z));
    }
    for (const bool open : save.doors) doors.arr.push_back(boolValue(open));
    auto player = objectValue();
    player.obj["feet"] = vec(save.player.feet);
    player.obj["verticalVelocity"] = numberValue(save.player.verticalVelocity);
    player.obj["grounded"] = boolValue(save.player.grounded);
    out.obj["format"] = stringValue("fuhgame-save");
    out.obj["formatVersion"] = numberValue(SaveGame::formatVersion);
    out.obj["project"] = stringValue(save.projectId);
    out.obj["level"] = stringValue(save.levelId);
    out.obj["levelFingerprint"] = stringValue(save.levelFingerprint);
    out.obj["tick"] = numberValue(static_cast<double>(save.tick));
    out.obj["player"] = std::move(player);
    out.obj["bodies"] = std::move(bodies);
    out.obj["zones"] = std::move(zones);
    out.obj["doors"] = std::move(doors);
    out.obj["logic"] = save.logic;
    if (!save.npcs.empty()) {
        auto npcs = arrayValue();
        for (const auto& npc : save.npcs) {
            auto n = objectValue();
            n.obj["placement"] = stringValue(npc.placement);
            n.obj["feet"] = vec(npc.feet);
            n.obj["yaw"] = numberValue(npc.yaw);
            n.obj["mode"] = stringValue(npcModeName(npc.mode));
            n.obj["leg"] = numberValue(npc.leg);
            n.obj["lastSeen"] = vec(npc.lastSeen);
            n.obj["touching"] = boolValue(npc.touching);
            npcs.arr.push_back(std::move(n));
        }
        out.obj["npcs"] = std::move(npcs);
    }
    if (save.game.isObject()) out.obj["game"] = save.game;
    if (save.narrative.isObject()) out.obj["narrative"] = save.narrative;
    if (save.scene.isObject()) out.obj["scene"] = save.scene;
    return out;
}

bool parseSaveGame(const Json& v, SaveGame& output, std::string& error) {
    Json base = v; // "npcs", "game", "narrative" and "scene" are optional
    if (base.isObject()) { base.obj.erase("npcs"); base.obj.erase("game"); base.obj.erase("narrative"); base.obj.erase("scene"); }
    if (!exactFields(base, {"format", "formatVersion", "project", "level", "levelFingerprint", "tick", "player", "bodies", "zones",
                         "doors", "logic"}) ||
        v.at("format").str != "fuhgame-save" || !v.at("formatVersion").isNumber() ||
        v.at("formatVersion").number != SaveGame::formatVersion || !v.at("project").isString() || !v.at("level").isString() ||
        !v.at("levelFingerprint").isString() || !v.at("tick").isNumber() || v.at("tick").number < 0 ||
        !v.at("bodies").isArray() || !v.at("zones").isArray() || !v.at("doors").isArray() || !v.at("logic").isObject() ||
        v.at("bodies").size() > 4096 || v.at("zones").size() > 4096 || v.at("doors").size() > 4096)
        return fail(error, "Not a FuhGame save game (format fuhgame-save, version 1)");
    SaveGame save;
    save.projectId = v.at("project").str;
    save.levelId = v.at("level").str;
    save.levelFingerprint = v.at("levelFingerprint").str;
    save.tick = static_cast<std::uint64_t>(v.at("tick").number);
    const auto& p = v.at("player");
    if (!exactFields(p, {"feet", "verticalVelocity", "grounded"}) || !readVec(p.at("feet"), save.player.feet) ||
        !p.at("verticalVelocity").isNumber() || !std::isfinite(p.at("verticalVelocity").number) || !p.at("grounded").isBool())
        return fail(error, "Save game: bad player");
    save.player.verticalVelocity = float(p.at("verticalVelocity").number);
    save.player.grounded = p.at("grounded").boolean;
    for (const auto& b : v.at("bodies").arr) {
        SaveGame::Body body;
        if (!exactFields(b, {"placement", "center", "orientation", "velocity", "angularVelocity", "lost"}) ||
            !b.at("placement").isString() || !readVec(b.at("center"), body.state.center) ||
            !readQuat(b.at("orientation"), body.state.orientation) || !readVec(b.at("velocity"), body.state.velocity) ||
            !readVec(b.at("angularVelocity"), body.state.angularVelocity) || !b.at("lost").isBool())
            return fail(error, "Save game: bad body");
        body.placement = b.at("placement").str;
        body.state.lost = b.at("lost").boolean;
        save.bodies.push_back(std::move(body));
    }
    for (const auto& z : v.at("zones").arr) {
        if (!exactFields(z, {"placement", "occupied", "fired"}) || !z.at("placement").isString() || !z.at("occupied").isBool() ||
            !z.at("fired").isNumber() || z.at("fired").number < 0 || z.at("fired").number > 4e9)
            return fail(error, "Save game: bad zone");
        save.zones.push_back({z.at("placement").str, z.at("occupied").boolean, unsigned(z.at("fired").number)});
    }
    for (const auto& d : v.at("doors").arr) {
        if (!d.isBool()) return fail(error, "Save game: bad door");
        save.doors.push_back(d.boolean);
    }
    save.logic = v.at("logic");
    if (v.contains("scene")) {
        if (!v.at("scene").isObject()) return fail(error, "Save game: bad scene");
        save.scene = v.at("scene");
    }
    if (v.contains("narrative")) {
        if (!v.at("narrative").isObject()) return fail(error, "Save game: bad narrative state");
        save.narrative = v.at("narrative");
    }
    if (v.contains("game")) {
        if (!v.at("game").isObject()) return fail(error, "Save game: bad game state");
        save.game = v.at("game");
    }
    if (v.contains("npcs")) {
        const auto& list = v.at("npcs");
        if (!list.isArray() || list.size() > 4096) return fail(error, "Save game: bad npcs");
        for (const auto& n : list.arr) {
            NpcState npc;
            if (!exactFields(n, {"placement", "feet", "yaw", "mode", "leg", "lastSeen", "touching"}) ||
                !n.at("placement").isString() || !readVec(n.at("feet"), npc.feet) || !n.at("yaw").isNumber() ||
                !std::isfinite(n.at("yaw").number) || !n.at("mode").isString() || !n.at("leg").isNumber() ||
                !readVec(n.at("lastSeen"), npc.lastSeen) || !n.at("touching").isBool())
                return fail(error, "Save game: bad npc");
            const std::string& mode = n.at("mode").str;
            bool known = false;
            for (auto m : {NpcMode::Idle, NpcMode::Patrol, NpcMode::Chase, NpcMode::Search, NpcMode::Return})
                if (mode == npcModeName(m)) { npc.mode = m; known = true; }
            if (!known) return fail(error, "Save game: bad npc mode " + mode);
            npc.placement = n.at("placement").str;
            npc.yaw = float(n.at("yaw").number);
            npc.leg = n.at("leg").number == 0 ? 0 : 1;
            npc.touching = n.at("touching").boolean;
            save.npcs.push_back(std::move(npc));
        }
    }
    output = std::move(save);
    return true;
}

std::filesystem::path saveGameDirectory(const std::string& projectId) {
    namespace fs = std::filesystem;
    const auto env = [](const char* name) -> std::string { const char* value = std::getenv(name); return value ? value : ""; };
    fs::path base;
    if (!env("FUHGAME_SAVE_DIR").empty()) base = env("FUHGAME_SAVE_DIR");
#if defined(_WIN32)
    else if (!env("APPDATA").empty()) base = fs::path(env("APPDATA")) / "FuhGame";
#elif defined(__APPLE__)
    else if (!env("HOME").empty()) base = fs::path(env("HOME")) / "Library" / "Application Support" / "FuhGame";
#else
    else if (!env("XDG_DATA_HOME").empty()) base = fs::path(env("XDG_DATA_HOME")) / "FuhGame";
    else if (!env("HOME").empty()) base = fs::path(env("HOME")) / ".local" / "share" / "FuhGame";
#endif
    else base = fs::temp_directory_path() / "FuhGame";
    return base / (validId(projectId) ? projectId : std::string("project"));
}

std::filesystem::path cacheDirectory(const std::string& projectId) {
    const char* shared = std::getenv("FUHGAME_CACHE_DIR");
    if (!shared || !*shared) return saveGameDirectory(projectId) / "cache";
    return std::filesystem::path(shared) / (validId(projectId) ? projectId : std::string("project"));
}

SoundSettings loadSoundSettings(const std::filesystem::path& folder) {
    SoundSettings settings, read;
    std::ifstream file(folder / "sound.cfg");
    std::string music, sounds;
    if (file >> music >> read.music >> sounds >> read.sounds && music == "music" && sounds == "sounds")
        settings = {std::clamp(read.music, 0, 10), std::clamp(read.sounds, 0, 10)};
    return settings;
}

bool saveSoundSettings(const std::filesystem::path& folder, const SoundSettings& settings) {
    std::error_code code;
    std::filesystem::create_directories(folder, code);
    std::ofstream file(folder / "sound.cfg", std::ios::trunc);
    file << "music " << settings.music << "\nsounds " << settings.sounds << '\n';
    return bool(file);
}

namespace {
bool readFile(const std::filesystem::path& path, SaveGame& save, std::string& error) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return fail(error, "Cannot read " + path.filename().string());
    std::ostringstream text;
    text << file.rdbuf();
    if (text.str().size() > maxSaveBytes) return fail(error, "Save game too large");
    Json value;
    return fuhglgraphics::io::parseJson(text.str(), value, &error) && parseSaveGame(value, save, error);
}
}

bool writeSaveGame(const std::filesystem::path& folder, const std::string& slot, const SaveGame& save, std::string& error) {
    namespace fs = std::filesystem;
    if (!validId(slot)) return fail(error, "Save slot must be an ID (a-z, 0-9, - _ .)");
    std::error_code code;
    fs::create_directories(folder, code);
    if (code) return fail(error, "Cannot create the save folder " + folder.string());
    const auto target = folder / (slot + ".json");
    const auto temporary = folder / (slot + ".json.tmp");
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        file << fuhglgraphics::io::writeJson(saveGameJson(save)) << '\n';
        if (!file) return fail(error, "Cannot write " + temporary.string());
    }
    if (SaveGame before; readFile(target, before, error)) // a damaged file never replaces the good backup
        fs::copy_file(target, folder / (slot + ".json.bak"), fs::copy_options::overwrite_existing, code);
    error.clear();
    fs::rename(temporary, target, code); // replace in one step: a crash never leaves half a save
    if (code) { fs::remove(temporary, code); return fail(error, "Cannot write " + target.string()); }
    return true;
}

bool readSaveGame(const std::filesystem::path& folder, const std::string& slot, SaveGame& save, std::string& error) {
    if (!validId(slot)) return fail(error, "Save slot must be an ID (a-z, 0-9, - _ .)");
    const auto path = folder / (slot + ".json");
    if (std::error_code code; !std::filesystem::exists(path, code)) return fail(error, "No save game " + slot);
    if (readFile(path, save, error)) return true;
    std::string ignored;
    if (!readFile(folder / (slot + ".json.bak"), save, ignored)) return false; // the message of the save itself
    save.fromBackup = true;
    error.clear();
    return true;
}

std::vector<std::string> listSaveGames(const std::filesystem::path& folder) {
    std::vector<std::string> slots;
    std::error_code code;
    for (const auto& entry : std::filesystem::directory_iterator(folder, code)) {
        const auto name = entry.path().filename().string();
        if (entry.is_regular_file() && name.size() > 5 && name.substr(name.size() - 5) == ".json" &&
            validId(name.substr(0, name.size() - 5)))
            slots.push_back(name.substr(0, name.size() - 5));
    }
    std::sort(slots.begin(), slots.end());
    return slots;
}

} // namespace fuhgame::runtime

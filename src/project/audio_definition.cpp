#include <fuhgame/project/audio_definition.hpp>

#include "document_files.hpp"
#include "document_validation.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace fuhgame::project {
namespace {
using fuhglgraphics::io::Json;
constexpr std::size_t maxAudioBytes = 256 * 1024;

bool fail(std::string& error, const std::string& message) { error = message; return false; }

bool known(const Json& object, std::initializer_list<const char*> names, const std::string& where, std::string& error) {
    for (const auto& field : object.obj)
        if (std::none_of(names.begin(), names.end(), [&](const char* name) { return field.first == name; }))
            return fail(error, where + ": unknown field " + field.first);
    return true;
}

bool number(const Json& object, const char* name, double low, double high, double& output, const std::string& where, std::string& error) {
    if (!object.contains(name)) return true;
    const auto& value = object.at(name);
    if (!value.isNumber() || !(value.number >= low && value.number <= high))
        return fail(error, where + ": " + name + " must be " + std::to_string(low) + " .. " + std::to_string(high));
    output = value.number;
    return true;
}

bool soundName(const std::string& name) {
    return !name.empty() && name.size() <= 80 && std::all_of(name.begin(), name.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
    });
}

bool endsWith(const std::string& text, const std::string& end) {
    return text.size() > end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}

Json jsonNumber(double value) { Json out; out.type = Json::Type::Number; out.number = value; return out; }
Json jsonText(const std::string& value) { Json out; out.type = Json::Type::String; out.str = value; return out; }
Json jsonObject() { Json out; out.type = Json::Type::Object; return out; }

bool isBus(const std::string& name) { return name == "effects" || name == "music" || name == "voice" || name == "ambient"; }
} // namespace

bool parseAudioDefinition(const Json& value, AudioDefinition& output, std::string& error) {
    if (value.type != Json::Type::Object) return fail(error, "The audio document must be an object");
    if (!known(value, {"version", "about", "buses", "menuMusic", "wonMusic", "lostMusic", "music", "sounds"}, "audio", error)) return false;
    if (!value.contains("version") || !value.at("version").isNumber() || value.at("version").number != AudioDefinition::kVersion)
        return fail(error, "audio: version must be 1");
    AudioDefinition audio;
    if (value.contains("about")) {
        if (!value.at("about").isString()) return fail(error, "about must be text");
        audio.about = value.at("about").str;
    }
    for (const char* part : {"buses", "music", "sounds"})
        if (value.contains(part) && value.at(part).type != Json::Type::Object) return fail(error, std::string(part) + " must be an object");
    if (value.contains("buses"))
        for (const auto& [name, level] : value.at("buses").obj) {
            if (!isBus(name)) return fail(error, "buses: unknown bus " + name);
            if (!level.isNumber() || !(level.number >= 0.0 && level.number <= 2.0)) return fail(error, "buses: " + name + " must be 0 .. 2");
            audio.buses[name] = level.number;
        }
    if (value.contains("music"))
        for (const auto& [name, track] : value.at("music").obj) {
            const auto where = "music " + name;
            if (!soundName(name) || track.type != Json::Type::Object) return fail(error, where + ": needs a plain name and an object");
            AudioTrack parsed;
            if (!known(track, {"file", "gain", "fade"}, where, error) || !number(track, "gain", 0.0, 4.0, parsed.gain, where, error) ||
                !number(track, "fade", 0.0, 30.0, parsed.fade, where, error)) return false;
            if (!track.contains("file") || !track.at("file").isString() || !isAudioPath(track.at("file").str))
                return fail(error, where + ": file must be an .ogg, .wav or .sound.json of the project");
            parsed.file = track.at("file").str;
            audio.music[name] = parsed;
        }
    if (audio.music.size() > AudioDefinition::maxTracks) return fail(error, "At most 32 music tracks");
    for (const auto& [field, track] : {std::pair{"menuMusic", &audio.menuMusic}, {"wonMusic", &audio.wonMusic}, {"lostMusic", &audio.lostMusic}}) {
        if (!value.contains(field)) continue;
        if (!value.at(field).isString() || !audio.music.count(value.at(field).str)) return fail(error, std::string(field) + " must name a track");
        *track = value.at(field).str;
    }
    if (value.contains("sounds"))
        for (const auto& [name, cue] : value.at("sounds").obj) {
            const auto where = "sound " + name;
            if (!soundName(name) || cue.type != Json::Type::Object) return fail(error, where + ": needs a plain name and an object");
            AudioCue parsed;
            if (!known(cue, {"files", "gain", "gainSpread", "pitch", "pitchSpread", "cooldown", "near", "far", "every", "bus"}, where, error) ||
                !number(cue, "gain", 0.0, 4.0, parsed.gain, where, error) || !number(cue, "gainSpread", 0.0, 1.0, parsed.gainSpread, where, error) ||
                !number(cue, "pitch", 0.25, 4.0, parsed.pitch, where, error) || !number(cue, "pitchSpread", 0.0, 0.5, parsed.pitchSpread, where, error) ||
                !number(cue, "cooldown", 0.0, 60.0, parsed.cooldown, where, error) || !number(cue, "near", 0.1, 1000.0, parsed.nearest, where, error) ||
                !number(cue, "far", 1.0, 5000.0, parsed.farthest, where, error) || !number(cue, "every", 0.0, 60.0, parsed.every, where, error)) return false;
            if (parsed.farthest <= parsed.nearest) return fail(error, where + ": far must be more than near");
            if (cue.contains("bus")) {
                if (!cue.at("bus").isString() || !isBus(cue.at("bus").str)) return fail(error, where + ": bus must be effects, music, voice or ambient");
                parsed.bus = cue.at("bus").str;
            }
            if (!cue.contains("files") || !cue.at("files").isArray() || cue.at("files").arr.size() > AudioDefinition::maxFiles)
                return fail(error, where + ": files must be a list of at most 16 files");
            for (const auto& file : cue.at("files").arr) {
                if (!file.isString() || !isAudioPath(file.str))
                    return fail(error, where + ": files must be .ogg, .wav or .sound.json of the project");
                parsed.files.push_back(file.str);
            }
            audio.cues[name] = std::move(parsed);
        }
    if (audio.cues.size() > AudioDefinition::maxCues) return fail(error, "At most 256 sounds");
    output = std::move(audio);
    error.clear();
    return true;
}

bool loadAudioDefinition(const std::filesystem::path& root, const Manifest& manifest, AudioDefinition& output, std::string& error) {
    if (manifest.audio.empty()) { output = {}; error.clear(); return true; }
    std::string text;
    if (!detail::readProjectDocument(root, manifest.audio, maxAudioBytes, text, error)) return false;
    Json value;
    AudioDefinition audio;
    if (!fuhglgraphics::io::parseJson(text, value, &error) || !detail::uniqueObjectKeys(text, error) || !parseAudioDefinition(value, audio, error)) {
        error = manifest.audio + ": " + error;
        return false;
    }
    for (const auto& file : audioFiles(audio)) {
        std::filesystem::path resolved;
        if (!resolveProjectFile(root, file, resolved, error)) { error = manifest.audio + ": " + error; return false; }
    }
    output = std::move(audio);
    return true;
}

bool isAudioPath(const std::string& path) { return endsWith(path, ".ogg") || endsWith(path, ".wav") || endsWith(path, ".sound.json"); }

Json audioDefinitionJson(const AudioDefinition& audio) {
    Json out = jsonObject();
    out.obj["version"] = jsonNumber(AudioDefinition::kVersion);
    for (const auto& [name, text] : {std::pair{"about", &audio.about}, {"menuMusic", &audio.menuMusic}, {"wonMusic", &audio.wonMusic}, {"lostMusic", &audio.lostMusic}})
        if (!text->empty()) out.obj[name] = jsonText(*text);
    if (!audio.buses.empty()) {
        out.obj["buses"] = jsonObject();
        for (const auto& [bus, level] : audio.buses) out.obj["buses"].obj[bus] = jsonNumber(level);
    }
    const auto put = [](Json& target, const char* name, double value, double usual) { if (value != usual) target.obj[name] = jsonNumber(value); };
    if (!audio.music.empty()) out.obj["music"] = jsonObject();
    for (const auto& [name, track] : audio.music) {
        const AudioTrack usual;
        Json one = jsonObject();
        one.obj["file"] = jsonText(track.file);
        put(one, "gain", track.gain, usual.gain);
        put(one, "fade", track.fade, usual.fade);
        out.obj["music"].obj[name] = std::move(one);
    }
    if (!audio.cues.empty()) out.obj["sounds"] = jsonObject();
    for (const auto& [name, cue] : audio.cues) {
        const AudioCue usual;
        Json one = jsonObject(), files;
        files.type = Json::Type::Array;
        for (const auto& file : cue.files) files.arr.push_back(jsonText(file));
        one.obj["files"] = std::move(files);
        put(one, "gain", cue.gain, usual.gain);
        put(one, "gainSpread", cue.gainSpread, usual.gainSpread);
        put(one, "pitch", cue.pitch, usual.pitch);
        put(one, "pitchSpread", cue.pitchSpread, usual.pitchSpread);
        put(one, "cooldown", cue.cooldown, usual.cooldown);
        put(one, "near", cue.nearest, usual.nearest);
        put(one, "far", cue.farthest, usual.farthest);
        put(one, "every", cue.every, usual.every);
        if (cue.bus != usual.bus) one.obj["bus"] = jsonText(cue.bus);
        out.obj["sounds"].obj[name] = std::move(one);
    }
    return out;
}

std::vector<std::string> audioFiles(const AudioDefinition& audio) {
    std::set<std::string> files;
    for (const auto& [name, cue] : audio.cues) files.insert(cue.files.begin(), cue.files.end());
    for (const auto& [name, track] : audio.music) files.insert(track.file);
    return {files.begin(), files.end()};
}

const AudioCue* findCue(const AudioDefinition& audio, const std::string& name, std::string* found) {
    for (std::string wanted = name; !wanted.empty();) {
        const auto cue = audio.cues.find(wanted);
        if (cue != audio.cues.end()) {
            if (found) *found = wanted;
            return &cue->second;
        }
        const auto cut = wanted.find_last_of(".-");
        if (cut == std::string::npos) break;
        wanted.resize(cut);
    }
    return nullptr;
}

} // namespace fuhgame::project

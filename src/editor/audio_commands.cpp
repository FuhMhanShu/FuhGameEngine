// The audio_* commands: the project's audio document, sounds from recipes, and listening to them.
#include <fuhgame/editor/session.hpp>

#include <fuhgame/audio/synth.hpp>
#include <fuhgame/project/audio_definition.hpp>
#include <fuhgame/runtime/play_audio.hpp>

#include "../project/document_files.hpp"
#include "../project/document_validation.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace fuhgame::editor {
using namespace project;
using namespace project::detail;

namespace {
constexpr std::size_t maxRecipeBytes = 60000;

Json boolean(bool value) { Json out; out.type = Json::Type::Bool; out.boolean = value; return out; }
Json object(std::initializer_list<std::pair<const std::string, Json>> members) { auto result = objectValue(); result.obj = members; return result; }
Json rounded(double value, double parts = 1000.0) { return numberValue(std::round(value * parts) / parts); }

bool recipePath(const std::string& path) {
    static const std::string end = ".sound.json";
    return path.size() > end.size() && path.compare(path.size() - end.size(), end.size(), end) == 0;
}

/// What the numbers of a report mean, in words: most readers cannot listen.
Json notesOn(const audio::SoundReport& report, bool loop) {
    auto notes = arrayValue();
    const auto note = [&](const char* text) { notes.arr.push_back(stringValue(text)); };
    if (report.peak < 0.001f) note("silent: raise gain or check seconds and frequency");
    else {
        if (report.silentStart > 0.03f) note("starts late: move the layers to an earlier at");
        if (!loop && report.silentEnd > 0.3f) note("silence at the end: shorten seconds");
        if (!loop && report.course.size() == 10 && report.course.back() > 0.25f) note("cut off while still loud: longer seconds, a decay or a release");
        if (report.loudness < -26.f) note("very quiet on average although the peak is full: one spike sets the level, soften it or add drive");
        if (report.brightness > 6000.f) note("very bright, may hurt: use a lowpass");
        if (loop && report.seam > 0.2f) note("the loop may click: let the layers fade or use whole periods");
    }
    return notes;
}

Json reportJson(const audio::Sound& sound, bool loop) {
    const auto report = audio::measureSound(sound);
    auto course = arrayValue();
    for (const float part : report.course) course.arr.push_back(rounded(part, 100.0));
    return object({{"seconds", rounded(report.seconds)}, {"channels", numberValue(sound.channels)}, {"peak", rounded(report.peak)},
        {"loudnessDb", rounded(report.loudness, 10.0)}, {"brightnessHz", numberValue(std::round(report.brightness))},
        {"bands", object({{"low", rounded(report.low, 100.0)}, {"middle", rounded(report.middle, 100.0)}, {"high", rounded(report.high, 100.0)}})},
        {"silentStart", rounded(report.silentStart)}, {"silentEnd", rounded(report.silentEnd)}, {"seam", rounded(report.seam)}, {"course", std::move(course)},
        {"notes", notesOn(report, loop)}});
}

std::string wavBytes(const audio::Sound& sound) {
    std::string out;
    const auto put = [&](std::uint32_t value, int bytes) { for (int i = 0; i < bytes; ++i) out += char((value >> (8 * i)) & 0xff); };
    const auto bytes = std::uint32_t(sound.samples.size() * 2);
    out += "RIFF"; put(36 + bytes, 4); out += "WAVEfmt "; put(16, 4); put(1, 2); put(sound.channels, 2);
    put(sound.sampleRate, 4); put(sound.sampleRate * sound.channels * 2, 4); put(sound.channels * 2, 2); put(16, 2);
    out += "data"; put(bytes, 4);
    for (const float sample : sound.samples) put(std::uint32_t(std::int32_t(std::clamp(sample, -1.f, 1.f) * 32767.f)), 2);
    return out;
}
} // namespace

bool Session::audioDefinition(AudioDefinition& output, std::string& error) const {
    if (!runtime_) return fail(error, "No project open");
    return loadAudioDefinition(root_, manifest_, output, error);
}

bool Session::saveAudio(const AudioDefinition& audio, std::string& error) {
    for (const auto& file : audioFiles(audio)) {
        std::filesystem::path resolved;
        if (!resolveProjectFile(root_, file, resolved, error)) return false;
    }
    if (manifest_.audio.empty()) { // the first change creates audio.json and names it in the saved manifest
        std::error_code ignored;
        if (std::filesystem::exists(root_ / "audio.json", ignored)) return fail(error, "audio.json exists but project.json does not name it (field audio)");
        const auto text = fuhglgraphics::io::writeJson(audioDefinitionJson(audio)) + "\n";
        Manifest onDisk;
        if (!loadManifest(root_, onDisk, error) || !createProjectDocument(root_, "audio.json", text, error)) return false;
        onDisk.audio = "audio.json";
        const bool wasDirty = dirty();
        if (!saveManifest(root_, onDisk, error)) return false;
        manifest_.audio = onDisk.audio;
        if (!wasDirty) markSaved();
        return true;
    }
    return writeProjectDocument(root_, manifest_.audio, fuhglgraphics::io::writeJson(audioDefinitionJson(audio)) + "\n", error);
}

bool Session::importSoundFile(const std::filesystem::path& source, const std::string& name, bool music, Json& response, std::string& error) {
    namespace fs = std::filesystem;
    AudioDefinition audio;
    if (!audioDefinition(audio, error)) return false;
    std::error_code ec;
    const auto file = fs::canonical(source, ec);
    if (ec || !fs::is_regular_file(file, ec)) return fail(error, "File not found: " + source.u8string());
    auto extension = file.extension().u8string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (extension != ".ogg" && extension != ".wav") return fail(error, "Only .ogg and .wav files can be brought in");
    std::string relative;
    const auto inside = file.lexically_relative(fs::canonical(root_, ec));
    if (!inside.empty() && *inside.begin() != "..") relative = inside.generic_u8string(); // already in the project
    else {
        std::string id;
        for (const unsigned char c : file.stem().u8string()) {
            const char lower = char(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
            if ((lower >= 'a' && lower <= 'z') || (lower >= '0' && lower <= '9')) id += lower;
            else if (!id.empty() && id.back() != '-') id += '-';
        }
        while (!id.empty() && id.back() == '-') id.pop_back();
        if (id.empty()) id = "sound";
        const auto folder = root_ / "assets" / "audio";
        fs::create_directories(folder, ec);
        if (ec || fs::canonical(folder, ec) != fs::weakly_canonical(folder)) return fail(error, "assets/audio must be a plain folder inside the project");
        for (int n = 1; n <= 999 && relative.empty(); ++n) {
            const auto wanted = id + (n > 1 ? "-" + std::to_string(n) : "") + extension;
            if (fs::exists(folder / wanted, ec)) continue;
            if (!fs::copy_file(file, folder / wanted, ec) || ec) return fail(error, "Cannot copy the file into the project: " + ec.message());
            relative = "assets/audio/" + wanted;
        }
        if (relative.empty()) return fail(error, "Too many files named " + id + extension);
    }
    audio::Sound check;
    if (!runtime::loadSoundPath(root_, relative, 0, check, error)) return false;
    auto value = objectValue();
    if (music) value.obj["file"] = stringValue(relative);
    else {
        auto files = arrayValue();
        const auto known = audio.cues.find(name);
        if (known != audio.cues.end()) for (const auto& each : known->second.files) if (each != relative) files.arr.push_back(stringValue(each));
        files.arr.push_back(stringValue(relative));
        value.obj["files"] = std::move(files);
    }
    return call("audio_set", object({{"kind", stringValue(music ? "music" : "sound")}, {"name", stringValue(name)}, {"value", std::move(value)}}), response, error);
}

bool Session::audition(const audio::Sound& sound, bool loop, std::string& backend, std::string& error) {
    if (!listening_) {
        auto engine = std::make_unique<audio::AudioEngine>();
        if (!engine->start()) return fail(error, "No sound output on this machine");
        listening_ = std::move(engine);
    }
    stopAudition();
    if (heard_ == 0) heard_ = listening_->addSound(sound);
    else listening_->replaceSound(heard_, sound);
    audio::PlaySettings settings;
    settings.loop = loop;
    settings.gain = 0.8f;
    heardVoice_ = listening_->play(heard_, settings);
    listening_->update(0.f);
    backend = listening_->device().info().backend;
    return true;
}

void Session::stopAudition() {
    if (!listening_) return;
    listening_->stop(heardVoice_);
    listening_->update(0.f);
}

bool Session::audioCommand(const std::string& tool, const Json& args, Json& response, std::string& error) {
    const auto allowed = [&](std::initializer_list<const char*> names) {
        for (const auto& field : args.obj)
            if (std::none_of(names.begin(), names.end(), [&](const char* name) { return field.first == name; }))
                return fail(error, tool + ": unknown argument " + field.first);
        return true;
    };
    const auto text = [&](const char* name) { return args.contains(name) && args.at(name).isString() ? args.at(name).str : std::string(); };
    AudioDefinition audio;
    if (!audioDefinition(audio, error)) return false;

    if (tool == "audio_get") {
        if (!allowed({})) return false;
        response = audioDefinitionJson(audio);
        response.obj["file"] = manifest_.audio.empty() ? Json{} : stringValue(manifest_.audio);
        auto instruments = arrayValue(), unused = arrayValue();
        for (const auto& name : audio::musicInstruments()) instruments.arr.push_back(stringValue(name));
        response.obj["instruments"] = std::move(instruments);
        const auto used = audioFiles(audio);
        std::error_code ec;
        const auto folder = root_ / "assets" / "audio";
        std::vector<std::string> found;
        if (std::filesystem::is_directory(folder, ec))
            for (auto entry = std::filesystem::recursive_directory_iterator(folder, ec); !ec && entry != std::filesystem::recursive_directory_iterator(); entry.increment(ec)) {
                const auto path = entry->path().lexically_relative(root_).generic_u8string();
                if (isAudioPath(path) && std::find(used.begin(), used.end(), path) == used.end()) found.push_back(path);
            }
        std::sort(found.begin(), found.end());
        for (const auto& path : found) unused.arr.push_back(stringValue(path));
        response.obj["unusedFiles"] = std::move(unused);
        return true;
    }
    if (tool == "audio_set" || tool == "audio_delete") {
        // audio.json is its own document: every change is checked and saved at once (no undo).
        if (!allowed(tool == "audio_set" ? std::initializer_list<const char*>{"kind", "name", "value"} : std::initializer_list<const char*>{"kind", "name"})) return false;
        const auto kind = text("kind"), name = text("name");
        auto document = audioDefinitionJson(audio);
        const std::string part = kind == "sound" ? "sounds" : "music";
        if (kind != "sound" && kind != "music" && !(kind == "mix" && tool == "audio_set"))
            return fail(error, tool + (tool == "audio_set" ? ": kind must be sound, music or mix" : ": kind must be sound or music"));
        if (kind != "mix" && name.empty()) return fail(error, tool + ": name is required");
        if (!document.contains(part)) document.obj[part] = objectValue();
        if (tool == "audio_delete") {
            if (document.obj[part].obj.erase(name) == 0) return fail(error, "audio_delete: no " + kind + " " + name);
        } else {
            if (!args.contains("value") || args.at("value").type != Json::Type::Object) return fail(error, "audio_set: value must be an object");
            auto& target = kind == "mix" ? document : document.obj[part].obj[name];
            if (target.type != Json::Type::Object) target = objectValue();
            for (const auto& [field, value] : args.at("value").obj) { // only the given fields change
                if (kind == "mix" && field != "buses" && field != "menuMusic" && field != "wonMusic" && field != "lostMusic" && field != "about")
                    return fail(error, "audio_set: mix takes buses, menuMusic, wonMusic, lostMusic and about");
                if (value.isNull()) target.obj.erase(field); // back to the default
                else target.obj[field] = value;
            }
        }
        AudioDefinition changed;
        if (!parseAudioDefinition(document, changed, error) || !saveAudio(changed, error)) return fail(error, tool + ": " + error);
        response = object({{"kind", stringValue(kind)}, {"saved", stringValue(manifest_.audio)}});
        if (!name.empty()) response.obj["name"] = stringValue(name);
        if (tool == "audio_set" && kind != "mix") response.obj["value"] = audioDefinitionJson(changed).at(part).at(name);
        return true;
    }
    if (tool == "audio_generate") {
        if (!allowed({"file", "recipe", "bake", "sound", "music"})) return false;
        const auto file = text("file"), cue = text("sound"), track = text("music");
        const bool bake = args.contains("bake") && args.at("bake").boolean;
        if (!args.contains("recipe") || args.at("recipe").type != Json::Type::Object) return fail(error, "audio_generate: recipe must be an object, see docs/concepts/audio-erzeugen.md");
        audio::Sound sound;
        if (!runtime::generateSound(args.at("recipe"), 44100, sound, error)) return fail(error, "audio_generate: " + error);
        const bool loop = text("sound").empty() && args.at("recipe").contains("type") && args.at("recipe").at("type").str == "music";
        const bool looped = loop || (args.at("recipe").contains("loop") && args.at("recipe").at("loop").boolean);
        response = reportJson(sound, looped);
        if (file.empty()) { // only try it
            if (!cue.empty() || !track.empty() || bake) return fail(error, "audio_generate: sound, music and bake need file");
            response.obj["file"] = Json{};
            return true;
        }
        if (!recipePath(file) || file.rfind("assets/", 0) != 0) return fail(error, "audio_generate: file must be like assets/audio/gong.sound.json");
        const auto recipe = fuhglgraphics::io::writeJson(args.at("recipe")) + "\n";
        if (recipe.size() > maxRecipeBytes) return fail(error, "audio_generate: the recipe is too long");
        std::error_code ec;
        const auto folder = (root_ / std::filesystem::u8path(file)).parent_path();
        const auto inside = folder.lexically_normal().lexically_relative(root_.lexically_normal());
        if (inside.empty() || *inside.begin() == "..") return fail(error, "audio_generate: file must be inside the project");
        std::filesystem::create_directories(folder, ec);
        if (!writeProjectDocument(root_, file, recipe, error)) return fail(error, "audio_generate: " + error);
        auto stored = file;
        if (bake) { // samples instead of a recipe: no work at the start of the game, other programs can open it
            stored = file.substr(0, file.size() - 11) + ".wav";
            if (!writeProjectDocument(root_, stored, wavBytes(sound), error)) return fail(error, "audio_generate: " + error);
        }
        response.obj["file"] = stringValue(stored);
        if (!cue.empty()) {
            auto& entry = audio.cues[cue];
            if (std::find(entry.files.begin(), entry.files.end(), stored) == entry.files.end()) entry.files.push_back(stored);
        }
        if (!track.empty()) audio.music[track].file = stored;
        if (!cue.empty() || !track.empty()) {
            AudioDefinition checked;
            if (!parseAudioDefinition(audioDefinitionJson(audio), checked, error) || !saveAudio(checked, error)) return fail(error, "audio_generate: file written, but " + error);
            response.obj["saved"] = stringValue(manifest_.audio);
        }
        return true;
    }
    if (tool == "audio_stop") {
        if (!allowed({})) return false;
        stopAudition();
        response = object({{"playing", boolean(false)}});
        return true;
    }
    if (tool == "audio_analyze" || tool == "audio_play") {
        if (!allowed({"name", "file"})) return false;
        auto file = text("file");
        bool loop = false;
        if (const auto name = text("name"); !name.empty()) {
            const auto track = audio.music.find(name);
            const auto* cue = findCue(audio, name);
            if (cue && !cue->files.empty()) {
                file = cue->files[heardCount_++ % cue->files.size()]; // one variant after the other
                loop = name.rfind("roll", 0) == 0;
            } else if (track != audio.music.end()) { file = track->second.file; loop = true; }
            else return fail(error, tool + ": no sound or track " + name);
        }
        if (file.empty()) return fail(error, tool + ": name (of a sound or track) or file is required");
        audio::Sound sound;
        if (!runtime::loadSoundPath(root_, file, 44100, sound, error)) return fail(error, tool + ": " + error);
        response = reportJson(sound, loop);
        response.obj["file"] = stringValue(file);
        if (tool == "audio_analyze") return true;
        std::string backend;
        if (!audition(sound, loop, backend, error)) return fail(error, "audio_play: " + error);
        response.obj["output"] = stringValue(backend);
        return true;
    }
    return fail(error, "Unknown command: " + tool);
}

} // namespace fuhgame::editor

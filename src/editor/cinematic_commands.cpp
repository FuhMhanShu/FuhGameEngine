// The cinematic_* commands: cutscenes of the project as documents, and what is seen and heard at one moment of them.
#include <fuhgame/editor/session.hpp>

#include <fuhgame/project/cinematic.hpp>
#include <fuhgame/runtime/cinematic.hpp>

#include "../project/document_validation.hpp"

#include <algorithm>
#include <cmath>

namespace fuhgame::editor {
using namespace project;
using namespace project::detail;

namespace {
Json boolean(bool value) { Json out; out.type = Json::Type::Bool; out.boolean = value; return out; }
Json object(std::initializer_list<std::pair<const std::string, Json>> members) { auto result = objectValue(); result.obj = members; return result; }
Json rounded(double value) { return numberValue(std::round(value * 1000.0) / 1000.0); }
Json triple(const fuhgl::math::Vec3& at) { auto out = arrayValue(); for (const float v : {at.x, at.y, at.z}) out.arr.push_back(rounded(v)); return out; }
Json words(const std::optional<runtime::CinematicCaptionView>& caption) {
    return caption ? object({{"speaker", stringValue(caption->speaker)}, {"text", stringValue(caption->text)}, {"opacity", rounded(caption->opacity)}}) : Json{};
}
} // namespace

bool Session::cinematicCommand(const std::string& tool, const Json& args, Json& response, std::string& error) {
    const auto asset = [&] { return args.at("asset").isString() ? args.at("asset").str : std::string(); };
    if (tool == "cinematic_list" && exactFields(args, {})) {
        response = arrayValue();
        for (const auto& entry : manifest_.assets) {
            if (!isCinematicPath(entry.path)) continue;
            CinematicDefinition one;
            std::string why;
            auto row = object({{"asset", stringValue(entry.id)}, {"path", stringValue(entry.path)}});
            if (loadCinematic(root_, manifest_, entry.id, one, why)) row.obj["name"] = stringValue(one.name), row.obj["milliseconds"] = numberValue(one.duration), row.obj["holdWorld"] = boolean(one.holdWorld);
            else row.obj["error"] = stringValue(why);
            response.arr.push_back(std::move(row));
        }
        return true;
    }
    if (tool == "cinematic_get" && exactFields(args, {"asset"})) {
        CinematicDefinition one;
        std::string text;
        return loadCinematic(root_, manifest_, asset(), one, error) && encodeCinematic(one, text, error) && fuhglgraphics::io::parseJson(text, response, &error);
    }
    if (tool == "cinematic_at" && exactFields(args, {"asset", "milliseconds"}) && args.at("milliseconds").isNumber()) {
        CinematicDefinition one;
        if (asset() == cinematicDraft_.assetId() && !asset().empty()) one = cinematicDraft_.definition(); // as it is being written
        else if (!loadCinematic(root_, manifest_, asset(), one, error)) return false;
        const double ms = args.at("milliseconds").number;
        if (!std::isfinite(ms) || ms < 0.0 || ms > one.duration) return fail(error, "cinematic_at: milliseconds must be 0.." + std::to_string(one.duration));
        const auto stage = cinematicStage();
        const auto frame = runtime::cinematicFrame(one, std::min(ms, double(one.duration) - 0.001), stage);
        response = object({{"camera", Json{}}, {"cover", rounded(frame.cover[3])}, {"bars", rounded(frame.bars)}, {"subtitle", words(frame.subtitle)}, {"title", words(frame.title)}});
        if (frame.view) response.obj["camera"] = object({{"eye", triple(frame.view->eye)}, {"look", triple(frame.view->look)}, {"fov", rounded(frame.view->fov)}, {"gameShare", rounded(frame.game)}});
        for (const auto& shot : one.shots) if (ms >= shot.start && ms < shot.end) response.obj["shot"] = stringValue(shot.id);
        auto actors = arrayValue(), effects = arrayValue();
        for (const auto& actor : frame.actors) actors.arr.push_back(object({{"id", stringValue(actor.id)}, {"model", stringValue(actor.model)}, {"at", triple(actor.at)}, {"turn", rounded(actor.yaw * 57.29578)}, {"walked", rounded(actor.walked)}}));
        for (const auto& effect : frame.effects) effects.arr.push_back(object({{"id", stringValue(effect.id)}, {"effect", stringValue(effect.effect)}, {"at", triple(effect.at)}}));
        response.obj["actors"] = std::move(actors);
        response.obj["effects"] = std::move(effects);
        auto lights = arrayValue(), pictures = arrayValue(), options = arrayValue();
        for (const auto& light : frame.lights) lights.arr.push_back(object({{"at", triple(light.at)}, {"color", triple(light.color)}, {"intensity", rounded(light.intensity)}, {"range", rounded(light.range)}}));
        for (const auto& picture : frame.pictures) pictures.arr.push_back(object({{"id", stringValue(picture.id)}, {"picture", stringValue(picture.picture)}, {"x", rounded(picture.x)}, {"y", rounded(picture.y)}, {"size", rounded(picture.size)}, {"opacity", rounded(picture.opacity)}}));
        for (const auto& choice : one.choices) if (choice.at == int(ms)) for (const auto& option : choice.options) options.arr.push_back(object({{"text", stringValue(option.text)}, {"event", stringValue(option.event)}}));
        response.obj["lights"] = std::move(lights), response.obj["pictures"] = std::move(pictures);
        if (!options.arr.empty()) response.obj["options"] = std::move(options);
        if (frame.sky) {
            auto sky = objectValue();
            for (const auto& [name, value] : {std::pair<const char*, std::optional<double>>{"light", frame.sky->light}, {"hour", frame.sky->hour}, {"rain", frame.sky->rain}, {"clouds", frame.sky->clouds}, {"storm", frame.sky->storm}, {"fog", frame.sky->fog}}) if (value) sky.obj[name] = rounded(*value);
            response.obj["sky"] = std::move(sky);
        }
        if (frame.look) response.obj["look"] = object({{"exposure", rounded(frame.look->exposure)}, {"glow", rounded(frame.look->glow)}, {"vignette", rounded(frame.look->vignette)}, {"grain", rounded(frame.look->grain)}});
        if (frame.view && frame.view->blur > 0.f) response.obj["camera"].obj["blur"] = rounded(frame.view->blur), response.obj["camera"].obj["focus"] = rounded(frame.view->focus);
        if (!frame.missing.empty()) response.obj["missing"] = stringValue(frame.missing);
        auto done = arrayValue();
        for (const auto& cue : one.cues) if (cue.at <= ms) done.arr.push_back(stringValue(cue.id));
        response.obj["cuesSoFar"] = std::move(done);
        return true;
    }
    if (tool == "cinematic_set" && exactFields(args, {"asset", "definition"}) && args.at("definition").isObject()) {
        // A document of its own like audio.json: checked as a whole and saved at once (no undo).
        if (play_.running()) return fail(error, "Stop play before changing a cinematic");
        if (asset() == cinematicDraft_.assetId()) return fail(error, "This cinematic is open: change it with cinematic_edit, or close it first");
        CinematicDefinition one;
        if (!parseCinematic(fuhglgraphics::io::writeJson(args.at("definition")), one, error) || !saveCinematic(root_, manifest_, asset(), one, error)) return fail(error, "cinematic_set: " + error);
        response = object({{"asset", stringValue(asset())}, {"saved", boolean(true)}, {"milliseconds", numberValue(one.duration)}});
        return true;
    }
    if (tool == "cinematic_create" && exactFields(args, {"id", "name"}) && args.at("id").isString() && args.at("name").isString()) {
        if (play_.running() || dirty() || !pendingAssetManifestBase_.empty()) return fail(error, "Stop play and save the project before creating a cinematic");
        Manifest disk;
        std::string diskJson, currentJson, levelJson;
        if (!loadManifest(root_, disk, error) || !encodeManifest(disk, diskJson, error) || !encodeManifest(manifest_, currentJson, error) || !encodeLevel(level_, manifest_, levelJson, error)) return false;
        if (diskJson != currentJson) return fail(error, "Project manifest changed on disk; reopen the project before creating a cinematic");
        State next{level_, manifest_};
        const auto id = args.at("id").str;
        if (!createCinematicAsset(root_, manifest_, id, args.at("name").str, next.manifest, error)) return false;
        const auto path = next.manifest.assets.back().path;
        if (!commit(tool, args, std::move(next), selection_, error)) return fail(error, "Cinematic file created but registration failed (" + path + "): " + error);
        pendingAssetManifestBase_ = std::move(diskJson);
        pendingAssetLevel_ = std::move(levelJson);
        response = object({{"asset", stringValue(id)}, {"path", stringValue(path)}, {"dirty", boolean(true)}});
        return true;
    }
    for (const char* mine : {"cinematic_open", "cinematic_inspect", "cinematic_edit", "cinematic_form", "cinematic_check", "cinematic_undo", "cinematic_redo", "cinematic_save", "cinematic_close"}) {
        if (tool != mine) continue;
        if (tool == "cinematic_open" && !pendingAssetManifestBase_.empty()) return fail(error, "Save the new asset registration first (project_save)");
        if (play_.running() && (tool == "cinematic_edit" || tool == "cinematic_undo" || tool == "cinematic_redo" || tool == "cinematic_save")) return fail(error, "Stop play before changing a cinematic");
        return cinematicDraft_.call(root_, manifest_, cinematicPalette(), tool, args, response, error);
    }
    return fail(error, "Unknown command or wrong arguments: " + tool);
}

runtime::CinematicStage Session::cinematicStage() const {
    runtime::CinematicStage stage;
    const auto placement = [this](const std::string& id) { return std::find_if(level_.authored.begin(), level_.authored.end(), [&](const auto& at) { return at.id == id; }); };
    stage.place = [this, placement](const std::string& id, fuhgl::math::Vec3& at, float& yaw) {
        const auto found = placement(id);
        if (found == level_.authored.end()) return false;
        at = {float(found->transform.translation[0]), float(found->transform.translation[1]), float(found->transform.translation[2])};
        yaw = float(found->transform.rotationDegrees[1]) * 0.017453293f;
        return true;
    };
    fuhgl::math::Vec3 start{};
    float ignored = 0.f;
    if (stage.place("held", start, ignored) || stage.place("spawn", start, ignored)) stage.hero = start;
    return stage;
}

CinematicPalette Session::cinematicPalette() const {
    CinematicPalette out;
    for (const auto& one : placements_) out.places.push_back(one.id);
    // What stands there comes first, points without a body such as "spawn" last: a new shot then looks at something.
    std::stable_partition(out.places.begin(), out.places.end(), [&](const std::string& id) { return id != "spawn" && id != "held"; });
    std::string ignored;
    std::vector<MeshLibrary::Entry> known;
    if (meshes(known, ignored)) for (const auto& mesh : known) out.models.push_back(mesh.settings.id);
    const auto formats = modules_.media(manifest_);
    for (const auto& asset : manifest_.assets) {
        if (isEffectPath(asset.path)) out.effects.push_back(asset.id);
        else if (isSoundPath(asset.path)) out.sounds.push_back(asset.id);
        else if (formats.knows(asset.path)) out.pictures.push_back(asset.id);
    }
    if (AudioDefinition audio; !manifest_.audio.empty() && loadAudioDefinition(root_, manifest_, audio, ignored)) {
        for (const auto& cue : audio.cues) out.sounds.push_back(cue.first);
        for (const auto& track : audio.music) out.music.push_back(track.first);
    }
    for (const auto& path : playableLevels(manifest_)) {
        if (path == levelPath_) { out.levels.push_back(level_.id); continue; }
        if (LevelDocument level; loadLevel(root_, path, manifest_, level, ignored)) out.levels.push_back(level.id);
    }
    return out;
}

} // namespace fuhgame::editor

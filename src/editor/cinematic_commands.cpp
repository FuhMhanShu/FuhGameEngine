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
        if (!loadCinematic(root_, manifest_, asset(), one, error)) return false;
        const double ms = args.at("milliseconds").number;
        if (!std::isfinite(ms) || ms < 0.0 || ms > one.duration) return fail(error, "cinematic_at: milliseconds must be 0.." + std::to_string(one.duration));
        runtime::CinematicStage stage; // the level as it is written, nobody has moved yet
        const auto placement = [&](const std::string& id) { return std::find_if(level_.authored.begin(), level_.authored.end(), [&](const auto& at) { return at.id == id; }); };
        stage.place = [&](const std::string& id, fuhgl::math::Vec3& at, float& yaw) {
            const auto found = placement(id);
            if (found == level_.authored.end()) return false;
            at = {float(found->transform.translation[0]), float(found->transform.translation[1]), float(found->transform.translation[2])};
            yaw = float(found->transform.rotationDegrees[1]) * 0.017453293f;
            return true;
        };
        fuhgl::math::Vec3 start{};
        float ignored = 0.f;
        if (stage.place("held", start, ignored) || stage.place("spawn", start, ignored)) stage.hero = start;
        const auto frame = runtime::cinematicFrame(one, std::min(ms, double(one.duration) - 0.001), stage);
        response = object({{"camera", Json{}}, {"cover", rounded(frame.cover[3])}, {"bars", rounded(frame.bars)}, {"subtitle", words(frame.subtitle)}, {"title", words(frame.title)}});
        if (frame.view) response.obj["camera"] = object({{"eye", triple(frame.view->eye)}, {"look", triple(frame.view->look)}, {"fov", rounded(frame.view->fov)}, {"gameShare", rounded(frame.game)}});
        for (const auto& shot : one.shots) if (ms >= shot.start && ms < shot.end) response.obj["shot"] = stringValue(shot.id);
        auto actors = arrayValue(), effects = arrayValue();
        for (const auto& actor : frame.actors) actors.arr.push_back(object({{"id", stringValue(actor.id)}, {"model", stringValue(actor.model)}, {"at", triple(actor.at)}, {"turn", rounded(actor.yaw * 57.29578)}, {"walked", rounded(actor.walked)}}));
        for (const auto& effect : frame.effects) effects.arr.push_back(object({{"id", stringValue(effect.id)}, {"effect", stringValue(effect.effect)}, {"at", triple(effect.at)}}));
        response.obj["actors"] = std::move(actors);
        response.obj["effects"] = std::move(effects);
        if (!frame.missing.empty()) response.obj["missing"] = stringValue(frame.missing);
        auto done = arrayValue();
        for (const auto& cue : one.cues) if (cue.at <= ms) done.arr.push_back(stringValue(cue.id));
        response.obj["cuesSoFar"] = std::move(done);
        return true;
    }
    if (tool == "cinematic_set" && exactFields(args, {"asset", "definition"}) && args.at("definition").isObject()) {
        // A document of its own like audio.json: checked as a whole and saved at once (no undo).
        if (play_.running()) return fail(error, "Stop play before changing a cinematic");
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
    return fail(error, "Unknown command or wrong arguments: " + tool);
}

} // namespace fuhgame::editor

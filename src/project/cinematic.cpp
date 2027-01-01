#include <fuhgame/project/cinematic.hpp>
#include "document_files.hpp"
#include "document_validation.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace fuhgame::project {
namespace {
using namespace detail;
constexpr std::size_t maxDocument = 1024 * 1024;

const std::pair<const char*, CinematicEase> eases[] = {{"smooth", CinematicEase::Smooth}, {"linear", CinematicEase::Linear}, {"in", CinematicEase::In}, {"out", CinematicEase::Out}};
const std::pair<const char*, CinematicCaptionKind> captionKinds[] = {{"subtitle", CinematicCaptionKind::Subtitle}, {"title", CinematicCaptionKind::Title}};
const std::pair<const char*, CinematicCueKind> cueKinds[] = {{"event", CinematicCueKind::Event}, {"sound", CinematicCueKind::Sound}, {"music", CinematicCueKind::Music}};
template <class T, std::size_t N> const char* nameOf(const std::pair<const char*, T> (&all)[N], T value) {
    for (const auto& [name, one] : all) if (one == value) return name;
    return nullptr;
}

/// Reads the fields of one object and remembers the first mistake.
class Fields {
public:
    Fields(const Json& value, std::string where, std::initializer_list<const char*> known, std::string& error) : value_(value), where_(std::move(where)), error_(error) {
        if (!value.isObject()) { bad("expected an object"); return; }
        for (const auto& member : value.obj)
            if (std::none_of(known.begin(), known.end(), [&](const char* name) { return member.first == name; })) { bad("unknown field " + member.first); return; }
    }
    void number(const char* name, double& out, bool needed = false) {
        if (const auto* at = find(name, needed)) { if (at->isNumber()) out = at->number; else bad(std::string(name) + " must be a number"); }
    }
    void whole(const char* name, int& out, bool needed = false) {
        double value = out;
        number(name, value, needed);
        if (ok_ && (!std::isfinite(value) || value != std::floor(value) || std::abs(value) > 1e9)) bad(std::string(name) + " must be a whole number");
        if (ok_) out = int(value);
    }
    void flag(const char* name, bool& out) {
        if (const auto* at = find(name, false)) { if (at->isBool()) out = at->boolean; else bad(std::string(name) + " must be true or false"); }
    }
    void text(const char* name, std::string& out, bool needed = false) {
        if (const auto* at = find(name, needed)) { if (at->isString()) out = at->str; else bad(std::string(name) + " must be a text"); }
    }
    void triple(const char* name, std::array<double, 3>& out) {
        if (const auto* at = find(name, false)) {
            if (!at->isArray() || at->arr.size() != 3) { bad(std::string(name) + " needs three numbers"); return; }
            for (std::size_t i = 0; i < 3; ++i) { if (!at->arr[i].isNumber()) { bad(std::string(name) + " needs three numbers"); return; } out[i] = at->arr[i].number; }
        }
    }
    template <class T, std::size_t N> void choice(const char* name, const std::pair<const char*, T> (&all)[N], T& out) {
        std::string word;
        text(name, word);
        if (!ok_ || word.empty()) return;
        for (const auto& [known, value] : all) if (word == known) { out = value; return; }
        bad("unknown " + std::string(name) + " " + word);
    }
    template <class Read> void list(const char* name, std::size_t most, const Read& read, bool needed = false) {
        const auto* at = find(name, needed);
        if (!at) return;
        if (!at->isArray() || at->arr.size() > most) { bad(std::string(name) + " must be a list with at most " + std::to_string(most) + " entries"); return; }
        for (std::size_t i = 0; i < at->arr.size() && ok_; ++i) if (!read(at->arr[i], where_ + "." + name + "[" + std::to_string(i) + "]")) ok_ = false;
    }
    template <class Read> void part(const char* name, const Read& read, bool needed = false) {
        if (const auto* at = find(name, needed)) if (!read(*at, where_ + "." + name)) ok_ = false;
    }
    bool ok() const { return ok_; }
private:
    const Json* find(const char* name, bool needed) {
        if (!ok_) return nullptr;
        if (value_.contains(name)) return &value_.at(name);
        if (needed) bad(std::string(name) + " is missing");
        return nullptr;
    }
    void bad(const std::string& what) { if (ok_) error_ = where_ + ": " + what; ok_ = false; }
    const Json& value_;
    std::string where_;
    std::string& error_;
    bool ok_ = true;
};

bool finite(const std::array<double, 3>& all, double most) {
    return std::all_of(all.begin(), all.end(), [&](double v) { return std::isfinite(v) && std::abs(v) <= most; });
}
bool lines(const std::string& text, std::size_t most) { return text.empty() || validText(text, most); }

Json boolean(bool value) { Json out; out.type = Json::Type::Bool; out.boolean = value; return out; }
Json triple(const std::array<double, 3>& all) { Json out = arrayValue(); for (const double v : all) out.arr.push_back(numberValue(v)); return out; }
Json point(const CinematicPoint& at) {
    Json out = objectValue();
    if (!at.place.empty()) out.obj["place"] = stringValue(at.place);
    if (at.hero) out.obj["hero"] = boolean(true);
    if (at.turned) out.obj["turned"] = boolean(true);
    out.obj["offset"] = triple(at.offset);
    return out;
}
} // namespace

bool isCinematicPath(std::string_view path) noexcept {
    constexpr std::string_view ending = ".cinematic.json";
    if (path.size() <= ending.size()) return false;
    path.remove_prefix(path.size() - ending.size());
    return std::equal(path.begin(), path.end(), ending.begin(), [](char a, char b) { return (a >= 'A' && a <= 'Z' ? char(a - 'A' + 'a') : a) == b; });
}

bool validateCinematic(const CinematicDefinition& all, std::string& error) {
    if (all.formatVersion != CinematicDefinition::currentFormatVersion) return fail(error, "Unsupported cinematic format version " + std::to_string(all.formatVersion));
    if (!validText(all.name, 120)) return fail(error, "Cinematic: name is missing or too long");
    if (all.duration < 1 || all.duration > CinematicDefinition::maxDuration) return fail(error, "Cinematic: duration must be 1.." + std::to_string(CinematicDefinition::maxDuration) + " ms");
    if (!std::isfinite(all.bars) || all.bars < 0.0 || all.bars > 0.25) return fail(error, "Cinematic: bars must be 0..0.25");
    if (all.release < 0 || all.release > all.duration) return fail(error, "Cinematic: release must lie within the duration");
    if (all.shots.size() > CinematicDefinition::maxShots || all.fades.size() > CinematicDefinition::maxFades || all.captions.size() > CinematicDefinition::maxCaptions || all.cues.size() > CinematicDefinition::maxCues ||
        all.actors.size() > CinematicDefinition::maxActors || all.effects.size() > CinematicDefinition::maxEffects)
        return fail(error, "Cinematic: too many entries");
    std::set<std::string> ids;
    const auto named = [&](const std::string& id) { return validId(id) ? ids.insert(id).second || fail(error, "Cinematic: duplicate ID " + id) : fail(error, "Cinematic: invalid ID \"" + id + "\""); };
    const auto window = [&](const std::string& id, int start, int end) { return (start >= 0 && end > start && end <= all.duration) || fail(error, id + ": window must be start < end within the duration"); };
    const auto spot = [&](const std::string& id, const CinematicPoint& at) {
        if (at.hero && !at.place.empty()) return fail(error, id + ": either a placement or the hero");
        if (!at.place.empty() && !validId(at.place)) return fail(error, id + ": invalid placement \"" + at.place + "\"");
        return finite(at.offset, 100000.0) || fail(error, id + ": offset out of range");
    };
    int seen = 0;
    for (const auto& shot : all.shots) {
        if (!named(shot.id) || !window(shot.id, shot.start, shot.end)) return false;
        if (shot.start < seen) return fail(error, shot.id + ": shots must follow each other and not overlap");
        seen = shot.end;
        if (shot.blend < 0 || shot.blend > shot.end - shot.start) return fail(error, shot.id + ": blend is longer than the shot");
        if (shot.keys.empty() || shot.keys.size() > CinematicDefinition::maxKeys) return fail(error, shot.id + ": needs 1.." + std::to_string(CinematicDefinition::maxKeys) + " keys");
        int before = -1;
        for (const auto& key : shot.keys) {
            if (key.at <= before || key.at > shot.end - shot.start) return fail(error, shot.id + ": keys must rise in time within the shot");
            before = key.at;
            if (!std::isfinite(key.fov) || key.fov < 5.0 || key.fov > 120.0) return fail(error, shot.id + ": fov must be 5..120 degrees");
            if (!spot(shot.id, key.eye) || !spot(shot.id, key.look)) return false;
            if (key.eye == key.look) return fail(error, shot.id + ": the camera cannot look at its own place");
            if (!nameOf(eases, key.ease)) return fail(error, shot.id + ": unknown ease");
        }
    }
    for (const auto& fade : all.fades) {
        if (!named(fade.id) || !window(fade.id, fade.start, fade.end)) return false;
        for (const double v : {fade.from, fade.to, fade.color[0], fade.color[1], fade.color[2]}) if (!std::isfinite(v) || v < 0.0 || v > 1.0) return fail(error, fade.id + ": values must be 0..1");
    }
    for (const auto& caption : all.captions) {
        if (!named(caption.id) || !window(caption.id, caption.start, caption.end)) return false;
        if (!validText(caption.text, 600) || !lines(caption.speaker, 120) || !nameOf(captionKinds, caption.kind)) return fail(error, caption.id + ": text is missing or too long");
    }
    std::set<std::string> cast;
    for (const auto& actor : all.actors) {
        if (!named(actor.id) || !window(actor.id, actor.start, actor.end)) return false;
        cast.insert(actor.id);
        if (!validId(actor.model)) return fail(error, actor.id + ": invalid model \"" + actor.model + "\"");
        if (actor.cycle < 0 || actor.cycle > 60000) return fail(error, actor.id + ": cycle must be 0..60000 ms");
        if (actor.keys.empty() || actor.keys.size() > CinematicDefinition::maxKeys) return fail(error, actor.id + ": needs 1.." + std::to_string(CinematicDefinition::maxKeys) + " keys");
        int before = -1;
        for (const auto& key : actor.keys) {
            if (key.at <= before || key.at > actor.end - actor.start) return fail(error, actor.id + ": keys must rise in time within its window");
            before = key.at;
            if (!spot(actor.id, key.point) || !nameOf(eases, key.ease)) return false;
            if (key.turn && (!std::isfinite(*key.turn) || std::abs(*key.turn) > 360.0)) return fail(error, actor.id + ": turn must be -360..360 degrees");
        }
    }
    for (const auto& effect : all.effects) {
        if (!named(effect.id) || !window(effect.id, effect.start, effect.end) || !spot(effect.id, effect.point)) return false;
        if (!validId(effect.effect)) return fail(error, effect.id + ": invalid effect \"" + effect.effect + "\"");
        if (!effect.actor.empty() && !cast.count(effect.actor)) return fail(error, effect.id + ": unknown actor " + effect.actor);
        if (!effect.actor.empty() && (effect.point.hero || !effect.point.place.empty())) return fail(error, effect.id + ": either an actor or a place");
    }
    for (const auto& cue : all.cues) {
        if (!named(cue.id)) return false;
        if (cue.fade < 0 || cue.fade > 30000 || (cue.fade > 0 && cue.kind != CinematicCueKind::Music)) return fail(error, cue.id + ": only music fades, at most 30000 ms");
        if (cue.at < 0 || cue.at > all.duration) return fail(error, cue.id + ": lies outside of the duration");
        if (!nameOf(cueKinds, cue.kind)) return fail(error, cue.id + ": unknown kind");
        if (!(cue.kind == CinematicCueKind::Music && cue.name.empty()) && !validId(cue.name)) return fail(error, cue.id + ": invalid name \"" + cue.name + "\"");
        if (!cue.place.empty() && (cue.kind != CinematicCueKind::Sound || !validId(cue.place))) return fail(error, cue.id + ": only a sound has a place");
        if (cue.required && cue.kind != CinematicCueKind::Event) return fail(error, cue.id + ": only an event can be required");
    }
    error.clear();
    return true;
}

bool parseCinematic(const std::string& json, CinematicDefinition& output, std::string& error) {
    if (json.size() > maxDocument) return fail(error, "Cinematic document is too large");
    Json root;
    if (!fuhglgraphics::io::parseJson(json, root, &error)) return false;
    if (!uniqueObjectKeys(json, error)) return false;
    CinematicDefinition out;
    if (!root.isObject() || !root.at("formatVersion").isNumber() || root.at("formatVersion").number != double(CinematicDefinition::currentFormatVersion))
        return fail(error, "Unsupported or missing cinematic format version");
    const auto readPoint = [&](CinematicPoint& to) {
        return [&to, &error](const Json& value, const std::string& where) {
            Fields in(value, where, {"place", "hero", "turned", "offset"}, error);
            in.text("place", to.place), in.flag("hero", to.hero), in.flag("turned", to.turned), in.triple("offset", to.offset);
            return in.ok();
        };
    };
    Fields in(root, "cinematic", {"formatVersion", "name", "duration", "holdWorld", "skippable", "once", "hideHero", "bars", "release", "shots", "fades", "captions", "actors", "effects", "cues"}, error);
    in.text("name", out.name, true), in.whole("duration", out.duration, true), in.flag("holdWorld", out.holdWorld), in.flag("skippable", out.skippable), in.flag("once", out.once), in.flag("hideHero", out.hideHero), in.number("bars", out.bars), in.whole("release", out.release);
    in.list("shots", CinematicDefinition::maxShots, [&](const Json& value, const std::string& where) {
        CinematicShot one;
        Fields from(value, where, {"id", "start", "end", "blend", "keys"}, error);
        from.text("id", one.id, true), from.whole("start", one.start, true), from.whole("end", one.end, true), from.whole("blend", one.blend);
        from.list("keys", CinematicDefinition::maxKeys, [&](const Json& item, const std::string& there) {
            CinematicKey key;
            Fields at(item, there, {"at", "eye", "look", "fov", "ease"}, error);
            at.whole("at", key.at), at.number("fov", key.fov), at.choice("ease", eases, key.ease);
            at.part("eye", readPoint(key.eye), true), at.part("look", readPoint(key.look), true);
            one.keys.push_back(std::move(key));
            return at.ok();
        }, true);
        out.shots.push_back(std::move(one));
        return from.ok();
    });
    in.list("fades", CinematicDefinition::maxFades, [&](const Json& value, const std::string& where) {
        CinematicFade one;
        Fields from(value, where, {"id", "start", "end", "from", "to", "color"}, error);
        from.text("id", one.id, true), from.whole("start", one.start, true), from.whole("end", one.end, true), from.number("from", one.from, true), from.number("to", one.to, true), from.triple("color", one.color);
        out.fades.push_back(std::move(one));
        return from.ok();
    });
    in.list("captions", CinematicDefinition::maxCaptions, [&](const Json& value, const std::string& where) {
        CinematicCaption one;
        Fields from(value, where, {"id", "start", "end", "kind", "speaker", "text"}, error);
        from.text("id", one.id, true), from.whole("start", one.start, true), from.whole("end", one.end, true), from.choice("kind", captionKinds, one.kind), from.text("speaker", one.speaker), from.text("text", one.text, true);
        out.captions.push_back(std::move(one));
        return from.ok();
    });
    in.list("actors", CinematicDefinition::maxActors, [&](const Json& value, const std::string& where) {
        CinematicActor one;
        Fields from(value, where, {"id", "start", "end", "model", "cycle", "repeat", "ground", "keys"}, error);
        from.text("id", one.id, true), from.whole("start", one.start, true), from.whole("end", one.end, true), from.text("model", one.model, true), from.whole("cycle", one.cycle), from.flag("repeat", one.repeat), from.flag("ground", one.ground);
        from.list("keys", CinematicDefinition::maxKeys, [&](const Json& item, const std::string& there) {
            CinematicActorKey key;
            Fields at(item, there, {"at", "point", "turn", "ease"}, error);
            at.whole("at", key.at), at.choice("ease", eases, key.ease), at.part("point", readPoint(key.point), true);
            if (item.contains("turn")) { double turn = 0.0; at.number("turn", turn); key.turn = turn; }
            one.keys.push_back(std::move(key));
            return at.ok();
        }, true);
        out.actors.push_back(std::move(one));
        return from.ok();
    });
    in.list("effects", CinematicDefinition::maxEffects, [&](const Json& value, const std::string& where) {
        CinematicEffect one;
        Fields from(value, where, {"id", "start", "end", "effect", "actor", "point"}, error);
        from.text("id", one.id, true), from.whole("start", one.start, true), from.whole("end", one.end, true), from.text("effect", one.effect, true), from.text("actor", one.actor), from.part("point", readPoint(one.point));
        out.effects.push_back(std::move(one));
        return from.ok();
    });
    in.list("cues", CinematicDefinition::maxCues, [&](const Json& value, const std::string& where) {
        CinematicCue one;
        Fields from(value, where, {"id", "at", "kind", "name", "place", "fade", "required"}, error);
        from.text("id", one.id, true), from.whole("at", one.at, true), from.choice("kind", cueKinds, one.kind), from.text("name", one.name, true), from.text("place", one.place), from.whole("fade", one.fade), from.flag("required", one.required);
        out.cues.push_back(std::move(one));
        return from.ok();
    });
    if (!in.ok() || !validateCinematic(out, error)) return false;
    output = std::move(out);
    return true;
}

bool encodeCinematic(const CinematicDefinition& all, std::string& json, std::string& error) {
    if (!validateCinematic(all, error)) return false;
    const auto whole = [](int value) { return numberValue(double(value)); };
    Json root = objectValue();
    root.obj["formatVersion"] = whole(all.formatVersion), root.obj["name"] = stringValue(all.name), root.obj["duration"] = whole(all.duration);
    root.obj["holdWorld"] = boolean(all.holdWorld), root.obj["skippable"] = boolean(all.skippable), root.obj["once"] = boolean(all.once), root.obj["hideHero"] = boolean(all.hideHero), root.obj["bars"] = numberValue(all.bars), root.obj["release"] = whole(all.release);
    for (const char* name : {"shots", "fades", "captions", "actors", "effects", "cues"}) root.obj[name] = arrayValue();
    for (const auto& shot : all.shots) {
        Json one = objectValue(), keys = arrayValue();
        one.obj["id"] = stringValue(shot.id), one.obj["start"] = whole(shot.start), one.obj["end"] = whole(shot.end), one.obj["blend"] = whole(shot.blend);
        for (const auto& key : shot.keys) {
            Json at = objectValue();
            at.obj["at"] = whole(key.at), at.obj["eye"] = point(key.eye), at.obj["look"] = point(key.look), at.obj["fov"] = numberValue(key.fov), at.obj["ease"] = stringValue(nameOf(eases, key.ease));
            keys.arr.push_back(std::move(at));
        }
        one.obj["keys"] = std::move(keys);
        root.obj["shots"].arr.push_back(std::move(one));
    }
    for (const auto& fade : all.fades) {
        Json one = objectValue();
        one.obj["id"] = stringValue(fade.id), one.obj["start"] = whole(fade.start), one.obj["end"] = whole(fade.end), one.obj["from"] = numberValue(fade.from), one.obj["to"] = numberValue(fade.to), one.obj["color"] = triple(fade.color);
        root.obj["fades"].arr.push_back(std::move(one));
    }
    for (const auto& caption : all.captions) {
        Json one = objectValue();
        one.obj["id"] = stringValue(caption.id), one.obj["start"] = whole(caption.start), one.obj["end"] = whole(caption.end), one.obj["kind"] = stringValue(nameOf(captionKinds, caption.kind)), one.obj["text"] = stringValue(caption.text);
        if (!caption.speaker.empty()) one.obj["speaker"] = stringValue(caption.speaker);
        root.obj["captions"].arr.push_back(std::move(one));
    }
    for (const auto& actor : all.actors) {
        Json one = objectValue(), keys = arrayValue();
        one.obj["id"] = stringValue(actor.id), one.obj["start"] = whole(actor.start), one.obj["end"] = whole(actor.end), one.obj["model"] = stringValue(actor.model), one.obj["cycle"] = whole(actor.cycle), one.obj["repeat"] = boolean(actor.repeat), one.obj["ground"] = boolean(actor.ground);
        for (const auto& key : actor.keys) {
            Json at = objectValue();
            at.obj["at"] = whole(key.at), at.obj["point"] = point(key.point), at.obj["ease"] = stringValue(nameOf(eases, key.ease));
            if (key.turn) at.obj["turn"] = numberValue(*key.turn);
            keys.arr.push_back(std::move(at));
        }
        one.obj["keys"] = std::move(keys);
        root.obj["actors"].arr.push_back(std::move(one));
    }
    for (const auto& effect : all.effects) {
        Json one = objectValue();
        one.obj["id"] = stringValue(effect.id), one.obj["start"] = whole(effect.start), one.obj["end"] = whole(effect.end), one.obj["effect"] = stringValue(effect.effect), one.obj["point"] = point(effect.point);
        if (!effect.actor.empty()) one.obj["actor"] = stringValue(effect.actor);
        root.obj["effects"].arr.push_back(std::move(one));
    }
    for (const auto& cue : all.cues) {
        Json one = objectValue();
        one.obj["id"] = stringValue(cue.id), one.obj["at"] = whole(cue.at), one.obj["kind"] = stringValue(nameOf(cueKinds, cue.kind)), one.obj["name"] = stringValue(cue.name);
        if (!cue.place.empty()) one.obj["place"] = stringValue(cue.place);
        if (cue.fade > 0) one.obj["fade"] = whole(cue.fade);
        if (cue.required) one.obj["required"] = boolean(true);
        root.obj["cues"].arr.push_back(std::move(one));
    }
    json = fuhglgraphics::io::writeJson(root) + "\n";
    return json.size() <= maxDocument || fail(error, "Cinematic document is too large");
}

namespace {
const AssetReference* assetOf(const Manifest& manifest, const std::string& id, std::string& error) {
    const auto at = std::find_if(manifest.assets.begin(), manifest.assets.end(), [&](const auto& asset) { return asset.id == id; });
    if (at != manifest.assets.end() && isCinematicPath(at->path)) return &*at;
    error = "Unknown cinematic asset: " + id;
    return nullptr;
}
} // namespace

bool loadCinematic(const std::filesystem::path& root, const Manifest& manifest, const std::string& id, CinematicDefinition& output, std::string& error) {
    const auto* asset = assetOf(manifest, id, error);
    std::string text;
    if (!asset || !readProjectDocument(root, asset->path, maxDocument, text, error)) return false;
    return parseCinematic(text, output, error) || fail(error, asset->path + ": " + error);
}
bool saveCinematic(const std::filesystem::path& root, const Manifest& manifest, const std::string& id, const CinematicDefinition& cinematic, std::string& error) {
    const auto* asset = assetOf(manifest, id, error);
    std::string text;
    return asset && encodeCinematic(cinematic, text, error) && writeProjectDocument(root, asset->path, text, error);
}
bool createCinematicAsset(const std::filesystem::path& root, const Manifest& manifest, const std::string& id, const std::string& name, Manifest& output, std::string& error) {
    if (!validId(id) || id.size() > 64) return fail(error, "Cinematic asset ID must be stable (max 64 characters)");
    CinematicDefinition first;
    first.name = name;
    first.duration = 5000;
    first.bars = 0.1;
    first.fades = {{"open", 0, 1000, 1.0, 0.0, {{0.0, 0.0, 0.0}}}};
    first.captions = {{"title", 1000, 4500, CinematicCaptionKind::Title, "", name}};
    Manifest candidate = manifest;
    candidate.assets.push_back({id, "scenes/" + id + ".cinematic.json", "", {}, {}});
    std::string document, encoded;
    if (!encodeCinematic(first, document, error) || !encodeManifest(candidate, encoded, error)) return false;
    std::error_code ec;
    const auto folder = std::filesystem::canonical(root, ec) / "scenes";
    if (ec) return fail(error, "Cannot resolve project root");
    std::filesystem::create_directory(folder, ec);
    if (ec || std::filesystem::canonical(folder, ec) != folder || ec) return fail(error, "Folder scenes must be a real folder inside the project");
    if (!createProjectDocument(root, candidate.assets.back().path, document, error)) return false;
    output = std::move(candidate);
    return true;
}
bool validateCinematicAssets(const std::filesystem::path& root, const Manifest& manifest, std::string& error) {
    for (const auto& asset : manifest.assets) {
        CinematicDefinition one;
        if (isCinematicPath(asset.path) && !loadCinematic(root, manifest, asset.id, one, error)) return false;
    }
    error.clear();
    return true;
}

} // namespace fuhgame::project

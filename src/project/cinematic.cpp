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
const std::pair<const char*, CinematicCueKind> cueKinds[] = {{"event", CinematicCueKind::Event}, {"sound", CinematicCueKind::Sound}, {"music", CinematicCueKind::Music}, {"voice", CinematicCueKind::Voice}};
const std::pair<const char*, CinematicPath> paths[] = {{"line", CinematicPath::Line}, {"curve", CinematicPath::Curve}};
const std::pair<const char*, CinematicFit> fits[] = {{"free", CinematicFit::Free}, {"contain", CinematicFit::Contain}, {"cover", CinematicFit::Cover}};
/// The values of a sky, by name.
const std::pair<const char*, std::optional<double> CinematicSky::*> skies[] = {{"light", &CinematicSky::light}, {"hour", &CinematicSky::hour}, {"rain", &CinematicSky::rain}, {"clouds", &CinematicSky::clouds}, {"storm", &CinematicSky::storm}, {"fog", &CinematicSky::fog}};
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
        all.actors.size() > CinematicDefinition::maxActors || all.effects.size() > CinematicDefinition::maxEffects || all.lights.size() > CinematicDefinition::maxLights || all.sky.size() > CinematicDefinition::maxSky ||
        all.looks.size() > CinematicDefinition::maxLooks || all.pictures.size() > CinematicDefinition::maxPictures || all.choices.size() > CinematicDefinition::maxChoices)
        return fail(error, "Cinematic: too many entries");
    if (!std::isfinite(all.duck) || all.duck < 0.0 || all.duck > 1.0) return fail(error, "Cinematic: duck must be 0..1");
    if ((!all.level.empty() && !validId(all.level)) || (!all.at.empty() && !validId(all.at)) || (all.level.empty() && !all.at.empty())) return fail(error, "Cinematic: invalid next level");
    if (all.menu && !all.level.empty()) return fail(error, "Cinematic: it goes on in a level or in the menu, not both");
    if (all.once && !all.choices.empty()) return fail(error, "Cinematic: a scene with a choice cannot be left out, so no \"once\"");
    const auto within = [](double value, double least, double most) { return std::isfinite(value) && value >= least && value <= most; };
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
            if (!within(key.blur, 0.0, 1.0) || !within(key.focus, 0.0, 10000.0)) return fail(error, shot.id + ": blur must be 0..1, focus 0..10000 metres");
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
            if (!key.model.empty() && !validId(key.model)) return fail(error, actor.id + ": invalid model \"" + key.model + "\"");
            if (key.model.empty() && (key.cycle || key.blend != 0)) return fail(error, actor.id + ": cycle and blend of a key need a model");
            if (key.blend < 0 || key.blend > 2000 || (key.cycle && (*key.cycle < 0 || *key.cycle > 60000))) return fail(error, actor.id + ": blend must be 0..2000 ms, cycle 0..60000 ms");
            if (key.turn && (!std::isfinite(*key.turn) || std::abs(*key.turn) > 360.0)) return fail(error, actor.id + ": turn must be -360..360 degrees");
        }
    }
    for (const auto& effect : all.effects) {
        if (!named(effect.id) || !window(effect.id, effect.start, effect.end) || !spot(effect.id, effect.point)) return false;
        if (!validId(effect.effect)) return fail(error, effect.id + ": invalid effect \"" + effect.effect + "\"");
        if (!effect.actor.empty() && !cast.count(effect.actor)) return fail(error, effect.id + ": unknown actor " + effect.actor);
        if (!effect.actor.empty() && (effect.point.hero || !effect.point.place.empty())) return fail(error, effect.id + ": either an actor or a place");
    }
    for (const auto& light : all.lights) {
        if (!named(light.id) || !window(light.id, light.start, light.end) || !spot(light.id, light.point)) return false;
        if (!light.actor.empty() && !cast.count(light.actor)) return fail(error, light.id + ": unknown actor " + light.actor);
        if (!light.actor.empty() && (light.point.hero || !light.point.place.empty())) return fail(error, light.id + ": either an actor or a place");
        for (const double v : light.color) if (!within(v, 0.0, 1.0)) return fail(error, light.id + ": colour must be 0..1");
        if (!within(light.intensity, 0.0, 100.0) || !within(light.range, 0.1, 100.0) || light.soft < 0 || light.soft > 10000) return fail(error, light.id + ": intensity 0..100, range 0.1..100 metres, soft 0..10000 ms");
    }
    int seenSky = -1, seenLook = -1, seenChoice = -1;
    for (const auto& key : all.sky) {
        if (key.at <= seenSky || key.at > all.duration) return fail(error, "sky: keys must rise in time within the duration");
        seenSky = key.at;
        bool any = false;
        for (const auto& [name, value] : skies) {
            if ((key.*value).has_value() != (all.sky.front().*value).has_value()) return fail(error, std::string("sky: ") + name + " must stand in every key or in none");
            if (!(key.*value)) continue;
            any = true;
            if (!within(*(key.*value), 0.0, value == &CinematicSky::hour ? 24.0 : 1.0)) return fail(error, std::string("sky: ") + name + " is out of range");
        }
        if (!any) return fail(error, "sky: a key needs at least one value");
    }
    for (const auto& key : all.looks) {
        if (key.at <= seenLook || key.at > all.duration) return fail(error, "looks: keys must rise in time within the duration");
        seenLook = key.at;
        if (!within(key.exposure, 0.1, 4.0) || !within(key.glow, 0.0, 4.0) || !within(key.vignette, 0.0, 1.0) || !within(key.grain, 0.0, 1.0)) return fail(error, "looks: exposure 0.1..4, glow 0..4, vignette and grain 0..1");
    }
    for (const auto& picture : all.pictures) {
        if (!named(picture.id) || !window(picture.id, picture.start, picture.end)) return false;
        if (!validId(picture.picture)) return fail(error, picture.id + ": invalid picture \"" + picture.picture + "\"");
        if (picture.soft < 0 || picture.soft > 10000 || !nameOf(fits, picture.fit) || !nameOf(eases, picture.ease)) return fail(error, picture.id + ": soft must be 0..10000 ms");
        for (const auto& place : {picture.from, picture.to}) if (!within(place.x, -2.0, 3.0) || !within(place.y, -2.0, 3.0) || !within(place.size, 0.01, 10.0)) return fail(error, picture.id + ": place out of range");
    }
    for (const auto& choice : all.choices) {
        if (!named(choice.id)) return false;
        if (choice.at <= seenChoice || choice.at >= all.duration) return fail(error, choice.id + ": choices must rise in time and lie before the end");
        seenChoice = choice.at;
        if (choice.options.size() < 2 || choice.options.size() > CinematicDefinition::maxOptions) return fail(error, choice.id + ": needs 2.." + std::to_string(CinematicDefinition::maxOptions) + " options");
        std::set<std::string> events;
        for (const auto& option : choice.options)
            if (!validText(option.text, 200) || !validId(option.event) || !events.insert(option.event).second) return fail(error, choice.id + ": every option needs a text and an event of its own");
    }
    for (const auto& cue : all.cues) {
        if (!named(cue.id)) return false;
        if (cue.fade < 0 || cue.fade > 30000 || (cue.fade > 0 && cue.kind != CinematicCueKind::Music)) return fail(error, cue.id + ": only music fades, at most 30000 ms");
        if (cue.at < 0 || cue.at > all.duration) return fail(error, cue.id + ": lies outside of the duration");
        if (!nameOf(cueKinds, cue.kind)) return fail(error, cue.id + ": unknown kind");
        if (!(cue.kind == CinematicCueKind::Music && cue.name.empty()) && !validId(cue.name)) return fail(error, cue.id + ": invalid name \"" + cue.name + "\"");
        if (!cue.place.empty() && ((cue.kind != CinematicCueKind::Sound && cue.kind != CinematicCueKind::Voice) || !validId(cue.place))) return fail(error, cue.id + ": only a sound has a place");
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
    Fields in(root, "cinematic", {"formatVersion", "name", "duration", "holdWorld", "skippable", "once", "hideHero", "bars", "release", "duck", "replay", "level", "at", "menu", "shots", "fades", "captions", "actors", "effects", "lights", "sky", "looks", "pictures", "choices", "cues"}, error);
    in.number("duck", out.duck), in.flag("replay", out.replay), in.text("level", out.level), in.text("at", out.at), in.flag("menu", out.menu);
    in.text("name", out.name, true), in.whole("duration", out.duration, true), in.flag("holdWorld", out.holdWorld), in.flag("skippable", out.skippable), in.flag("once", out.once), in.flag("hideHero", out.hideHero), in.number("bars", out.bars), in.whole("release", out.release);
    in.list("shots", CinematicDefinition::maxShots, [&](const Json& value, const std::string& where) {
        CinematicShot one;
        Fields from(value, where, {"id", "start", "end", "blend", "path", "avoid", "keys"}, error);
        from.choice("path", paths, one.path), from.flag("avoid", one.avoid);
        from.text("id", one.id, true), from.whole("start", one.start, true), from.whole("end", one.end, true), from.whole("blend", one.blend);
        from.list("keys", CinematicDefinition::maxKeys, [&](const Json& item, const std::string& there) {
            CinematicKey key;
            Fields at(item, there, {"at", "eye", "look", "fov", "blur", "focus", "ease"}, error);
            at.number("blur", key.blur), at.number("focus", key.focus);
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
            Fields at(item, there, {"at", "point", "turn", "ease", "model", "cycle", "blend"}, error);
            at.text("model", key.model), at.whole("blend", key.blend);
            if (item.contains("cycle")) { int cycle = 0; at.whole("cycle", cycle); key.cycle = cycle; }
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
    in.list("lights", CinematicDefinition::maxLights, [&](const Json& value, const std::string& where) {
        CinematicLight one;
        Fields from(value, where, {"id", "start", "end", "soft", "actor", "point", "color", "intensity", "range"}, error);
        from.text("id", one.id, true), from.whole("start", one.start, true), from.whole("end", one.end, true), from.whole("soft", one.soft), from.text("actor", one.actor), from.part("point", readPoint(one.point)), from.triple("color", one.color), from.number("intensity", one.intensity), from.number("range", one.range);
        out.lights.push_back(std::move(one));
        return from.ok();
    });
    in.list("sky", CinematicDefinition::maxSky, [&](const Json& value, const std::string& where) {
        CinematicSky one;
        Fields from(value, where, {"at", "light", "hour", "rain", "clouds", "storm", "fog"}, error);
        from.whole("at", one.at, true);
        for (const auto& [name, member] : skies) if (value.contains(name)) { double number = 0.0; from.number(name, number); one.*member = number; }
        out.sky.push_back(one);
        return from.ok();
    });
    in.list("looks", CinematicDefinition::maxLooks, [&](const Json& value, const std::string& where) {
        CinematicLook one;
        Fields from(value, where, {"at", "exposure", "glow", "vignette", "grain"}, error);
        from.whole("at", one.at, true), from.number("exposure", one.exposure), from.number("glow", one.glow), from.number("vignette", one.vignette), from.number("grain", one.grain);
        out.looks.push_back(one);
        return from.ok();
    });
    in.list("pictures", CinematicDefinition::maxPictures, [&](const Json& value, const std::string& where) {
        CinematicPicture one;
        Fields from(value, where, {"id", "start", "end", "soft", "picture", "fit", "from", "to", "ease"}, error);
        const auto place = [&](CinematicPlace& to) {
            return [&to, &error](const Json& item, const std::string& there) {
                Fields at(item, there, {"x", "y", "size"}, error);
                at.number("x", to.x), at.number("y", to.y), at.number("size", to.size);
                return at.ok();
            };
        };
        from.text("id", one.id, true), from.whole("start", one.start, true), from.whole("end", one.end, true), from.whole("soft", one.soft), from.text("picture", one.picture, true), from.choice("fit", fits, one.fit), from.choice("ease", eases, one.ease);
        from.part("from", place(one.from));
        one.to = one.from;
        from.part("to", place(one.to));
        out.pictures.push_back(std::move(one));
        return from.ok();
    });
    in.list("choices", CinematicDefinition::maxChoices, [&](const Json& value, const std::string& where) {
        CinematicChoice one;
        Fields from(value, where, {"id", "at", "options"}, error);
        from.text("id", one.id, true), from.whole("at", one.at, true);
        from.list("options", CinematicDefinition::maxOptions, [&](const Json& item, const std::string& there) {
            CinematicChoice::Option option;
            Fields at(item, there, {"text", "event"}, error);
            at.text("text", option.text, true), at.text("event", option.event, true);
            one.options.push_back(std::move(option));
            return at.ok();
        }, true);
        out.choices.push_back(std::move(one));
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
    root.obj["duck"] = numberValue(all.duck), root.obj["replay"] = boolean(all.replay), root.obj["menu"] = boolean(all.menu);
    if (!all.level.empty()) root.obj["level"] = stringValue(all.level);
    if (!all.at.empty()) root.obj["at"] = stringValue(all.at);
    for (const char* name : {"shots", "fades", "captions", "actors", "effects", "lights", "sky", "looks", "pictures", "choices", "cues"}) root.obj[name] = arrayValue();
    for (const auto& shot : all.shots) {
        Json one = objectValue(), keys = arrayValue();
        one.obj["id"] = stringValue(shot.id), one.obj["start"] = whole(shot.start), one.obj["end"] = whole(shot.end), one.obj["blend"] = whole(shot.blend), one.obj["path"] = stringValue(nameOf(paths, shot.path)), one.obj["avoid"] = boolean(shot.avoid);
        for (const auto& key : shot.keys) {
            Json at = objectValue();
            at.obj["at"] = whole(key.at), at.obj["eye"] = point(key.eye), at.obj["look"] = point(key.look), at.obj["fov"] = numberValue(key.fov), at.obj["ease"] = stringValue(nameOf(eases, key.ease));
            if (key.blur > 0.0) at.obj["blur"] = numberValue(key.blur);
            if (key.focus > 0.0) at.obj["focus"] = numberValue(key.focus);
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
            if (!key.model.empty()) at.obj["model"] = stringValue(key.model);
            if (key.cycle) at.obj["cycle"] = whole(*key.cycle);
            if (key.blend > 0) at.obj["blend"] = whole(key.blend);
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
    for (const auto& light : all.lights) {
        Json one = objectValue();
        one.obj["id"] = stringValue(light.id), one.obj["start"] = whole(light.start), one.obj["end"] = whole(light.end), one.obj["soft"] = whole(light.soft), one.obj["point"] = point(light.point), one.obj["color"] = triple(light.color), one.obj["intensity"] = numberValue(light.intensity), one.obj["range"] = numberValue(light.range);
        if (!light.actor.empty()) one.obj["actor"] = stringValue(light.actor);
        root.obj["lights"].arr.push_back(std::move(one));
    }
    for (const auto& key : all.sky) {
        Json one = objectValue();
        one.obj["at"] = whole(key.at);
        for (const auto& [name, value] : skies) if (key.*value) one.obj[name] = numberValue(*(key.*value));
        root.obj["sky"].arr.push_back(std::move(one));
    }
    for (const auto& key : all.looks) {
        Json one = objectValue();
        one.obj["at"] = whole(key.at), one.obj["exposure"] = numberValue(key.exposure), one.obj["glow"] = numberValue(key.glow), one.obj["vignette"] = numberValue(key.vignette), one.obj["grain"] = numberValue(key.grain);
        root.obj["looks"].arr.push_back(std::move(one));
    }
    for (const auto& picture : all.pictures) {
        Json one = objectValue();
        const auto place = [](const CinematicPlace& from) { Json to = objectValue(); to.obj["x"] = numberValue(from.x), to.obj["y"] = numberValue(from.y), to.obj["size"] = numberValue(from.size); return to; };
        one.obj["id"] = stringValue(picture.id), one.obj["start"] = whole(picture.start), one.obj["end"] = whole(picture.end), one.obj["soft"] = whole(picture.soft), one.obj["picture"] = stringValue(picture.picture), one.obj["fit"] = stringValue(nameOf(fits, picture.fit)), one.obj["from"] = place(picture.from), one.obj["to"] = place(picture.to), one.obj["ease"] = stringValue(nameOf(eases, picture.ease));
        root.obj["pictures"].arr.push_back(std::move(one));
    }
    for (const auto& choice : all.choices) {
        Json one = objectValue(), options;
        options.type = Json::Type::Array;
        for (const auto& option : choice.options) { Json to = objectValue(); to.obj["text"] = stringValue(option.text), to.obj["event"] = stringValue(option.event); options.arr.push_back(std::move(to)); }
        one.obj["id"] = stringValue(choice.id), one.obj["at"] = whole(choice.at), one.obj["options"] = std::move(options);
        root.obj["choices"].arr.push_back(std::move(one));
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

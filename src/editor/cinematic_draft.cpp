#include <fuhgame/editor/cinematic_draft.hpp>

#include "../project/document_files.hpp"
#include "../project/document_validation.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <optional>
#include <set>
#include <utility>

namespace fuhgame::editor {
using namespace project;
using namespace project::detail;
namespace io = fuhglgraphics::io;

namespace {
constexpr std::size_t maxDocument = 1024 * 1024;

Json boolean(bool value) { Json out; out.type = Json::Type::Bool; out.boolean = value; return out; }
Json object(std::initializer_list<std::pair<const std::string, Json>> members) { auto out = objectValue(); out.obj = members; return out; }
Json text(const std::string& value) { return stringValue(value); }
Json number(double value) { return numberValue(value); }
Json list(std::initializer_list<Json> all = {}) { auto out = arrayValue(); out.arr = all; return out; }
Json offset(double x, double y, double z) { return list({number(x), number(y), number(z)}); }
Json point(const std::string& place, double x, double y, double z) {
    auto out = object({{"offset", offset(x, y, z)}});
    if (place == "hero") out.obj["hero"] = boolean(true); else if (!place.empty()) out.obj["place"] = text(place);
    return out;
}

std::vector<std::string> parts(const std::string& path) {
    std::vector<std::string> out;
    for (std::size_t at = 0; at < path.size();) {
        const auto slash = std::min(path.find('/', at), path.size());
        out.push_back(path.substr(at, slash - at));
        at = slash + 1;
    }
    return out;
}
std::optional<std::size_t> indexIn(const Json& list, const std::string& name) {
    for (std::size_t i = 0; i < list.arr.size(); ++i) if (list.arr[i].isObject() && list.arr[i].contains("id") && list.arr[i].at("id").str == name) return i;
    if (name.empty() || name.size() > 4 || name.find_first_not_of("0123456789") != std::string::npos) return std::nullopt;
    const auto index = std::size_t(std::stoul(name));
    return index < list.arr.size() ? std::optional<std::size_t>(index) : std::nullopt;
}
/// The value at the first `count` parts, null when something on the way is not there.
Json* find(Json& root, const std::vector<std::string>& way, std::size_t count) {
    Json* at = &root;
    for (std::size_t i = 0; i < count; ++i) {
        if (at->isArray()) {
            const auto index = indexIn(*at, way[i]);
            if (!index) return nullptr;
            at = &at->arr[*index];
        } else if (at->isObject()) {
            const auto member = at->obj.find(way[i]);
            if (member == at->obj.end()) return nullptr;
            at = &member->second;
        } else return nullptr;
    }
    return at;
}
bool isPoint(const std::string& field) { return field == "eye" || field == "look" || field == "point"; }

/// An ID nobody has yet: IDs are unique over all tracks.
std::string freshId(const Json& root, const std::string& wanted) {
    std::set<std::string> taken;
    for (const auto& [name, track] : root.obj) if (track.isArray()) for (const auto& one : track.arr) if (one.isObject() && one.contains("id")) taken.insert(one.at("id").str);
    if (!taken.count(wanted)) return wanted;
    for (int i = 2;; ++i) if (auto id = wanted + "-" + std::to_string(i); !taken.count(id)) return id;
}

struct Window { double start, end; };
Window freeWindow(const Json& root, double at, double length) {
    const double duration = root.at("duration").number;
    const double start = std::clamp(at, 0.0, std::max(0.0, duration - 100.0));
    return {start, std::min(duration, start + length)};
}
/// Shots may not overlap: the gap around `at`, or nothing.
std::optional<Window> shotGap(const Json& root, double at) {
    double from = 0.0, to = root.at("duration").number;
    for (const auto& shot : root.at("shots").arr) {
        const double start = shot.at("start").number, end = shot.at("end").number;
        if (at >= start && at < end) return std::nullopt;
        if (end <= at) from = std::max(from, end); else if (start > at) to = std::min(to, start);
    }
    at = std::max(at, from);
    return to - at >= 100.0 ? std::optional<Window>({at, std::min(to, at + 3000.0)}) : std::nullopt;
}
Json cameraKey(double at, Json eye, Json look, double fov = 45.0) { return object({{"at", number(at)}, {"eye", std::move(eye)}, {"look", std::move(look)}, {"fov", number(fov)}, {"ease", text("smooth")}}); }

/// A new entry of a track that is valid as it stands.
bool freshEntry(Json& root, const std::string& track, double at, const CinematicPalette& palette, Json& out, std::string& error) {
    const auto first = [](const std::vector<std::string>& all, const char* otherwise = "") { return all.empty() ? std::string(otherwise) : all.front(); };
    const auto need = [&](const std::vector<std::string>& all, const char* what) { return all.empty() ? fail(error, std::string("The project has no ") + what + " yet") : true; };
    const auto window = freeWindow(root, at, 3000.0);
    const auto base = [&](const std::string& id) { return object({{"id", text(freshId(root, id))}, {"start", number(window.start)}, {"end", number(window.end)}}); };
    const auto place = first(palette.places);
    if (track == "shots") {
        const auto gap = shotGap(root, at);
        if (!gap) return fail(error, "There is a shot already at this moment");
        out = object({{"id", text(freshId(root, "shot"))}, {"start", number(gap->start)}, {"end", number(gap->end)}, {"keys", list({cameraKey(0, point(place, 4, 2.5, 6), point(place, 0, 1, 0))})}});
    } else if (track == "fades") out = base("fade"), out.obj["from"] = number(0), out.obj["to"] = number(1);
    else if (track == "captions") out = base("line"), out.obj["kind"] = text("subtitle"), out.obj["text"] = text("Text");
    else if (track == "actors") {
        if (!need(palette.models, "meshes")) return false;
        out = base("actor"), out.obj["model"] = text(palette.models.front()), out.obj["keys"] = list({object({{"at", number(0)}, {"point", point(place, 0, 0, 0)}})});
    } else if (track == "effects") {
        if (!need(palette.effects, "effects")) return false;
        out = base("effect"), out.obj["effect"] = text(palette.effects.front()), out.obj["point"] = point(place, 0, 0, 0);
    } else if (track == "lights") out = base("light"), out.obj["point"] = point(place, 0, 2.5, 0);
    else if (track == "pictures") {
        if (!need(palette.pictures, "pictures")) return false;
        out = base("picture"), out.obj["picture"] = text(palette.pictures.front()), out.obj["from"] = object({{"size", number(0.4)}});
    } else if (track == "sky") {
        out = object({{"at", number(window.start)}, {"light", number(1)}});
        if (const auto& all = root.at("sky"); !all.arr.empty()) { const auto keep = out.at("at"); out = all.arr.back(); out.obj["at"] = keep; } // the same values in every key
    } else if (track == "looks") out = object({{"at", number(window.start)}});
    else if (track == "choices") out = object({{"id", text(freshId(root, "choice"))}, {"at", number(window.start)}, {"options", list({object({{"text", text("Ja")}, {"event", text("yes")}}), object({{"text", text("Nein")}, {"event", text("no")}})})}});
    else if (track == "cues") out = object({{"id", text(freshId(root, "cue"))}, {"at", number(window.start)}, {"kind", text("event")}, {"name", text("moment")}});
    else return fail(error, "Unknown track " + track);
    return true;
}
/// Lists in time stay in time.
void insertByTime(Json& all, Json entry) {
    const auto time = [](const Json& one) { return one.contains("at") ? one.at("at").number : one.contains("start") ? one.at("start").number : 0.0; };
    const double at = time(entry);
    auto where = std::find_if(all.arr.begin(), all.arr.end(), [&](const Json& one) { return time(one) > at; });
    all.arr.insert(where, std::move(entry));
}
bool timed(const std::string& track) { return track == "shots" || track == "keys" || track == "sky" || track == "looks" || track == "choices"; }
void merge(Json& into, const Json& changes) { for (const auto& [name, value] : changes.obj) if (value.isNull()) into.obj.erase(name); else into.obj[name] = value; }

/// One operation on the document. `made`: paths of what came into being.
bool apply(Json& root, const Json& op, const CinematicPalette& palette, Json& made, std::string& error) {
    const auto word = [&](const char* name) { return op.contains(name) && op.at(name).isString() ? op.at(name).str : std::string(); };
    const auto time = [&](const char* name) { return op.contains(name) && op.at(name).isNumber() && std::isfinite(op.at(name).number) ? std::round(op.at(name).number) : 0.0; };
    const auto what = word("op"), path = word("path");
    const auto way = parts(path);
    if (what == "set") {
        if (way.empty() || !op.contains("value")) return fail(error, "set needs path and value");
        auto* parent = find(root, way, way.size() - 1);
        if (!parent && way.size() >= 2) { // a part that stands at its default, e.g. "point" of an effect or "to" of a picture
            auto* owner = find(root, way, way.size() - 2);
            if (owner && owner->isObject() && (isPoint(way[way.size() - 2]) || way[way.size() - 2] == "from" || way[way.size() - 2] == "to")) parent = &(owner->obj[way[way.size() - 2]] = objectValue());
        }
        if (!parent) return fail(error, "There is no " + path);
        const auto& value = op.at("value");
        const auto& field = way.back();
        if (parent->isArray()) {
            const auto index = indexIn(*parent, field);
            if (!index || value.isNull()) return fail(error, "There is no " + path);
            parent->arr[*index] = value;
        } else if (field == "place" && way.size() >= 2 && isPoint(way[way.size() - 2])) { // one choice instead of two fields
            parent->obj.erase("place"), parent->obj.erase("hero");
            if (value.isString() && value.str == "hero") parent->obj["hero"] = boolean(true);
            else if (value.isString() && !value.str.empty()) parent->obj["place"] = value;
        } else if (value.isNull()) parent->obj.erase(field);
        else parent->obj[field] = value;
        return true;
    }
    if (what == "add") { // "shots", "shots/wide/keys", "choices/road/options"
        if (way.empty()) return fail(error, "add needs the path of a list");
        auto* all = find(root, way, way.size());
        if (!all || !all->isArray()) return fail(error, "There is no list " + path);
        Json fresh;
        const double at = time("at");
        if (way.size() == 1) { if (!freshEntry(root, way[0], at, palette, fresh, error)) return false; }
        else if (way.back() == "keys") { // where the thing is at that moment: the key before
            const auto* owner = find(root, way, way.size() - 1);
            const double own = std::max(0.0, at - owner->at("start").number);
            const Json* before = nullptr;
            for (const auto& key : all->arr) { if (key.at("at").number == own) return fail(error, "There is a key already at this moment"); if (key.at("at").number < own) before = &key; }
            fresh = before ? *before : all->arr.front();
            fresh.obj["at"] = number(own);
            for (const char* once : {"model", "cycle", "blend"}) fresh.obj.erase(once);
        } else if (way.back() == "options") {
            std::string event = "option";
            for (int i = 1; std::any_of(all->arr.begin(), all->arr.end(), [&](const Json& one) { return one.at("event").str == event; }); ++i) event = "option-" + std::to_string(i);
            fresh = object({{"text", text("Antwort")}, {"event", text(event)}});
        } else return fail(error, "Nothing can be added to " + path);
        if (op.contains("value")) { if (!op.at("value").isObject()) return fail(error, "add: value must be an object"); merge(fresh, op.at("value")); }
        const auto mark = fresh;
        if (timed(way.back())) insertByTime(*all, std::move(fresh)); else all->arr.push_back(std::move(fresh));
        const auto index = mark.contains("id") ? mark.at("id").str : std::to_string(std::size_t(std::find_if(all->arr.begin(), all->arr.end(), [&](const Json& one) { return io::writeJson(one, 0) == io::writeJson(mark, 0); }) - all->arr.begin()));
        made.arr.push_back(text(path + "/" + index));
        return true;
    }
    if (what == "remove" || what == "duplicate") {
        if (way.size() < 2) return fail(error, what + " needs the path of an entry");
        auto* all = find(root, way, way.size() - 1);
        const auto index = all && all->isArray() ? indexIn(*all, way.back()) : std::nullopt;
        if (!index) return fail(error, "There is no " + path);
        if (what == "remove") {
            all->arr.erase(all->arr.begin() + std::ptrdiff_t(*index));
            if (way[0] == "actors" && way.size() == 2) for (const char* track : {"effects", "lights"}) { // what went along with him goes as well
                auto& others = root.obj[track].arr;
                others.erase(std::remove_if(others.begin(), others.end(), [&](const Json& one) { return one.contains("actor") && one.at("actor").str == way[1]; }), others.end());
            }
            return true;
        }
        if (way.size() != 2 || !all->arr[*index].contains("start")) return fail(error, "Only things with a beginning and an end can be duplicated");
        auto copy = all->arr[*index];
        const double length = copy.at("end").number - copy.at("start").number, start = copy.at("end").number;
        if (start + length > root.at("duration").number) return fail(error, "There is no room left after it");
        copy.obj["id"] = text(freshId(root, copy.at("id").str)), copy.obj["start"] = number(start), copy.obj["end"] = number(start + length);
        made.arr.push_back(text(way[0] + "/" + copy.at("id").str));
        if (timed(way[0])) insertByTime(*all, std::move(copy)); else all->arr.push_back(std::move(copy));
        return true;
    }
    if (what == "move") {
        auto* one = way.size() >= 2 ? find(root, way, way.size()) : nullptr;
        if (!one || !one->isObject()) return fail(error, "There is no " + path);
        const double by = time("by");
        bool moved = false;
        for (const char* name : {"at", "start", "end"}) if (one->contains(name)) one->obj[name].number += by, moved = true;
        if (!moved) return fail(error, path + " has no time");
        if (timed(way.size() == 2 ? way[0] : way[way.size() - 2])) { // keep the order of time
            auto* all = find(root, way, way.size() - 1);
            const auto index = indexIn(*all, way.back());
            auto entry = std::move(all->arr[*index]);
            all->arr.erase(all->arr.begin() + std::ptrdiff_t(*index));
            insertByTime(*all, std::move(entry));
        }
        return true;
    }
    if (what == "template") { // a good beginning instead of an empty track
        const auto kind = word("kind"), place = word("place").empty() ? palette.places.empty() ? std::string() : palette.places.front() : word("place");
        const double at = time("at");
        const auto add = [&](const std::string& track, const Json& value) {
            return apply(root, object({{"op", text("add")}, {"path", text(track)}, {"at", number(at)}, {"value", value}}), palette, made, error);
        };
        const double end = std::min(root.at("duration").number, at + 5000.0);
        double shotEnd = end; // before the next shot
        for (const auto& shot : root.at("shots").arr) if (shot.at("start").number > at) shotEnd = std::min(shotEnd, shot.at("start").number);
        const auto steady = [](Json key) { key.obj["ease"] = text("linear"); return key; };
        if (kind == "ride") // around a place, slowly closer
            return add("shots", object({{"end", number(shotEnd)}, {"path", text("curve")}, {"avoid", boolean(true)},
                                        {"keys", list({steady(cameraKey(0, point(place, 8, 4, 8), point(place, 0, 1, 0), 45)), steady(cameraKey(2000, point(place, 1, 2.6, 8), point(place, 0, 1, 0), 42)),
                                                       steady(cameraKey(4500, point(place, -4, 1.8, 4), point(place, 0, 1, 0), 36))})}}));
        if (kind == "talk") { // close, with words
            auto close = cameraKey(0, point(place, 1.2, 1.7, 2.4), point(place, 0, 1.5, 0), 34);
            close.obj["blur"] = number(0.7);
            return add("shots", object({{"end", number(shotEnd)}, {"blend", number(600)}, {"keys", list({close})}})) &&
                   add("captions", object({{"start", number(at + 400)}, {"end", number(end - 300)}, {"speaker", text("Name")}, {"text", text("Hier spricht jemand.")}}));
        }
        if (kind == "title") // out of the dark, with a title
            return add("fades", object({{"id", text(freshId(root, "open"))}, {"end", number(std::min(end, at + 1500))}, {"from", number(1)}, {"to", number(0)}})) &&
                   add("captions", object({{"id", text(freshId(root, "title"))}, {"start", number(at + 1000)}, {"end", number(end)}, {"kind", text("title")}, {"text", text(root.at("name").str)}}));
        return fail(error, "Unknown template, take ride, talk or title");
    }
    return fail(error, "Unknown operation " + what + ": set, add, remove, duplicate, move or template");
}

// ---- Forms ----------------------------------------------------------------------------------------------------------

struct Form {
    Json rows = arrayValue();
    const Json& root;
    const CinematicPalette& palette;
    std::string base; ///< path of the thing
    const Json& thing;
    const Json* get(const std::string& path) const {
        const auto way = parts(path);
        return find(const_cast<Json&>(thing), way, way.size());
    }
    void row(const std::string& path, const std::string& label, const char* kind, Json standard, std::vector<std::string> choices = {}) {
        const auto* now = get(path);
        auto one = object({{"path", text(base.empty() ? path : base + "/" + path)}, {"label", text(label)}, {"kind", text(kind)}, {"value", now ? *now : standard}});
        if (!now) one.obj["standard"] = boolean(true);
        if (!choices.empty()) { auto all = arrayValue(); for (auto& c : choices) all.arr.push_back(text(c)); one.obj["choices"] = std::move(all); }
        rows.arr.push_back(std::move(one));
    }
    void where(const std::string& path, const std::string& label) {
        auto places = palette.places;
        places.insert(places.begin(), {"", "hero"});
        const auto* hero = get(path + "/hero");
        row(path + "/place", label + ": bei", "choice", text(hero && hero->boolean ? "hero" : ""), places);
        if (hero && hero->boolean) rows.arr.back().obj.erase("standard");
        const char* axes[] = {"rechts", "hoch", "vor"};
        for (int i = 0; i < 3; ++i) {
            const auto* now = get(path + "/offset/" + std::to_string(i));
            row(path + "/offset/" + std::to_string(i), label + ": " + axes[i], "number", now ? *now : number(0));
        }
        row(path + "/turned", label + ": dreht mit", "bool", boolean(false));
    }
};
const std::vector<std::string> eases{"smooth", "linear", "in", "out"};

Json formOf(const Json& root, const std::string& path, const CinematicPalette& palette, std::string& error) {
    const auto way = parts(path);
    const auto* thing = find(const_cast<Json&>(root), way, way.size());
    if (!thing || !thing->isObject()) { error = "There is no " + path; return {}; }
    Form f{arrayValue(), root, palette, path, *thing};
    const auto track = way.empty() ? std::string() : way[0];
    const auto optional = [](const std::vector<std::string>& all) { auto out = all; out.insert(out.begin(), std::string()); return out; };
    std::vector<std::string> actors{""};
    for (const auto& one : root.at("actors").arr) actors.push_back(one.at("id").str);
    const auto window = [&] { f.row("id", "Name", "text", text("")), f.row("start", "Beginn (ms)", "number", number(0)), f.row("end", "Ende (ms)", "number", number(0)); };
    if (way.empty()) {
        f.row("name", "Titel", "text", text("")), f.row("duration", "Länge (ms)", "number", number(0));
        f.row("holdWorld", "Spiel hält an", "bool", boolean(true)), f.row("skippable", "überspringbar", "bool", boolean(true)), f.row("once", "nur einmal zeigen", "bool", boolean(false)), f.row("replay", "im Menü wiederholbar", "bool", boolean(false)), f.row("hideHero", "Spielfigur verstecken", "bool", boolean(false));
        f.row("bars", "Balken (0-0.25)", "number", number(0)), f.row("release", "Rückweg Kamera (ms)", "number", number(0)), f.row("duck", "Absenken bei Stimme", "number", number(0.6));
        f.row("level", "danach Level", "choice", text(""), optional(palette.levels)), f.row("at", "danach Ort", "text", text("")), f.row("menu", "danach Startmenü", "bool", boolean(false));
    } else if (way.size() == 4 && way[2] == "keys") {
        f.row("at", "Zeit ab Beginn (ms)", "number", number(0));
        if (track == "shots") f.where("eye", "Kamera"), f.where("look", "Blick"), f.row("fov", "Bildwinkel", "number", number(45)), f.row("ease", "Übergang", "choice", text("smooth"), eases), f.row("blur", "Unschärfe (0-1)", "number", number(0)), f.row("focus", "Schärfe in Metern", "number", number(0));
        else f.where("point", "Ort"), f.row("turn", "Blick (Grad)", "number", Json{}), f.row("ease", "Übergang", "choice", text("linear"), eases), f.row("model", "neue Bewegung", "choice", text(""), optional(palette.models)), f.row("cycle", "ihre Runde (ms)", "number", Json{}), f.row("blend", "weich in (ms)", "number", number(0));
    } else if (way.size() == 4 && way[2] == "options") f.row("text", "Antwort", "text", text("")), f.row("event", "Ereignis", "text", text(""));
    else if (way.size() == 2) {
        if (track == "shots") window(), f.row("blend", "weich hinein (ms)", "number", number(0)), f.row("path", "Weg", "choice", text("line"), {"line", "curve"}), f.row("avoid", "weicht Wänden aus", "bool", boolean(false));
        else if (track == "fades") window(), f.row("from", "von (0-1)", "number", number(0)), f.row("to", "bis (0-1)", "number", number(1)), f.row("color/0", "Rot", "number", number(0)), f.row("color/1", "Grün", "number", number(0)), f.row("color/2", "Blau", "number", number(0));
        else if (track == "captions") window(), f.row("kind", "Art", "choice", text("subtitle"), {"subtitle", "title"}), f.row("speaker", "Sprecher", "text", text("")), f.row("text", "Text", "text", text(""));
        else if (track == "actors") window(), f.row("model", "Modell", "choice", text(""), palette.models), f.row("cycle", "Runde (ms)", "number", number(0)), f.row("repeat", "wiederholt sich", "bool", boolean(true)), f.row("ground", "steht am Boden", "bool", boolean(true));
        else if (track == "effects") window(), f.row("effect", "Effekt", "choice", text(""), palette.effects), f.row("actor", "geht mit", "choice", text(""), actors), f.where("point", "Ort");
        else if (track == "lights") window(), f.row("soft", "weich (ms)", "number", number(300)), f.row("actor", "geht mit", "choice", text(""), actors), f.where("point", "Ort"), f.row("color/0", "Rot", "number", number(1)), f.row("color/1", "Grün", "number", number(.8)), f.row("color/2", "Blau", "number", number(.55)), f.row("intensity", "Stärke", "number", number(4)), f.row("range", "Reichweite (m)", "number", number(12));
        else if (track == "pictures") {
            window(), f.row("picture", "Bild oder Film", "choice", text(""), palette.pictures), f.row("soft", "weich (ms)", "number", number(300)), f.row("fit", "Platz", "choice", text("free"), {"free", "contain", "cover"});
            for (const auto& [part, label] : {std::pair<const char*, const char*>{"from", "Anfang"}, {"to", "Ende"}}) f.row(std::string(part) + "/x", std::string(label) + ": x", "number", number(.5)), f.row(std::string(part) + "/y", std::string(label) + ": y", "number", number(.5)), f.row(std::string(part) + "/size", std::string(label) + ": Größe", "number", number(1));
            f.row("ease", "Übergang", "choice", text("smooth"), eases);
        } else if (track == "sky") f.row("at", "Zeit (ms)", "number", number(0)), f.row("light", "Helligkeit", "number", Json{}), f.row("hour", "Uhrzeit", "number", Json{}), f.row("clouds", "Wolken", "number", Json{}), f.row("rain", "Regen", "number", Json{}), f.row("storm", "Sturm", "number", Json{}), f.row("fog", "Nebel", "number", Json{});
        else if (track == "looks") f.row("at", "Zeit (ms)", "number", number(0)), f.row("exposure", "Belichtung", "number", number(1)), f.row("glow", "Glanz", "number", number(1)), f.row("vignette", "dunkle Ecken", "number", number(0)), f.row("grain", "Korn", "number", number(0));
        else if (track == "choices") f.row("id", "Name", "text", text("")), f.row("at", "Zeit (ms)", "number", number(0));
        else if (track == "cues") {
            const auto kind = thing->at("kind").str;
            f.row("id", "Name", "text", text("")), f.row("at", "Zeit (ms)", "number", number(0)), f.row("kind", "Art", "choice", text("event"), {"event", "sound", "voice", "music"});
            f.row("name", kind == "event" ? "Ereignis" : kind == "music" ? "Musik" : "Klang", kind == "event" ? "text" : "choice", text(""), kind == "event" ? std::vector<std::string>{} : kind == "music" ? optional(palette.music) : palette.sounds);
            if (kind == "sound" || kind == "voice") f.row("place", "Ort", "choice", text(""), optional(palette.places));
            if (kind == "music") f.row("fade", "Blende (ms)", "number", number(0));
            if (kind == "event") f.row("required", "auch beim Überspringen", "bool", boolean(false));
        }
    }
    if (f.rows.arr.empty()) error = "Nothing to fill in at " + path;
    return std::move(f.rows);
}

// ---- What looks wrong -----------------------------------------------------------------------------------------------

Json warningsOf(const Json& root, const CinematicPalette& palette) {
    auto out = arrayValue();
    const auto warn = [&](const std::string& path, const std::string& what) { if (out.arr.size() < 64) out.arr.push_back(object({{"path", text(path)}, {"text", text(what)}})); };
    const auto known = [](const std::vector<std::string>& all, const std::string& id) { return std::find(all.begin(), all.end(), id) != all.end(); };
    const auto place = [&](const std::string& path, const Json& at) { if (at.contains("place") && !known(palette.places, at.at("place").str)) warn(path, "Den Ort " + at.at("place").str + " gibt es in diesem Level nicht"); };
    const auto asset = [&](const std::string& path, const std::vector<std::string>& all, const std::string& id, const char* what) { if (!id.empty() && !known(all, id)) warn(path, std::string(what) + " " + id + " gibt es nicht"); };
    double covered = 0.0;
    for (const auto& shot : root.at("shots").arr) {
        const auto path = "shots/" + shot.at("id").str;
        for (std::size_t i = 0; i < shot.at("keys").arr.size(); ++i) {
            const auto& key = shot.at("keys").arr[i];
            place(path + "/keys/" + std::to_string(i), key.at("eye")), place(path + "/keys/" + std::to_string(i), key.at("look"));
            if (key.at("at").number > shot.at("end").number - shot.at("start").number) warn(path + "/keys/" + std::to_string(i), "Dieser Schlüssel liegt hinter dem Ende der Einstellung");
        }
        if (shot.at("start").number > covered + 1.0) warn(path, "Davor ist eine Lücke: Dort zeigt das Spiel sein eigenes Bild");
        covered = std::max(covered, shot.at("end").number);
    }
    for (const auto& actor : root.at("actors").arr) {
        const auto path = "actors/" + actor.at("id").str;
        asset(path, palette.models, actor.at("model").str, "Das Modell");
        for (std::size_t i = 0; i < actor.at("keys").arr.size(); ++i) {
            const auto& key = actor.at("keys").arr[i];
            place(path + "/keys/" + std::to_string(i), key.at("point"));
            if (key.contains("model")) asset(path + "/keys/" + std::to_string(i), palette.models, key.at("model").str, "Das Modell");
        }
    }
    for (const auto& one : root.at("effects").arr) asset("effects/" + one.at("id").str, palette.effects, one.at("effect").str, "Den Effekt"), place("effects/" + one.at("id").str, one.at("point"));
    for (const auto& one : root.at("lights").arr) place("lights/" + one.at("id").str, one.at("point"));
    for (const auto& one : root.at("pictures").arr) asset("pictures/" + one.at("id").str, palette.pictures, one.at("picture").str, "Das Bild");
    for (const auto& one : root.at("cues").arr) {
        const auto path = "cues/" + one.at("id").str;
        const auto& kind = one.at("kind").str;
        if (kind == "music") asset(path, palette.music, one.at("name").str, "Die Musik");
        if (kind == "sound" || kind == "voice") asset(path, palette.sounds, one.at("name").str, "Den Klang");
        if (one.contains("place") && !known(palette.places, one.at("place").str)) warn(path, "Den Ort " + one.at("place").str + " gibt es in diesem Level nicht");
    }
    const auto& lines = root.at("captions").arr;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const auto path = "captions/" + lines[i].at("id").str;
        const auto& words = lines[i].at("text").str;
        const bool key = words.find(' ') == std::string::npos && words.find('.') != std::string::npos; // a text key: its length is not known here
        const double seconds = (lines[i].at("end").number - lines[i].at("start").number) / 1000.0, letters = double(std::count_if(words.begin(), words.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }));
        if (!key && letters / seconds > 20.0) warn(path, "Zu kurz zum Lesen: " + std::to_string(int(std::ceil(letters / 17.0))) + " Sekunden wären gut");
        for (std::size_t k = i + 1; k < lines.size(); ++k)
            if (lines[k].at("kind").str == lines[i].at("kind").str && lines[k].at("start").number < lines[i].at("end").number && lines[i].at("start").number < lines[k].at("end").number) warn("captions/" + lines[k].at("id").str, "Überdeckt den Text " + lines[i].at("id").str);
    }
    if (root.contains("level")) asset("", palette.levels, root.at("level").str, "Das Level");
    return out;
}
} // namespace

void CinematicDraft::reset() { *this = {}; }

fuhglgraphics::io::Json CinematicDraft::snapshot() const {
    Json document;
    std::string ignored;
    if (!assetId_.empty()) io::parseJson(text_, document, &ignored);
    return object({{"asset", text(assetId_)}, {"definition", std::move(document)}, {"dirty", boolean(dirty())}, {"canUndo", boolean(!undo_.empty())}, {"canRedo", boolean(!redo_.empty())}});
}

bool CinematicDraft::open(const std::filesystem::path& root, const Manifest& manifest, const std::string& id, std::string& error) {
    if (dirty()) return fail(error, "Save or explicitly discard the unsaved cinematic before opening another");
    const auto entry = std::find_if(manifest.assets.begin(), manifest.assets.end(), [&](const auto& one) { return one.id == id && isCinematicPath(one.path); });
    if (entry == manifest.assets.end()) return fail(error, "Unknown cinematic asset: " + id);
    std::string bytes, encoded;
    CinematicDefinition loaded;
    if (!readProjectDocument(root, entry->path, maxDocument, bytes, error) || !parseCinematic(bytes, loaded, error) || !encodeCinematic(loaded, encoded, error)) return false;
    reset();
    assetId_ = id, relativePath_ = entry->path, diskBytes_ = std::move(bytes);
    definition_ = std::move(loaded), text_ = saved_ = std::move(encoded);
    return true;
}

bool CinematicDraft::take(const Json& document, std::string& error) {
    CinematicDefinition next;
    std::string encoded;
    if (!parseCinematic(io::writeJson(document, 0), next, error) || !encodeCinematic(next, encoded, error)) return false;
    if (encoded == text_) return true; // nothing changed: redo stays
    undo_.push_back(std::move(text_));
    if (undo_.size() > historyLimit) undo_.erase(undo_.begin());
    redo_.clear();
    definition_ = std::move(next), text_ = std::move(encoded);
    return true;
}

bool CinematicDraft::travel(std::vector<std::string>& from, std::vector<std::string>& to, const char* nothing, std::string& error) {
    if (from.empty()) return fail(error, nothing);
    CinematicDefinition next;
    if (!parseCinematic(from.back(), next, error)) return false;
    to.push_back(std::move(text_));
    text_ = std::move(from.back());
    from.pop_back();
    definition_ = std::move(next);
    return true;
}

bool CinematicDraft::save(const std::filesystem::path& root, const Manifest& manifest, std::string& error) {
    Manifest disk;
    if (!loadManifest(root, disk, error)) return false;
    for (const auto* one : {&manifest, static_cast<const Manifest*>(&disk)})
        if (std::none_of(one->assets.begin(), one->assets.end(), [&](const auto& asset) { return asset.id == assetId_ && asset.path == relativePath_; })) return fail(error, "The cinematic is not registered under this name any more; reopen it");
    std::string bytes;
    if (!readProjectDocument(root, relativePath_, maxDocument, bytes, error)) return false;
    if (bytes != diskBytes_) return fail(error, "The cinematic changed on disk; save refused");
    if (!dirty()) return true;
    if (!saveCinematic(root, disk, assetId_, definition_, error)) return false;
    diskBytes_ = saved_ = text_;
    return true;
}

bool CinematicDraft::call(const std::filesystem::path& root, const Manifest& manifest, const CinematicPalette& palette, const std::string& tool, const Json& args, Json& result, std::string& error) {
    error.clear();
    if (tool == "cinematic_open" && exactFields(args, {"asset"}) && args.at("asset").isString()) {
        if (!open(root, manifest, args.at("asset").str, error)) return false;
        result = snapshot();
        return true;
    }
    if (tool == "cinematic_inspect" && exactFields(args, {})) { result = snapshot(); return true; }
    if (tool == "cinematic_close" && exactFields(args, {"discard"}) && args.at("discard").isBool()) {
        if (dirty() && !args.at("discard").boolean) return fail(error, "Unsaved cinematic; explicit discard required");
        reset();
        result = snapshot();
        return true;
    }
    if (assetId_.empty()) return fail(error, "Open a cinematic first");
    Json document;
    if (!io::parseJson(text_, document, &error)) return false;
    if (tool == "cinematic_form" && exactFields(args, {"path"}) && args.at("path").isString()) {
        auto rows = formOf(document, args.at("path").str, palette, error);
        if (!error.empty()) return false;
        result = object({{"path", args.at("path")}, {"fields", std::move(rows)}});
        return true;
    }
    if (tool == "cinematic_check" && exactFields(args, {})) { result = object({{"warnings", warningsOf(document, palette)}}); return true; }
    if (tool == "cinematic_edit" && exactFields(args, {"operations"}) && args.at("operations").isArray()) {
        const auto& all = args.at("operations").arr;
        if (all.empty() || all.size() > mostOperations) return fail(error, "cinematic_edit: 1.." + std::to_string(mostOperations) + " operations");
        auto made = arrayValue();
        for (std::size_t i = 0; i < all.size(); ++i)
            if (!all[i].isObject() || !apply(document, all[i], palette, made, error)) return fail(error, "operation " + std::to_string(i) + ": " + (error.empty() ? "expected an object" : error));
        if (!take(document, error)) return false;
        result = snapshot();
        result.obj["made"] = std::move(made);
        return true;
    }
    if (!exactFields(args, {})) return fail(error, "Unknown command or wrong arguments: " + tool);
    if (tool == "cinematic_undo") { if (!travel(undo_, redo_, "Nothing to undo", error)) return false; }
    else if (tool == "cinematic_redo") { if (!travel(redo_, undo_, "Nothing to redo", error)) return false; }
    else if (tool == "cinematic_save") { if (!save(root, manifest, error)) return false; }
    else return fail(error, "Unknown command or wrong arguments: " + tool);
    result = snapshot();
    return true;
}

} // namespace fuhgame::editor

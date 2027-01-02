#pragma once

// The tab "Szenen": choose or create a cutscene, play and scrub it, add things and fill in their fields.
// Works on the draft of the session (cinematic_open ..): nothing is written before "Szene Save".
#include "retro_style.hpp"
#include "scene_timeline.hpp"

#include <fuhgame/project/cinematic.hpp>
#include <fuhglgraphics/ui/widgets.hpp>

#include <cstdio>
#include <optional>

namespace editor_scene {

class ScenePanel {
public:
    using Vec3 = fuhgl::math::Vec3;
    struct Hooks {
        std::function<bool(const std::string&, const Json&)> invoke;     ///< change and refresh
        std::function<bool(const std::string&, const Json&, Json&)> ask; ///< read only
        std::function<const fuhgame::project::CinematicDefinition*()> scene;
        std::function<std::pair<Vec3, Vec3>()> camera;                   ///< eye and target of the free camera
        std::function<bool(const std::string& id, Vec3& at, float& yaw)> place;
        std::function<void(const std::string&)> say;
    };
    void build(ui::Panel& pane, Timeline& view, Hooks hooks) {
        pane_ = &pane, view_ = &view, hooks_ = std::move(hooks);
        view.visible = false;
        // Nothing open: the list and a new one
        scenes_ = list({0, 0, 266, 180}, closed_);
        scenes_->activated.connect([this] { openChosen(); });
        button({0, 186, 266, 27}, "Szene öffnen", [this] { openChosen(); }, closed_);
        label({0, 226, 266, 18}, "Neue Szene (Kleinbuchstaben, ohne Leerzeichen)", closed_);
        name_ = edit({0, 246, 150, 27}, "z. B. ankunft", closed_);
        button({156, 246, 110, 27}, "Szene anlegen", [this] { create(); }, closed_)->tooltip = "Legt scenes/NAME.cinematic.json an. Das Projekt muss gespeichert sein.";
        // A scene is open
        title_ = label({0, 0, 266, 18}, "", open_);
        play_ = button({0, 20, 84, 25}, "Abspielen", [this] { toggle(); }, open_);
        play_->tooltip = "Leertaste. Zeigt Kamera, Figuren, Licht, Bilder und Texte. Ereignisse werden dabei nicht ausgelöst.";
        button({88, 20, 60, 25}, "Anfang", [this] { seek(0.0); }, open_);
        button({152, 20, 55, 25}, "-1 Bild", [this] { step(-1); }, open_);
        button({211, 20, 55, 25}, "+1 Bild", [this] { step(1); }, open_);
        undo_ = button({0, 48, 86, 25}, "Szene Undo", [this] { hooks_.invoke("cinematic_undo", none()); }, open_);
        redo_ = button({90, 48, 86, 25}, "Szene Redo", [this] { hooks_.invoke("cinematic_redo", none()); }, open_);
        save_ = button({180, 48, 86, 25}, "Szene Save", [this] { hooks_.invoke("cinematic_save", none()); }, open_);
        kinds_ = combo({0, 78, 176, 25}, "Spur", open_);
        for (const auto& track : tracks()) kinds_->items.push_back(track.name);
        kinds_->items.insert(kinds_->items.end(), {"Vorlage: Kamerafahrt", "Vorlage: Gespräch", "Vorlage: Titel"});
        kinds_->selected = 0;
        button({180, 78, 86, 25}, "Neu hier", [this] { add(); }, open_)->tooltip = "Fügt am gelben Strich etwas ein. Die Vorlagen sind ein guter Anfang.";
        key_ = button({0, 106, 86, 25}, "+ Schlüssel", [this] { addKey(); }, open_);
        key_->tooltip = "Setzt am gelben Strich einen Schlüssel: eine weitere Stelle der Kamera oder Figur.";
        double_ = button({90, 106, 86, 25}, "Kopie", [this] { edit(R"({"op":"duplicate","path":")" + view_->selected + "\"}"); }, open_);
        delete_ = button({180, 106, 86, 25}, "Entfernen", [this] { remove(); }, open_);
        take_ = button({0, 134, 130, 25}, "Blick übernehmen", [this] { takeView(); }, open_);
        take_->tooltip = "Setzt die Kamera dieses Schlüssels dorthin, wo du gerade schaust.";
        free_ = button({136, 134, 130, 25}, "Kamera: Szene", [this] { freeCamera = !freeCamera; label(); }, open_);
        free_->tooltip = "Szene: durch die Kamera der Szene. Frei: selbst umsehen und den Blick übernehmen.";
        what_ = label({0, 163, 266, 18}, "", open_);
        rows_ = list({0, 182, 266, 152}, open_);
        rows_->selected.onChanged().connect([this] { if (!busy_) showField(); });
        value_ = edit({0, 338, 176, 25}, "Wert", open_);
        value_->committed.connect([this] { if (!busy_) setField(value_->text.get()); });
        apply_ = button({180, 338, 86, 25}, "Setzen", [this] { setField(value_->text.get()); }, open_);
        choices_ = combo({0, 366, 266, 25}, "Auswahl", open_);
        choices_->selected.onChanged().connect([this] { const int row = choices_->selected.get(); if (!busy_ && row >= 0 && row < int(choiceValues_.size())) setField(choiceValues_[std::size_t(row)]); });
        notes_ = list({0, 395, 266, 50}, open_);
        notes_->itemHeight = 16;
        notes_->activated.connect([this] { const int row = notes_->selected.get(); if (row >= 0 && row < int(warnings_.size())) choose(warnings_[std::size_t(row)].first); });
        close_ = button({0, 450, 130, 25}, "Szene schließen", [this] { close(false); }, open_);
        discard_ = button({136, 450, 130, 25}, "Verwerfen", [this] { close(true); }, open_);
        discard_->tooltip = "Schließt die Szene, ohne die Änderungen zu speichern.";

        view.sought = [this](double ms) { playing = false; seek(ms); };
        view.chosen = [this](const std::string& path) { choose(path); };
        view.moved = [this](const std::string& path, double by) { moveTo(path, by); };
        view.resized = [this](const std::string& path, double start, double end) { edit(R"({"op":"set","path":")" + path + R"(/start","value":)" + whole(start) + R"(},{"op":"set","path":")" + path + R"(/end","value":)" + whole(end) + "}"); };
        view.pressed = [this](int what) { if (what == 0) toggle(); else if (what == 2) remove(); else step(what); };
    }

    bool playing = false, freeCamera = false;
    bool visible() const { return pane_ && pane_->visible && hooks_.scene() != nullptr; }
    double now() const { return view_->now; }
    void hide() { playing = false; if (view_) view_->visible = false; }

    /// Once per picture while the tab is open. True when the moment jumped: effects have to start anew.
    bool update(double seconds) {
        const bool jumped = std::exchange(jumped_, false);
        if (!visible() || !playing) return jumped;
        const double before = view_->now;
        view_->now += seconds * 1000.0;
        for (const auto& cue : hooks_.scene()->cues) { // what is heard; events only get a word, nothing happens
            if (cue.at < before || cue.at >= view_->now) continue;
            using Kind = fuhgame::project::CinematicCueKind;
            if (cue.kind == Kind::Event) hooks_.say("Ereignis: " + cue.name);
            else if (cue.kind != Kind::Music && hear) hear(cue.name);
        }
        if (view_->now >= view_->duration()) view_->now = view_->duration(), playing = false, label();
        return jumped;
    }
    std::function<void(const std::string&)> hear;

    /// After every command, and when the tab opens.
    void refresh(bool editable) {
        if (!pane_->visible) return;
        busy_ = true, editable_ = editable;
        Json state;
        hooks_.ask("cinematic_inspect", none(), state);
        const bool open = !state.at("asset").str.empty();
        for (auto* one : closed_) one->visible = !open;
        for (auto* one : open_) one->visible = open;
        view_->visible = open;
        if (!open) {
            Json all;
            ids_.clear(), scenes_->items.clear();
            if (hooks_.ask("cinematic_list", none(), all)) for (const auto& one : all.arr) {
                ids_.push_back(one.at("asset").str);
                scenes_->items.push_back(one.at("asset").str + (one.contains("error") ? " (fehlerhaft)" : "  " + Timeline::clock(one.at("milliseconds").number, false) + "  " + one.at("name").str));
            }
            if (scenes_->selected.get() < 0 && !ids_.empty()) scenes_->selected = 0;
            asset_.clear(), playing = false;
            busy_ = false;
            return;
        }
        if (asset_ != state.at("asset").str) asset_ = state.at("asset").str, view_->now = 0.0, view_->selected.clear(), jumped_ = true;
        state_ = std::move(state);
        view_->show(state_.at("definition"));
        view_->now = std::min(view_->now, view_->duration());
        if (!view_->selected.empty() && !view_->has(view_->selected) && view_->selected.rfind("choices/", 0) != 0) view_->selected.clear();
        Json checked;
        view_->warned.clear(), warnings_.clear(), notes_->items.clear();
        if (hooks_.ask("cinematic_check", none(), checked)) for (const auto& one : checked.at("warnings").arr) {
            view_->warned.insert(one.at("path").str);
            warnings_.emplace_back(one.at("path").str, one.at("text").str);
            notes_->items.push_back("! " + one.at("text").str);
        }
        if (notes_->items.empty()) notes_->items.push_back("Nichts zu bemängeln.");
        fillForm();
        label();
        busy_ = false;
    }

    // For tests that work the window like a person.
    bool chooseField(const std::string& end) {
        for (std::size_t i = 0; i < fields_.size(); ++i) { const auto& path = fields_[i].at("path").str; if (path.size() >= end.size() && path.compare(path.size() - end.size(), end.size(), end) == 0) { rows_->selected = int(i); rows_->ensureVisible(int(i)); return true; } }
        return false;
    }
    bool chooseKind(const std::string& name) { for (std::size_t i = 0; i < kinds_->items.size(); ++i) if (kinds_->items[i] == name) { kinds_->selected = int(i); return true; } return false; }
    bool chooseScene(const std::string& id) { for (std::size_t i = 0; i < ids_.size(); ++i) if (ids_[i] == id) { scenes_->selected = int(i); return true; } return false; }
    ui::LineEdit& value() { return *value_; }
    ui::LineEdit& name() { return *name_; }
    Timeline& view() { return *view_; }
    void seek(double ms) { view_->now = std::clamp(ms, 0.0, view_->duration()); jumped_ = true; }

private:
    static Json none() { Json out; out.type = Json::Type::Object; return out; }
    static Json text(const std::string& value) { Json out; out.type = Json::Type::String; out.str = value; return out; }
    static std::string whole(double value) { return std::to_string(std::llround(value)); }
    static std::string show(const Json& value) {
        if (value.isString()) return value.str;
        if (value.isBool()) return value.boolean ? "ja" : "nein";
        if (!value.isNumber()) return {};
        char out[32]; // as people write it: no more than four places
        std::snprintf(out, sizeof out, "%.4f", value.number);
        std::string words = out;
        words.erase(words.find_last_not_of('0') + 1);
        if (words.back() == '.') words.pop_back();
        return words == "-0" ? "0" : words;
    }
    template <class W> W* put(ui::Rect rect, std::vector<ui::Widget*>& group) { auto& one = pane_->add<W>(); one.rect = rect; group.push_back(&one); return &one; }
    ui::Button* button(ui::Rect rect, const std::string& caption, std::function<void()> callback, std::vector<ui::Widget*>& group) {
        auto* one = put<editor_style::Button>(rect, group);
        one->text = caption, one->role = editor_style::roleFor(caption);
        one->clicked.connect(std::move(callback));
        return one;
    }
    ui::Label* label(ui::Rect rect, const std::string& words, std::vector<ui::Widget*>& group) { auto* one = put<editor_style::Label>(rect, group); one->text = words, one->fontScale = 1.f; return one; }
    ui::ListBox* list(ui::Rect rect, std::vector<ui::Widget*>& group) { auto* one = put<ui::ListBox>(rect, group); one->itemHeight = 19, one->fontScale = 1.f; return one; }
    ui::LineEdit* edit(ui::Rect rect, const char* hint, std::vector<ui::Widget*>& group) { auto* one = put<ui::LineEdit>(rect, group); one->placeholder = hint, one->maxLength = 1024, one->selectAllOnFocus = true; return one; }
    ui::ComboBox* combo(ui::Rect rect, const char* hint, std::vector<ui::Widget*>& group) { auto* one = put<editor_style::ComboBox>(rect, group); one->placeholder = hint, one->maxVisibleItems = 14; return one; }

    bool edit(const std::string& operations) { return send("{\"operations\":[" + operations + "]}"); }
    bool send(const std::string& json) { Json args; return fuhglgraphics::io::parseJson(json, args) && hooks_.invoke("cinematic_edit", args); }
    bool send(const Json& operation) { Json args = none(); args.obj["operations"].type = Json::Type::Array; args.obj["operations"].arr = {operation}; return hooks_.invoke("cinematic_edit", args); }

    void openChosen() {
        const int row = scenes_->selected.get();
        if (row < 0 || row >= int(ids_.size())) return;
        Json args = none();
        args.obj["asset"] = text(ids_[std::size_t(row)]);
        hooks_.invoke("cinematic_open", args);
    }
    void create() {
        const auto id = name_->text.get();
        Json args = none();
        args.obj["id"] = args.obj["name"] = text(id);
        if (!hooks_.invoke("cinematic_create", args) || !hooks_.invoke("project_save", none())) return;
        name_->text = std::string();
        Json open = none();
        open.obj["asset"] = text(id);
        hooks_.invoke("cinematic_open", open);
    }
    void close(bool discard) { Json args = none(); args.obj["discard"].type = Json::Type::Bool; args.obj["discard"].boolean = discard; playing = false; hooks_.invoke("cinematic_close", args); }
    void toggle() {
        if (!visible()) return;
        if (!playing && view_->now >= view_->duration() - 1.0) seek(0.0);
        playing = !playing;
        label();
    }
    void step(int by) { playing = false; seek(view_->now + double(by) * 1000.0 / 60.0); label(); }
    void choose(const std::string& path) { const bool was = std::exchange(busy_, true); view_->selected = path; fillForm(); label(); busy_ = was; }

    std::string thing() const { // the bar a chosen key belongs to
        const auto& path = view_->selected;
        const auto slash = path.find('/', path.find('/') == std::string::npos ? path.size() : path.find('/') + 1);
        return path.substr(0, slash);
    }
    void add() {
        const int row = kinds_->selected.get();
        if (row < 0) return;
        Json op = none();
        op.obj["at"].type = Json::Type::Number, op.obj["at"].number = std::round(view_->now);
        if (row < int(tracks().size())) op.obj["op"] = text("add"), op.obj["path"] = text(tracks()[std::size_t(row)].id);
        else {
            static const char* kinds[] = {"ride", "talk", "title"};
            op.obj["op"] = text("template"), op.obj["kind"] = text(kinds[std::min<std::size_t>(2, std::size_t(row) - tracks().size())]);
        }
        const auto before = paths();
        if (!send(op)) return;
        for (const auto& path : paths()) if (!before.count(path)) { choose(path); break; }
    }
    std::set<std::string> paths() const { std::set<std::string> out; for (const auto& item : view_->items()) out.insert(item.path); return out; }
    void addKey() {
        const auto owner = thing();
        const double at = std::round(view_->now);
        if (!edit(R"({"op":"add","path":")" + owner + R"(/keys","at":)" + whole(at) + "}")) return;
        for (const auto& item : view_->items()) if (item.path == owner) for (const auto& key : item.keys) if (std::abs(key.at - at) < 1.0) choose(key.path);
    }
    void remove() { if (!view_->selected.empty()) edit(R"({"op":"remove","path":")" + view_->selected + "\"}"); }
    void moveTo(const std::string& path, double by) {
        double at = -1.0;
        for (const auto& item : view_->items()) for (const auto& key : item.keys) if (key.path == path) at = key.at + by;
        if (!edit(R"({"op":"move","path":")" + path + R"(","by":)" + whole(by) + "}")) return;
        if (at >= 0.0) for (const auto& item : view_->items()) for (const auto& key : item.keys) if (std::abs(key.at - at) < 1.0 && key.path.compare(0, item.path.size(), path, 0, item.path.size()) == 0) choose(key.path); // its number may have changed
    }
    /// Eye and target of the free camera, written relative to the places the key already uses.
    void takeView() {
        const auto& path = view_->selected;
        const auto& document = state_.at("definition");
        const auto keys = path.find("/keys/");
        if (path.rfind("shots/", 0) != 0 || keys == std::string::npos) return;
        const Json* key = nullptr;
        for (const auto& shot : document.at("shots").arr) if (shot.at("id").str == path.substr(6, keys - 6)) key = &shot.at("keys").arr.at(std::size_t(std::stoul(path.substr(keys + 6))));
        if (!key) return;
        const auto [eye, target] = hooks_.camera();
        std::string all;
        for (const auto& [field, world] : {std::pair<const char*, Vec3>{"eye", eye}, {"look", target}}) {
            const auto& point = key->at(field);
            Vec3 from{};
            float yaw = 0.f;
            const std::string place = point.contains("hero") && point.at("hero").boolean ? "spawn" : point.contains("place") ? point.at("place").str : "";
            if (!place.empty() && !hooks_.place(place, from, yaw)) { hooks_.say("Den Ort " + place + " gibt es in diesem Level nicht."); return; }
            Vec3 off = world - from;
            if (point.contains("turned") && point.at("turned").boolean) { const float c = std::cos(yaw), s = std::sin(yaw); off = {c * off.x - s * off.z, off.y, c * off.z + s * off.x}; }
            for (const auto& [axis, v] : {std::pair<const char*, float>{"0", off.x}, {"1", off.y}, {"2", off.z}})
                all += (all.empty() ? "" : ",") + (R"({"op":"set","path":")" + path + "/" + field + "/offset/" + axis + R"(","value":)" + show([&] { Json n; n.type = Json::Type::Number; n.number = std::round(double(v) * 100.0) / 100.0; return n; }()) + "}");
        }
        if (edit(all)) freeCamera = false, label();
    }

    void fillForm() {
        Json args = none(), form;
        args.obj["path"] = text(view_->selected);
        const int row = rows_->selected.get();
        const auto before = formPath_;
        fields_.clear(), rows_->items.clear();
        if (hooks_.ask("cinematic_form", args, form)) fields_ = form.at("fields").arr;
        formPath_ = view_->selected;
        for (const auto& field : fields_) rows_->items.push_back(field.at("label").str + ": " + show(field.at("value")));
        rows_->selected = fields_.empty() ? -1 : before == formPath_ && row >= 0 ? std::min(row, int(fields_.size()) - 1) : 0;
        if (before != formPath_) rows_->scroll = 0.f;
        showField();
    }
    const Json* field() const { const int row = rows_->selected.get(); return row >= 0 && row < int(fields_.size()) ? &fields_[std::size_t(row)] : nullptr; }
    void showField() {
        const bool was = std::exchange(busy_, true);
        const auto* now = field();
        value_->text = now ? show(now->at("value")) : std::string();
        choices_->items.clear(), choiceValues_.clear();
        int chosen = -1;
        if (now && now->at("kind").str == "bool") choiceValues_ = {"ja", "nein"}, choices_->items = choiceValues_, chosen = now->at("value").boolean ? 0 : 1;
        else if (now && now->contains("choices")) for (const auto& one : now->at("choices").arr) {
            if (one.str == now->at("value").str) chosen = int(choiceValues_.size());
            choiceValues_.push_back(one.str);
            choices_->items.push_back(one.str.empty() ? "(keins)" : one.str == "hero" ? "hero (Spielfigur)" : one.str);
        }
        choices_->selected = chosen;
        choices_->enabled = editable_ && !choiceValues_.empty();
        value_->enabled = apply_->enabled = editable_ && now;
        busy_ = was;
    }
    void setField(const std::string& words) {
        const auto* now = field();
        if (!now || !editable_ || words == show(now->at("value"))) return;
        const auto& kind = now->at("kind").str;
        Json op = none(), value;
        if (kind == "number") {
            auto number = words;
            std::replace(number.begin(), number.end(), ',', '.');
            if (!number.empty() && (!fuhglgraphics::io::parseJson(number, value) || !value.isNumber())) { hooks_.say("Hier gehört eine Zahl hin."); return; } // empty: as if it were not set
        } else if (kind == "bool") value.type = Json::Type::Bool, value.boolean = words == "ja" || words == "true";
        else if (!words.empty() || now->at("path").str.find("/place") != std::string::npos || kind == "text") value = text(words);
        op.obj["op"] = text("set"), op.obj["path"] = now->at("path"), op.obj["value"] = value;
        send(op);
    }
    void label() {
        if (!play_) return;
        play_->text = playing ? "Pause" : "Abspielen";
        free_->text = freeCamera ? "Kamera: frei" : "Kamera: Szene";
        title_->text = asset_ + (state_.at("dirty").boolean ? " (nicht gespeichert)" : "");
        const auto& path = view_->selected;
        what_->text = path.empty() ? "Die ganze Szene" : path;
        const auto owner = thing();
        const bool keyed = owner.rfind("shots/", 0) == 0 || owner.rfind("actors/", 0) == 0;
        undo_->enabled = editable_ && state_.at("canUndo").boolean, redo_->enabled = editable_ && state_.at("canRedo").boolean;
        save_->enabled = editable_ && state_.at("dirty").boolean, discard_->enabled = state_.at("dirty").boolean, close_->enabled = !state_.at("dirty").boolean;
        key_->enabled = editable_ && keyed, take_->enabled = editable_ && path.rfind("shots/", 0) == 0 && path.find("/keys/") != std::string::npos;
        double_->enabled = editable_ && !path.empty() && path == owner, delete_->enabled = editable_ && !path.empty();
    }

    Hooks hooks_;
    ui::Panel* pane_ = nullptr;
    Timeline* view_ = nullptr;
    std::vector<ui::Widget*> closed_, open_;
    ui::ListBox *scenes_ = nullptr, *rows_ = nullptr, *notes_ = nullptr;
    ui::LineEdit *name_ = nullptr, *value_ = nullptr;
    ui::ComboBox *kinds_ = nullptr, *choices_ = nullptr;
    ui::Label *title_ = nullptr, *what_ = nullptr;
    ui::Button *play_ = nullptr, *undo_ = nullptr, *redo_ = nullptr, *save_ = nullptr, *key_ = nullptr, *double_ = nullptr, *delete_ = nullptr, *take_ = nullptr, *free_ = nullptr, *apply_ = nullptr, *close_ = nullptr, *discard_ = nullptr;
    std::vector<std::string> ids_, choiceValues_;
    std::vector<std::pair<std::string, std::string>> warnings_; ///< path and words
    std::vector<Json> fields_;
    std::string asset_, formPath_;
    Json state_;
    bool busy_ = false, editable_ = true, jumped_ = false;
};

} // namespace editor_scene

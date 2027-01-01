#pragma once

// The side of the quest graph: palette, form of the chosen node, and the test
// run. All fields come from schemas; a game module needs no editor code.
#include "quest_graph_view.hpp"
#include "retro_style.hpp"

#include <fuhglgraphics/ui/widgets.hpp>

namespace editor_quest {

class GraphPanel {
public:
    struct Hooks {
        std::function<bool(const std::string&, const Json&)> invoke;        ///< change and refresh
        std::function<bool(const std::string&, const Json&, Json&)> ask;    ///< read, or drive the test run
        std::function<void()> back;
        std::function<void(const std::string& node, const std::string& field)> condition;
    };
    /// `pane`: the form; `run`: the test run beside the graph, 250 x 542.
    void build(ui::Panel& pane, ui::Panel& run, GraphView& view, Hooks hooks) {
        pane_ = &pane, run_ = &run, view_ = &view, hooks_ = std::move(hooks);
        // The tools expect an object, and "no arguments" is null in C++.
        const auto object = [](Json args) { if (args.isNull()) args.type = Json::Type::Object; return args; };
        hooks_.invoke = [call = std::move(hooks_.invoke), object](const std::string& tool, const Json& args) { return call(tool, object(args)); };
        hooks_.ask = [call = std::move(hooks_.ask), object](const std::string& tool, const Json& args, Json& reply) { return call(tool, object(args), reply); };
        view.visible = pane.visible = run.visible = false;
        button({0, 0, 130, 25}, "Graph schließen", [this] { hooks_.back(); });
        button({136, 0, 62, 25}, "Ordnen", [this] { batch(R"({"op":"layout_set","places":{}})"); view_->fit(); })->tooltip = "Legt alle Knoten automatisch neu an.";
        button({202, 0, 64, 25}, "Zeigen", [this] { view_->fit(); })->tooltip = "Zeigt den ganzen Graphen.";
        undo_ = button({0, 28, 86, 25}, "Quest Undo", [this] { hooks_.invoke("quest_undo", {}); });
        redo_ = button({90, 28, 86, 25}, "Quest Redo", [this] { hooks_.invoke("quest_redo", {}); });
        save_ = button({180, 28, 86, 25}, "Quest Save", [this] { hooks_.invoke("quest_save", {}); });
        kinds_ = &pane.add<editor_style::ComboBox>();
        kinds_->rect = {0, 58, 176, 26}, kinds_->maxVisibleItems = 12;
        for (const auto& descriptor : fuhgame::project::questNodeDescriptors())
            if (descriptor.kind != "start" && descriptor.kind != "join") { kindIds_.push_back(descriptor.kind); kinds_->items.push_back(kindName(descriptor.kind)); }
        chooseKind("line");
        insert_ = button({180, 58, 86, 26}, "Einfügen", [this] { insert(); });
        insert_->tooltip = "Setzt den Knoten in die gewählte Verbindung. Alle seine Ausgänge führen zuerst zum alten Ziel.";
        delete_ = button({0, 88, 130, 25}, "Knoten löschen", [this] { Json op = of("node_delete"); op.obj["id"] = text(view_->selectedNode); batch(op); });
        title_ = label({136, 92, 130, 18});
        rows_ = &pane.add<ui::ListBox>();
        rows_->rect = {0, 118, 266, 252}, rows_->itemHeight = 19, rows_->fontScale = 1.f;
        rows_->selected.onChanged().connect([this] { if (!busy_) showField(); });
        value_ = &pane.add<ui::LineEdit>();
        value_->rect = {0, 375, 176, 26}, value_->maxLength = 4096, value_->selectAllOnFocus = true;
        apply_ = button({180, 375, 86, 26}, "Setzen", [this] { setField(value_->text.get()); });
        choices_ = &pane.add<editor_style::ComboBox>();
        choices_->rect = {0, 405, 266, 26}, choices_->maxVisibleItems = 12, choices_->placeholder = "Auswahl";
        choices_->selected.onChanged().connect([this] {
            const int row = choices_->selected.get();
            if (!busy_ && row >= 0 && row < int(choices_->items.size())) setField(choices_->items[std::size_t(row)]);
        });
        add_ = button({0, 435, 86, 25}, "+ Eintrag", [this] { entry("entry_add"); });
        remove_ = button({90, 435, 86, 25}, "- Eintrag", [this] { entry("entry_remove"); });
        condition_ = button({180, 435, 86, 25}, "Bedingung", [this] { openCondition(); });
        condition_->tooltip = "Öffnet den Bedingungs-Editor; eine fehlende Bedingung wird dabei angelegt.";
        warning_ = label({0, 462, 266, 18});
        // Test run
        test_ = button({0, 0, 114, 26}, "Quest testen", [this] { startTest(); }, run_);
        test_->tooltip = "Spielt die Quest ohne Spiel. Ändert weder Dateien noch Spielstände.";
        stop_ = button({118, 0, 116, 26}, "Test beenden", [this] { Json none; hooks_.ask("quest_sim", of("close", "do"), none); testing_ = false; state_ = {}; repaint(); }, run_);
        tick_ = button({0, 32, 74, 26}, "+1 Tick", [this] { sim("step", "ticks", 1); }, run_);
        second_ = button({80, 32, 74, 26}, "+1 s", [this] { sim("step", "ticks", 60); }, run_);
        rewind_ = button({160, 32, 74, 26}, "-1 s", [this] { rewind(); }, run_);
        label({0, 66, 234, 18}, run_)->text = std::string("Was soll passieren?");
        answers_ = &run.add<ui::ListBox>();
        answers_->rect = {0, 86, 234, 120}, answers_->itemHeight = 19, answers_->fontScale = 1.f;
        answers_->activated.connect([this] { answer(); });
        answer_ = button({0, 210, 234, 26}, "Ausführen und weiter", [this] { answer(); }, run_);
        label({0, 244, 234, 18}, run_)->text = std::string("Verlauf:");
        log_ = &run.add<ui::ListBox>();
        log_->rect = {0, 264, 234, 200}, log_->itemHeight = 16, log_->fontScale = 1.f;
        ways_ = button({0, 470, 234, 26}, "Alle Wege prüfen", [this] { explore(); }, run_);
        ways_->tooltip = "Probiert alle Antworten und Ergebnisse durch und nennt Knoten, die nie erreicht werden.";
        view.nodeChosen = [this](const std::string& id) { view_->selectedNode = id; view_->selectedEdge.clear(); fillForm(); };
        view.edgeChosen = [this](const std::string& id) { view_->selectedEdge = id; enable(); };
        view.connected = [this](const std::string& edge, const std::string& node) { Json op = of("connect"); op.obj["edge"] = text(edge); op.obj["target"] = text(node); batch(op); };
        view.moved = [this](const std::string& node, float x, float y) {
            Json op = of("layout_set"), places = snapshot_.at("definition").at("layout");
            if (!places.isObject()) { places = Json{}; places.type = Json::Type::Object; }
            Json at; at.type = Json::Type::Array; at.arr = {number(std::round(x * 4.f) * .25f), number(std::round(y * 4.f) * .25f)};
            places.obj[node] = at; op.obj["places"] = places; batch(op);
        };
        view.nodeMarked = [this](const std::string& node) {
            auto& marks = view_->breakpoints;
            if (!marks.erase(node)) marks.insert(node);
            if (testing_) sendBreakpoints();
        };
    }
    ui::Panel& pane() { return *pane_; }
    GraphView& view() { return *view_; }
    bool visible() const { return pane_ && pane_->visible; }
    void show(bool on) { if (pane_) pane_->visible = run_->visible = view_->visible = on; }

    void refresh(const Json& snapshot, bool editable) {
        if (snapshot.at("asset").str != snapshot_.at("asset").str) { view_->breakpoints.clear(); view_->selectedNode.clear(); testing_ = false; state_ = {}; }
        snapshot_ = snapshot, editable_ = editable;
        Json places, checked;
        hooks_.ask("quest_layout", {}, places);
        view_->show(snapshot_.at("definition"), places);
        view_->warned.clear();
        warnings_.clear();
        if (hooks_.ask("quest_validate", {}, checked)) for (const auto& warning : checked.at("warnings").arr) {
            view_->warned.insert(warning.at("node").str);
            warnings_.emplace_back(warning.at("node").str, warning.at("text").str);
        }
        const auto exists = [&](const std::string& id) { for (const auto& node : view_->nodes()) if (node.id == id) return true; return false; };
        if (!exists(view_->selectedNode)) view_->selectedNode = "start";
        bool edge = false;
        for (const auto& item : snapshot_.at("definition").at("edges").arr) edge = edge || item.at("id").str == view_->selectedEdge;
        if (!edge) view_->selectedEdge.clear();
        if (testing_) { testing_ = false; state_ = {}; } // the quest changed under the test
        fillForm();
        repaint();
    }

    // For tests that work the window like a person.
    bool place(const std::string& id, bool edge, float& x, float& y) { return visible() && view_->place(id, edge, x, y); }
    bool chooseField(const std::string& path) { for (std::size_t i = 0; i < form_.arr.size(); ++i) if (form_.arr[i].at("path").str == path) { rows_->selected = int(i); rows_->ensureVisible(int(i)); return true; } return false; }
    std::string fields() const { std::string out; for (const auto& item : form_.arr) out += item.at("path").str + " "; return out; }
    bool chooseKind(const std::string& kind) { for (std::size_t i = 0; i < kindIds_.size(); ++i) if (kindIds_[i] == kind) { kinds_->selected = int(i); return true; } return false; }
    ui::LineEdit& value() { return *value_; }

private:
    static Json text(const std::string& value) { Json out; out.type = Json::Type::String; out.str = value; return out; }
    static Json number(double value) { Json out; out.type = Json::Type::Number; out.number = value; return out; }
    static Json of(const std::string& name, const char* key = "op") { Json out; out.type = Json::Type::Object; out.obj[key] = text(name); return out; }
    ui::Button* button(ui::Rect rect, const std::string& caption, std::function<void()> callback, ui::Panel* parent = nullptr) {
        auto& b = (parent ? parent : pane_)->add<editor_style::Button>();
        b.rect = rect, b.text = caption, b.role = editor_style::roleFor(caption);
        b.clicked.connect(std::move(callback));
        return &b;
    }
    ui::Label* label(ui::Rect rect, ui::Panel* parent = nullptr) { auto& l = (parent ? parent : pane_)->add<editor_style::Label>(); l.rect = rect, l.fontScale = 1.f; return &l; }
    bool batch(const Json& operation) {
        Json args, list;
        args.type = Json::Type::Object, list.type = Json::Type::Array, list.arr = {operation};
        args.obj["operations"] = list;
        return hooks_.invoke("quest_batch", args);
    }
    bool batch(const std::string& operation) { Json value; return fuhglgraphics::io::parseJson(operation, value) && batch(value); }
    void insert() {
        const int kind = kinds_->selected.get();
        if (kind < 0 || view_->selectedEdge.empty()) return;
        std::set<std::string> before;
        for (const auto& node : view_->nodes()) before.insert(node.id);
        Json op = of("node_insert");
        op.obj["edge"] = text(view_->selectedEdge), op.obj["kind"] = text(kindIds_[std::size_t(kind)]);
        if (!batch(op)) return;
        for (const auto& node : view_->nodes()) if (!before.count(node.id)) { view_->selectedNode = node.id; break; }
        fillForm();
    }
    const Json* field() const { const int row = rows_->selected.get(); return row >= 0 && row < int(form_.arr.size()) ? &form_.arr[std::size_t(row)] : nullptr; }
    void fillForm() {
        const auto* old = field();
        const auto path = old ? old->at("path").str : std::string{};
        Json args;
        args.type = Json::Type::Object;
        args.obj["node"] = text(view_->selectedNode);
        busy_ = true;
        form_ = {};
        hooks_.ask("quest_form", args, form_);
        rows_->items.clear();
        int chosen = form_.arr.size() > 1 ? 1 : 0;
        for (std::size_t i = 0; i < form_.arr.size(); ++i) {
            const auto& row = form_.arr[i];
            const auto& value = row.at("value").str;
            rows_->items.push_back(row.at("label").str + (row.at("kind").str == "header" ? ":" : ": " + (value.empty() ? std::string("-") : value)));
            if (row.at("path").str == path) chosen = int(i);
        }
        rows_->selected = form_.arr.empty() ? -1 : chosen;
        busy_ = false;
        showField();
    }
    void showField() {
        const auto* row = field();
        busy_ = true;
        value_->text = row ? row->at("value").str : std::string{};
        choices_->items.clear();
        if (row) for (const auto& choice : row->at("choices").arr) choices_->items.push_back(choice.str);
        choices_->selected = -1;
        for (std::size_t i = 0; row && i < choices_->items.size(); ++i) if (choices_->items[i] == row->at("value").str) choices_->selected = int(i);
        busy_ = false;
        enable();
    }
    void enable() {
        const auto* row = field();
        const auto kind = row ? row->at("kind").str : std::string{};
        const bool value = editable_ && row && kind != "header" && kind != "condition";
        value_->enabled = apply_->enabled = value;
        choices_->enabled = value && !choices_->items.empty();
        add_->enabled = editable_ && row && row->at("growable").boolean;
        remove_->enabled = editable_ && row && (row->at("removable").boolean || (kind == "condition" && !row->at("value").str.empty() && !row->at("required").boolean));
        condition_->enabled = editable_ && kind == "condition";
        insert_->enabled = editable_ && !view_->selectedEdge.empty();
        delete_->enabled = editable_ && view_->selectedNode != "start";
        undo_->enabled = editable_ && snapshot_.at("canUndo").boolean;
        redo_->enabled = editable_ && snapshot_.at("canRedo").boolean;
        save_->enabled = editable_ && snapshot_.at("dirty").boolean;
        title_->text = view_->selectedNode;
        warning_->text = std::string{};
        for (const auto& [node, words] : warnings_) if (node == view_->selectedNode || (node.empty() && view_->selectedNode == "start")) warning_->text = words;
        view_->caption = !view_->selectedEdge.empty() ? "Einfügen setzt den Knoten in diese Verbindung." :
            "Punkt ziehen: verbinden. Rechtsklick: Haltepunkt. Rad: Zoom.";
    }
    void setField(const std::string& value) {
        const auto* row = field();
        if (!row) return;
        Json op = of("field_set");
        op.obj["node"] = text(view_->selectedNode), op.obj["path"] = row->at("path"), op.obj["value"] = text(value);
        const bool renamed = row->at("path").str == "id";
        if (batch(op) && renamed) { view_->selectedNode = value; fillForm(); }
    }
    void entry(const char* operation) {
        const auto* row = field();
        if (!row) return;
        if (row->at("kind").str == "condition") { setField({}); return; }
        Json op = of(operation);
        op.obj["node"] = text(view_->selectedNode), op.obj["path"] = row->at("path");
        batch(op);
    }
    void openCondition() {
        const auto* row = field();
        if (!row) return;
        const auto path = row->at("path").str;
        if (row->at("value").str.empty()) setField("neu");
        hooks_.condition(view_->selectedNode, path);
    }

    // The test run (QE-13)
    bool sim(const std::string& what, const char* key = nullptr, double value = 0) {
        Json args = of(what, "do"), reply;
        if (key) args.obj[key] = number(value);
        if (!hooks_.ask("quest_sim", args, reply)) return false;
        state_ = std::move(reply);
        repaint();
        return true;
    }
    void sendBreakpoints() {
        Json args = of("break", "do"), nodes, reply;
        nodes.type = Json::Type::Array;
        for (const auto& node : view_->breakpoints) nodes.arr.push_back(text(snapshot_.at("asset").str + "/" + node));
        args.obj["nodes"] = nodes;
        hooks_.ask("quest_sim", args, reply);
    }
    void startTest() {
        if (!sim("open")) return;
        testing_ = true;
        sendBreakpoints();
        Json args = of("start", "do"), reply;
        args.obj["quest"] = snapshot_.at("asset");
        if (hooks_.ask("quest_sim", args, reply)) state_ = std::move(reply);
        repaint();
    }
    void rewind() {
        const double tick = std::atof(state_.at("tick").str.c_str());
        sim("rewind", "ticks", std::clamp(tick, 1.0, 60.0));
    }
    void answer() {
        const int row = answers_->selected.get();
        if (row < 0 || row >= int(moves_.size())) return;
        Json reply;
        if (hooks_.ask("quest_sim", moves_[std::size_t(row)], reply)) sim("step", "ticks", 1);
    }
    void explore() {
        Json none;
        if (!testing_ && !hooks_.ask("quest_sim", of("open", "do"), none)) return;
        Json args = of("explore", "do"), found;
        args.obj["quest"] = snapshot_.at("asset");
        if (!hooks_.ask("quest_sim", args, found)) return;
        log_->items.clear();
        std::map<std::string, int> ends;
        for (const auto& path : found.at("paths").arr) ++ends[path.at("end").str];
        for (const auto& [end, count] : ends) log_->items.push_back(std::to_string(count) + " Wege: " + endName(end));
        for (const auto& node : found.at("unvisited").arr) log_->items.push_back("Nie erreicht: " + node.str);
        if (!found.at("complete").boolean) log_->items.push_back("Nicht alles geprüft (zu viele Wege)");
    }
    static std::string endName(const std::string& end) {
        return end == "completed" ? "geschafft" : end == "failed" ? "gescheitert" : end == "cancelled" ? "abgebrochen" : end == "repeats" ? "wiederholt sich" :
            end == "waits for ever" ? "wartet für immer" : end;
    }
    /// What the test shows, and the moves that are possible now.
    void repaint() {
        view_->active.clear();
        moves_.clear();
        answers_->items.clear();
        const auto id = snapshot_.at("asset").str;
        for (const auto& instance : state_.at("instances").arr) if (instance.at("quest").str == id && (instance.at("status").str == "waiting" || instance.at("status").str == "running"))
            for (const auto& at : instance.at("at").arr) {
                const auto node = at.at("node").str;
                view_->active.insert(node);
                for (const auto& item : snapshot_.at("definition").at("nodes").arr) if (item.at("id").str == node) {
                    if (item.at("kind").str == "objective") for (const bool good : {true, false}) {
                        Json move = of("objective", "do"), flag;
                        flag.type = Json::Type::Bool, flag.boolean = good;
                        move.obj["node"] = text(node), move.obj["success"] = flag;
                        moves_.push_back(move), answers_->items.push_back(node + (good ? ": geschafft" : ": gescheitert"));
                    }
                    if (item.at("kind").str == "wait-event") {
                        Json move = of("event", "do"), payload;
                        payload.type = Json::Type::Object;
                        for (const auto& name : {"level", "placement", "item", "from"}) payload.obj[name] = text("x");
                        const auto event = item.at("config").at("event").at("id").str;
                        fill(event, payload, item.at("config").at("where"), instance);
                        move.obj["event"] = text(event), move.obj["payload"] = payload;
                        moves_.push_back(move), answers_->items.push_back("Ereignis: " + event);
                    }
                }
            }
        for (const auto& offer : state_.at("offers").arr) {
            const auto who = offer.at("speaker").str.empty() ? std::string{} : offer.at("speaker").str + ": ";
            if (offer.at("options").arr.empty()) { Json move = of("decide", "do"); move.obj["option"] = text(""); moves_.push_back(move); answers_->items.push_back(who + offer.at("text").str); }
            for (const auto& option : offer.at("options").arr) {
                Json move = of("decide", "do");
                move.obj["option"] = option.at("id");
                moves_.push_back(move), answers_->items.push_back((option.at("available").boolean ? "> " : "(gesperrt) ") + option.at("text").str);
            }
        }
        if (!view_->active.empty()) view_->reveal(*view_->active.begin());
        int first = moves_.empty() ? -1 : 0; // the first answer that is not locked
        for (std::size_t i = 0; i < moves_.size(); ++i) if (answers_->items[i].rfind("(gesperrt)", 0) != 0) { first = int(i); break; }
        answers_->selected = first;
        log_->items.clear();
        if (testing_) {
            log_->items.push_back("Tick " + state_.at("tick").str + (state_.at("stoppedAt").str.empty() ? "" : ", Halt bei " + state_.at("stoppedAt").str));
            for (const auto& [name, value] : state_.at("facts").obj) log_->items.push_back(name + " = " + value.str);
            for (const auto& job : state_.at("jobs").arr) log_->items.push_back("Folge " + job.at("name").str + " in " + job.at("in").str);
            for (const auto& action : state_.at("actions").arr) log_->items.push_back(action.at("tick").str + ": " + action.at("action").str + " " + action.at("outcome").str);
        }
        tick_->enabled = second_->enabled = rewind_->enabled = stop_->enabled = testing_;
        answer_->enabled = testing_ && !moves_.empty();
    }
    void fill(const std::string& event, Json& payload, const Json& where, const Json& instance) {
        // Exactly the fields of the contract, and values the filter accepts.
        std::map<std::string, std::string> fields;
        fuhgame::project::QuestNodeRegistry engine;
        if (const auto* schema = engine.eventSchemas().find(event)) for (const auto& item : schema->fields) fields[item.first] = item.second == fuhgame::project::QuestValueKind::String ? "string" : "number";
        for (const auto& own : snapshot_.at("definition").at("events").arr) if (own.at("id").str == event) for (const auto& [name, kind] : own.at("fields").obj) fields[name] = kind.str;
        payload.obj.clear();
        for (const auto& [name, kind] : fields) {
            if (kind == "boolean") payload.obj[name].type = Json::Type::Bool;
            else payload.obj[name] = kind == "integer" || kind == "number" ? number(1) : text("x");
        }
        for (const auto& [name, source] : where.obj) {
            if (source.contains("literal")) payload.obj[name] = source.at("literal");
            else if (source.contains("parameter")) payload.obj[name] = instance.at("parameters").at(source.at("parameter").str);
            else if (source.contains("local")) payload.obj[name] = instance.at("locals").at(source.at("local").str);
        }
    }

    ui::Panel *pane_ = nullptr, *run_ = nullptr;
    GraphView* view_ = nullptr;
    Hooks hooks_;
    ui::Button *undo_ = nullptr, *redo_ = nullptr, *save_ = nullptr, *insert_ = nullptr, *delete_ = nullptr, *apply_ = nullptr, *add_ = nullptr, *remove_ = nullptr, *condition_ = nullptr;
    ui::Button *test_ = nullptr, *tick_ = nullptr, *second_ = nullptr, *rewind_ = nullptr, *ways_ = nullptr, *answer_ = nullptr, *stop_ = nullptr;
    ui::Label *title_ = nullptr, *warning_ = nullptr;
    ui::ListBox *rows_ = nullptr, *answers_ = nullptr, *log_ = nullptr;
    ui::ComboBox *kinds_ = nullptr, *choices_ = nullptr;
    ui::LineEdit* value_ = nullptr;
    std::vector<std::string> kindIds_;
    std::vector<std::pair<std::string, std::string>> warnings_;
    std::vector<Json> moves_;
    Json snapshot_, form_, state_;
    bool busy_ = false, editable_ = true, testing_ = false;
};

} // namespace editor_quest

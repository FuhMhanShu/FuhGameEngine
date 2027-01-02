#pragma once

// The quest as a picture: nodes with their ways out, over the 3D view.
// Pure widget: it draws what it is given and reports what the user wants;
// every change goes through the same commands as MCP.
#include <fuhgame/editor/quest_authoring.hpp>
#include <fuhglgraphics/ui/widget.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <set>

namespace editor_quest {
namespace ui = fuhglgraphics::ui;
using fuhglgraphics::io::Json;
using Vec4 = fuhgl::math::Vec4;

inline const char* kindName(const std::string& kind) {
    static const std::pair<const char*, const char*> names[] = {{"start", "Start"}, {"complete", "Geschafft"}, {"fail", "Gescheitert"}, {"cancel", "Abbruch"},
        {"branch", "Verzweigung"}, {"wait-ticks", "Warten (Ticks)"}, {"objective", "Ziel"}, {"guard", "Bedingung"}, {"action", "Aktion"}, {"assign", "Variable"},
        {"wait-time", "Warten (Sekunden)"}, {"wait-event", "Auf Ereignis warten"}, {"emit-event", "Ereignis melden"}, {"schedule", "Folge vormerken"},
        {"unschedule", "Folge streichen"}, {"line", "Jemand spricht"}, {"choice", "Entscheidung"}, {"journal", "Tagebuch"}, {"fork", "Gleichzeitig"},
        {"join", "Zusammenführen"}, {"subquest", "Andere Quest"}, {"quest", "Quest"}};
    for (const auto& [id, name] : names) if (kind == id) return name;
    return "";
}

class GraphView : public ui::Widget {
public:
    struct Node { std::string id, kind, note; std::vector<std::string> ports; float x = 0.f, y = 0.f; };
    struct Edge { std::string id, from, port, to; };
    std::function<void(const std::string&)> nodeChosen, edgeChosen, nodeMarked; ///< marked: right click
    std::function<void(const std::string& edge, const std::string& node)> connected;
    std::function<void(const std::string& node, float x, float y)> moved;
    std::set<std::string> active, breakpoints, warned;
    std::string selectedNode, selectedEdge;
    std::string caption;

    /// Keeps the view where it is unless another quest is shown.
    void show(const Json& graph, const Json& places) {
        const auto id = graph.at("id").str;
        nodes_.clear();
        edges_.clear();
        for (const auto& item : graph.at("nodes").arr) {
            Node node{item.at("id").str, item.at("kind").str, note(item), {}};
            if (node.kind == "quest") for (const auto& port : item.at("ports").arr) node.ports.push_back(port.str); // the overview of all quests
            else node.ports = fuhgame::editor::quests::ports(item);
            if (const auto* at = places.find(node.id)) node.x = float(at->arr.at(0).number), node.y = float(at->arr.at(1).number);
            nodes_.push_back(std::move(node));
        }
        for (const auto& item : graph.at("edges").arr)
            edges_.push_back({item.at("id").str, item.at("from").at("node").str, item.at("from").at("port").str, item.at("to").at("node").str});
        if (id != shown_) { shown_ = id; selectedEdge.clear(); fitted_ = whole_ = false; }
    }
    void fit() { fitted_ = false, whole_ = true; }
    /// Brings a node into view at a readable size.
    void reveal(const std::string& id) {
        fitNow();
        const auto* node = find(id);
        if (!node) return;
        const auto r = box(*node);
        if (zoom_ >= readable && r.x >= abs.x && r.y >= abs.y && r.right() <= abs.right() && r.bottom() <= abs.bottom() - 20.f) return;
        zoom_ = std::max(zoom_, 1.f);
        panX_ = abs.w * .5f - (node->x * unit + nodeWidth * .5f) * zoom_;
        panY_ = abs.h * .5f - (node->y * unit + height(*node) * .5f) * zoom_;
    }
    const std::vector<Node>& nodes() const { return nodes_; }

    /// Middle of a node or connection in window units, for tests that click.
    bool place(const std::string& id, bool edge, float& x, float& y) {
        if (!edge) reveal(id);
        else for (const auto& item : edges_) if (item.id == id) reveal(item.from);
        if (edge) {
            for (const auto& item : edges_) if (item.id == id) {
                const auto line = curve(item);
                x = line[line.size() / 2].x, y = line[line.size() / 2].y;
                return true;
            }
            return false;
        }
        for (const auto& node : nodes_) if (node.id == id) { const auto r = box(node); x = r.x + r.w * .5f, y = r.y + 8.f * zoom_; return true; }
        return false;
    }

    bool onEvent(const ui::Event& e) override {
        fitNow();
        if (e.type == ui::EventType::Wheel && abs.contains(e.x, e.y)) {
            const float before = zoom_;
            zoom_ = std::clamp(zoom_ * (e.wheelDelta > 0.f ? 1.15f : 1.f / 1.15f), 0.12f, 2.f);
            const float wx = (e.x - abs.x - panX_) / before, wy = (e.y - abs.y - panY_) / before; // the point under the mouse stays
            panX_ = e.x - abs.x - wx * zoom_, panY_ = e.y - abs.y - wy * zoom_;
            return true;
        }
        if (e.type == ui::EventType::MouseButton && e.down && abs.contains(e.x, e.y)) {
            startX_ = lastX_ = e.x, startY_ = lastY_ = e.y;
            dragged_ = false;
            drag_ = Drag::View;
            held_.clear();
            if (e.button == ui::MouseButton::Right) {
                if (const auto* node = nodeAt(e.x, e.y); node && nodeMarked) nodeMarked(node->id);
                drag_ = Drag::None;
                return true;
            }
            if (const auto* port = portAt(e.x, e.y)) { drag_ = Drag::Port; held_ = port->id; if (edgeChosen) edgeChosen(port->id); return true; }
            if (const auto* node = nodeAt(e.x, e.y)) { drag_ = Drag::Node; held_ = node->id; if (nodeChosen) nodeChosen(node->id); return true; }
            if (const auto* edge = edgeAt(e.x, e.y)) { drag_ = Drag::None; if (edgeChosen) edgeChosen(edge->id); }
            return true;
        }
        if (e.type == ui::EventType::MouseMove && drag_ != Drag::None) {
            dragged_ = dragged_ || std::hypot(e.x - startX_, e.y - startY_) > 4.f;
            if (dragged_ && drag_ == Drag::View) panX_ += e.x - lastX_, panY_ += e.y - lastY_;
            if (dragged_ && drag_ == Drag::Node) for (auto& node : nodes_) if (node.id == held_) node.x += (e.x - lastX_) / (unit * zoom_), node.y += (e.y - lastY_) / (unit * zoom_);
            lastX_ = e.x, lastY_ = e.y;
            return true;
        }
        if (e.type == ui::EventType::MouseButton && !e.down && drag_ != Drag::None) {
            const auto what = std::exchange(drag_, Drag::None);
            const auto id = held_;
            if (what == Drag::Port && dragged_) { if (const auto* node = nodeAt(e.x, e.y); node && connected) { const auto to = node->id; connected(id, to); } }
            else if (what == Drag::Node && dragged_) { for (const auto& node : nodes_) if (node.id == id && moved) { const auto copy = node; moved(copy.id, copy.x, copy.y); break; } }
            return true;
        }
        return e.type == ui::EventType::MouseMove;
    }
    ui::CursorKind cursorKind() const override { return ui::CursorKind::Hand; }

    void render(ui::Batch2D& b, const ui::Theme&, float, float) const override {
        const_cast<GraphView*>(this)->fitNow();
        b.pushScissor(abs);
        b.fillRect(abs, {0.07f, 0.09f, 0.12f, 1.f});
        const float step = unit * zoom_;
        if (step > 14.f) for (float x = std::fmod(panX_, step); x < abs.w; x += step) for (float y = std::fmod(panY_, step); y < abs.h; y += step)
            b.fillRect({abs.x + (x < 0.f ? x + step : x), abs.y + (y < 0.f ? y + step : y), 1.5f, 1.5f}, {0.20f, 0.24f, 0.30f, 1.f});
        for (const auto& edge : edges_) {
            const auto line = curve(edge);
            const bool chosen = edge.id == selectedEdge;
            const auto colour = chosen ? Vec4{1.f, .82f, .35f, 1.f} : portColour(edge.port);
            for (std::size_t i = 1; i < line.size(); ++i) b.line(line[i - 1].x, line[i - 1].y, line[i].x, line[i].y, colour, chosen ? 3.f : 1.7f);
            const auto end = line.back();
            for (int k = 0; k < 5; ++k) b.line(end.x - float(k) * zoom_ * 1.4f, end.y - float(k) * zoom_, end.x - float(k) * zoom_ * 1.4f, end.y + float(k) * zoom_, colour, 1.6f * zoom_);
        }
        for (const auto& node : nodes_) {
            const auto r = box(node);
            const auto head = kindColour(node.kind);
            if (active.count(node.id)) b.fillRect({r.x - 4.f, r.y - 4.f, r.w + 8.f, r.h + 8.f}, {.35f, .95f, .55f, 1.f}, nullptr, {0, 0, 1, 1}, 7.f);
            b.fillRect(r, {.13f, .17f, .22f, 1.f}, nullptr, {0, 0, 1, 1}, 5.f);
            b.fillRect({r.x, r.y, r.w, 17.f * zoom_}, head, nullptr, {0, 0, 1, 1}, 5.f);
            if (node.id == selectedNode) b.outlineRect(r, {1.f, .82f, .35f, 1.f}, 2.5f, 5.f);
            else if (warned.count(node.id)) b.outlineRect(r, {.95f, .62f, .20f, 1.f}, 1.5f, 5.f);
            if (zoom_ < readable) { // overview: only the names, at full size
                words(b, node.id, r.x + 3.f, r.y + 17.f * zoom_ + 3.f, r.w - 6.f, {.92f, .94f, .90f, 1.f});
                continue;
            }
            words(b, kindName(node.kind), r.x + 6.f * zoom_, r.y + 4.5f * zoom_, r.w - 20.f * zoom_, {1.f, 1.f, 1.f, 1.f});
            words(b, node.id, r.x + 6.f * zoom_, r.y + 21.f * zoom_, r.w - 12.f * zoom_, {.92f, .94f, .90f, 1.f});
            words(b, node.note, r.x + 6.f * zoom_, r.y + 32.f * zoom_, r.w - 12.f * zoom_, {.62f, .71f, .78f, 1.f});
            if (breakpoints.count(node.id)) b.fillCircle(r.x + r.w - 9.f * zoom_, r.y + 8.5f * zoom_, 5.f * zoom_, {.95f, .25f, .22f, 1.f});
            for (std::size_t i = 0; i < node.ports.size(); ++i) {
                const auto at = socket(node, i);
                b.fillCircle(at.x, at.y, 4.f * zoom_, portColour(node.ports[i]));
                const auto label = portName(node.ports[i]);
                words(b, label, std::max(r.x + 6.f * zoom_, at.x - (8.f * float(length(label)) + 8.f) * zoom_), at.y - 4.f * zoom_, r.w - 12.f * zoom_, {.75f, .80f, .84f, 1.f});
            }
        }
        if (drag_ == Drag::Port && dragged_) for (const auto& edge : edges_) if (edge.id == held_) { const auto from = curve(edge).front(); b.line(from.x, from.y, lastX_, lastY_, {1.f, .82f, .35f, 1.f}, 2.5f); }
        b.fillRect({abs.x, abs.bottom() - 20.f, abs.w, 20.f}, {.05f, .07f, .10f, .92f});
        b.text(ui::Font{1.f}, caption, abs.x + 8.f, abs.bottom() - 14.f, {.80f, .86f, .90f, 1.f});
        b.popScissor();
    }

private:
    static constexpr float unit = 36.f, nodeWidth = 4.5f * unit, readable = .8f;
    struct Point { float x, y; };
    enum class Drag { None, View, Node, Port };

    static std::size_t length(const std::string& text) { return std::size_t(std::count_if(text.begin(), text.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; })); }
    void words(ui::Batch2D& b, const std::string& text, float x, float y, float room, const Vec4& colour) const {
        const float size = std::max(1.f, zoom_);
        auto cut = text;
        const auto most = std::size_t(std::max(0.f, room / (8.f * size)));
        if (length(cut) > most) { // whole characters only
            std::size_t bytes = 0;
            for (std::size_t n = 0; bytes < cut.size() && n + 2 < most; ++n) do ++bytes; while (bytes < cut.size() && (static_cast<unsigned char>(cut[bytes]) & 0xC0) == 0x80);
            cut = cut.substr(0, bytes) + "..";
        }
        b.text(ui::Font{size}, cut, x, y, colour);
    }
    static std::string portName(const std::string& port) {
        static const std::pair<const char*, const char*> names[] = {{"next", "weiter"}, {"true", "ja"}, {"false", "nein"}, {"error", "Fehler"}, {"success", "geschafft"}, {"failure", "gescheitert"},
            {"applied", "erledigt"}, {"rejected", "abgelehnt"}, {"event", "passiert"}, {"timeout", "Frist vorbei"}, {"none", "nichts wählbar"}};
        for (const auto& [id, name] : names) if (port == id) return name;
        return port;
    }
    static Vec4 portColour(const std::string& port) {
        if (port == "error" || port == "failure" || port == "rejected") return {.86f, .42f, .38f, 1.f};
        if (port == "timeout" || port == "false" || port == "none") return {.72f, .62f, .42f, 1.f};
        return {.45f, .68f, .78f, 1.f};
    }
    static Vec4 kindColour(const std::string& kind) {
        if (kind == "start") return {.20f, .48f, .36f, 1.f};
        if (kind == "complete") return {.22f, .55f, .30f, 1.f};
        if (kind == "fail" || kind == "cancel") return {.58f, .26f, .26f, 1.f};
        if (kind == "line" || kind == "choice" || kind == "journal") return {.46f, .34f, .60f, 1.f};
        if (kind == "action" || kind == "schedule" || kind == "unschedule" || kind == "emit-event" || kind == "assign") return {.60f, .42f, .18f, 1.f};
        if (kind == "fork" || kind == "join" || kind == "subquest" || kind == "quest") return {.20f, .42f, .58f, 1.f};
        return {.30f, .38f, .48f, 1.f};
    }
    static std::string note(const Json& node) {
        const auto& kind = node.at("kind").str;
        const auto& config = node.at("config");
        if (kind == "action") { const auto& id = node.at("action").at("id").str; return id.substr(id.find('.') + 1); }
        if (kind == "wait-ticks") return std::to_string(int(node.at("ticks").number)) + " Ticks";
        if (kind == "wait-time") return fuhglgraphics::io::writeJson(config.at("seconds"), 0) + " s";
        if (kind == "branch") return node.at("variable").str;
        if (kind == "wait-event" || kind == "emit-event") return config.at("event").at("id").str;
        if (kind == "line" || (kind == "choice" && config.at("strategy").str == "player")) return config.at("text").str;
        if (kind == "choice") return config.at("strategy").str;
        if (kind == "journal") return config.at("entry").str + ": " + config.at("state").str;
        if (kind == "assign") return config.at("local").str;
        if (kind == "schedule" || kind == "unschedule") return config.at("name").str;
        if (kind == "subquest") return config.at("quest").str;
        if (kind == "quest") return node.at("note").str;
        return {};
    }
    void fitNow() {
        if (fitted_ || nodes_.empty() || abs.w < 50.f) return;
        float left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f;
        for (const auto& node : nodes_) {
            left = std::min(left, node.x * unit), top = std::min(top, node.y * unit);
            right = std::max(right, node.x * unit + nodeWidth), bottom = std::max(bottom, node.y * unit + height(node));
        }
        zoom_ = std::clamp(std::min((abs.w - 40.f) / (right - left), (abs.h - 60.f) / (bottom - top)), 0.12f, 1.25f);
        panX_ = (abs.w - (left + right) * zoom_) * .5f;
        panY_ = (abs.h - 20.f - (top + bottom) * zoom_) * .5f;
        if (zoom_ < readable && !whole_) { // open large quests where they begin
            zoom_ = 1.f;
            panX_ = 24.f - left;
            panY_ = (abs.h - 20.f) * .5f - (nodes_.front().y * unit + height(nodes_.front()) * .5f);
        }
        fitted_ = true;
    }
    static float height(const Node& node) { return 44.f + 13.f * float(node.ports.size()); }
    ui::Rect box(const Node& node) const { return {abs.x + panX_ + node.x * unit * zoom_, abs.y + panY_ + node.y * unit * zoom_, nodeWidth * zoom_, height(node) * zoom_}; }
    Point socket(const Node& node, std::size_t port) const { const auto r = box(node); return {r.x + r.w, r.y + (51.f + 13.f * float(port)) * zoom_}; }
    const Node* find(const std::string& id) const { for (const auto& node : nodes_) if (node.id == id) return &node; return nullptr; }
    std::vector<Point> curve(const Edge& edge) const {
        const auto *from = find(edge.from), *to = find(edge.to);
        if (!from || !to) return {{0, 0}, {0, 0}};
        const auto port = std::size_t(std::find(from->ports.begin(), from->ports.end(), edge.port) - from->ports.begin());
        const auto a = socket(*from, std::min(port, from->ports.empty() ? 0 : from->ports.size() - 1));
        const auto r = box(*to);
        const Point d{r.x, r.y + 8.f * zoom_};
        const bool back = d.x < a.x; // around below both nodes
        const float reach = back ? 70.f * zoom_ : std::max(24.f * zoom_, (d.x - a.x) * .5f);
        const float low = back ? std::max(box(*from).bottom(), r.bottom()) + 26.f * zoom_ : 0.f;
        const Point b1{a.x + reach, back ? low : a.y}, c1{d.x - reach, back ? low : d.y};
        std::vector<Point> out;
        for (int i = 0; i <= 18; ++i) {
            const float t = float(i) / 18.f, u = 1.f - t;
            out.push_back({u * u * u * a.x + 3.f * u * u * t * b1.x + 3.f * u * t * t * c1.x + t * t * t * d.x, u * u * u * a.y + 3.f * u * u * t * b1.y + 3.f * u * t * t * c1.y + t * t * t * d.y});
        }
        return out;
    }
    const Node* nodeAt(float x, float y) const { for (auto node = nodes_.rbegin(); node != nodes_.rend(); ++node) if (box(*node).contains(x, y)) return &*node; return nullptr; }
    const Edge* portAt(float x, float y) const {
        for (const auto& node : nodes_) for (std::size_t i = 0; i < node.ports.size(); ++i) {
            const auto at = socket(node, i);
            if (std::hypot(at.x - x, at.y - y) < 8.f * std::max(.7f, zoom_)) for (const auto& edge : edges_) if (edge.from == node.id && edge.port == node.ports[i]) return &edge;
        }
        return nullptr;
    }
    const Edge* edgeAt(float x, float y) const {
        const Edge* best = nullptr;
        float near = 9.f;
        for (const auto& edge : edges_) {
            const auto line = curve(edge);
            for (std::size_t i = 1; i < line.size(); ++i) {
                const float dx = line[i].x - line[i - 1].x, dy = line[i].y - line[i - 1].y, all = dx * dx + dy * dy;
                const float t = all > 0.f ? std::clamp(((x - line[i - 1].x) * dx + (y - line[i - 1].y) * dy) / all, 0.f, 1.f) : 0.f;
                if (const float far = std::hypot(line[i - 1].x + t * dx - x, line[i - 1].y + t * dy - y); far < near) near = far, best = &edge;
            }
        }
        return best;
    }

    std::vector<Node> nodes_;
    std::vector<Edge> edges_;
    std::string shown_, held_;
    float zoom_ = 1.f, panX_ = 0.f, panY_ = 0.f, startX_ = 0.f, startY_ = 0.f, lastX_ = 0.f, lastY_ = 0.f;
    Drag drag_ = Drag::None;
    bool dragged_ = false, fitted_ = false, whole_ = false;
};

} // namespace editor_quest

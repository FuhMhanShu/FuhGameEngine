#pragma once

// The time axis of a cutscene below the 3D view: one row per track, things as bars, moments as diamonds.
// Pure widget: it draws the document it is given and reports what the user wants; every change goes through cinematic_edit, like MCP.
#include <fuhglgraphics/io/json.hpp>
#include <fuhglgraphics/ui/widget.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace editor_scene {
namespace ui = fuhglgraphics::ui;
using fuhglgraphics::io::Json;
using Vec4 = fuhgl::math::Vec4;

struct Track { const char* id; const char* name; Vec4 colour; };
inline const std::vector<Track>& tracks() {
    static const std::vector<Track> all{{"shots", "Kamera", {.24f, .47f, .62f, 1.f}}, {"actors", "Figuren", {.44f, .36f, .62f, 1.f}}, {"captions", "Texte", {.62f, .52f, .24f, 1.f}},
        {"choices", "Fragen", {.76f, .44f, .28f, 1.f}}, {"pictures", "Bilder", {.55f, .32f, .46f, 1.f}}, {"effects", "Effekte", {.66f, .36f, .24f, 1.f}}, {"lights", "Licht", {.66f, .60f, .30f, 1.f}},
        {"sky", "Himmel", {.30f, .50f, .44f, 1.f}}, {"looks", "Bildlook", {.38f, .44f, .52f, 1.f}}, {"fades", "Blenden", {.34f, .36f, .42f, 1.f}}, {"cues", "Ton, Ereignis", {.28f, .55f, .36f, 1.f}}};
    return all;
}

class Timeline : public ui::Widget {
public:
    struct Key { std::string path; double at = 0.0; }; ///< absolute time
    struct Item { std::string path, label; int track = 0, lane = 0; double start = 0.0, end = 0.0; bool moment = false; std::vector<Key> keys; };
    std::function<void(double ms)> sought;
    std::function<void(const std::string& path)> chosen;
    std::function<void(const std::string& path, double by)> moved;             ///< a bar or a diamond
    std::function<void(const std::string& path, double start, double end)> resized;
    std::function<void(int what)> pressed;                                      ///< 0 play or pause, -1 and 1 one picture, 2 delete
    std::set<std::string> warned;
    std::string selected;
    double now = 0.0;

    Timeline() { focusable = true; }

    void show(const Json& document) {
        duration_ = document.isObject() ? document.at("duration").number : 0.0;
        items_.clear();
        lanes_.assign(tracks().size(), 1);
        if (!document.isObject()) return;
        for (std::size_t t = 0; t < tracks().size(); ++t) {
            const auto& all = document.at(tracks()[t].id).arr;
            std::vector<double> ends; // per lane: where it is free again
            for (std::size_t i = 0; i < all.size(); ++i) {
                const auto& one = all[i];
                Item item;
                item.track = int(t);
                item.path = std::string(tracks()[t].id) + "/" + (one.contains("id") ? one.at("id").str : std::to_string(i));
                item.label = labelOf(one);
                item.moment = !one.contains("start");
                item.start = one.at(item.moment ? "at" : "start").number, item.end = item.moment ? item.start : one.at("end").number;
                if (one.contains("keys")) for (std::size_t k = 0; k < one.at("keys").arr.size(); ++k) item.keys.push_back({item.path + "/keys/" + std::to_string(k), item.start + one.at("keys").arr[k].at("at").number});
                const double reach = item.moment ? item.start + duration_ / 60.0 : item.end;
                auto lane = std::find_if(ends.begin(), ends.end(), [&](double end) { return end <= item.start + 1e-6; });
                item.lane = int(lane - ends.begin());
                if (lane == ends.end()) ends.push_back(reach); else *lane = reach;
                items_.push_back(std::move(item));
            }
            lanes_[t] = std::max(1, int(ends.size()));
        }
        if (shownLength_ != duration_) { shownLength_ = duration_; from_ = 0.0, to_ = duration_; }
        if (drag_ != Drag::None && drag_ != Drag::Seek) drag_ = Drag::None;
    }
    void whole() { from_ = 0.0, to_ = duration_; }
    double duration() const { return duration_; }
    const std::vector<Item>& items() const { return items_; }
    bool has(const std::string& path) const {
        for (const auto& item : items_) { if (item.path == path) return true; for (const auto& key : item.keys) if (key.path == path) return true; }
        return false;
    }
    /// Window position of a bar or a diamond, for tests that use the mouse. `edge`: its right end.
    bool place(const std::string& path, bool edge, float& x, float& y) {
        for (const auto& item : items_) {
            const auto r = box(item);
            if (item.path == path) { x = item.moment ? r.x + r.w * .5f : edge ? r.right() - 2.f : r.x + std::min(r.w * .5f, 30.f) + 9.f, y = r.y + 3.5f; return true; }
            for (const auto& key : item.keys) if (key.path == path) { x = xOf(key.at), y = r.bottom() - 4.f; return true; }
        }
        return false;
    }
    float xOf(double ms) const { return abs.x + labels + float((ms - from_) / std::max(1.0, to_ - from_)) * axis(); }

    bool onEvent(const ui::Event& e) override {
        if (e.type == ui::EventType::Key && e.keyDown && pressed) {
            if (e.key == ' ') pressed(0); else if (e.key == ui::KeyLeft) pressed(-1); else if (e.key == ui::KeyRight) pressed(1); else if (e.key == ui::KeyDelete) pressed(2); else return false;
            return true;
        }
        if (e.type == ui::EventType::Wheel && abs.contains(e.x, e.y)) {
            if (e.x < abs.x + labels || (e.modifiers & ui::ModShift)) { scroll_ = std::clamp(scroll_ - e.wheelDelta * row, 0.f, std::max(0.f, height() - (abs.h - ruler))); return true; }
            const double under = timeAt(e.x), share = (under - from_) / std::max(1.0, to_ - from_);
            const double length = std::clamp((to_ - from_) * (e.wheelDelta > 0.f ? .8 : 1.25), 200.0, std::max(200.0, duration_));
            from_ = std::clamp(under - length * share, 0.0, std::max(0.0, duration_ - length)), to_ = from_ + length;
            return true;
        }
        if (e.type == ui::EventType::MouseButton && e.down && e.button == ui::MouseButton::Left && abs.contains(e.x, e.y)) {
            startX_ = e.x, by_ = 0.0, drag_ = Drag::None;
            if (e.x < abs.x + labels) return true;
            if (e.y >= abs.y + ruler) for (const auto& item : items_) for (const auto& key : item.keys)
                if (const auto r = box(item); std::abs(e.x - xOf(key.at)) < 6.f && e.y > r.bottom() - 9.f && e.y <= r.bottom() + 1.f) return take(key.path, Drag::Move, key.at, key.at);
            if (e.y >= abs.y + ruler) for (auto item = items_.rbegin(); item != items_.rend(); ++item) {
                const auto r = box(*item);
                if (!r.contains(e.x, e.y)) continue;
                const bool wide = !item->moment && r.w > 22.f;
                return take(item->path, wide && e.x > r.right() - 6.f ? Drag::End : wide && e.x < r.x + 6.f ? Drag::Start : Drag::Move, item->start, item->end);
            }
            drag_ = Drag::Seek;
            if (sought) sought(std::clamp(timeAt(e.x), 0.0, duration_));
            return true;
        }
        if (e.type == ui::EventType::MouseMove && drag_ != Drag::None) {
            if (drag_ == Drag::Seek) { if (sought) sought(std::clamp(timeAt(e.x), 0.0, duration_)); return true; }
            if (std::abs(e.x - startX_) < 3.f && by_ == 0.0) return true;
            by_ = snapped(timeAt(e.x) - timeAt(startX_));
            return true;
        }
        if (e.type == ui::EventType::MouseButton && !e.down && drag_ != Drag::None) {
            const auto what = std::exchange(drag_, Drag::None);
            const double by = std::exchange(by_, 0.0);
            if (by == 0.0 || what == Drag::Seek) return true;
            const auto path = held_; // the callback shows a new document
            if (what == Drag::Move && moved) moved(path, by);
            else if (resized) resized(path, what == Drag::Start ? first_ + by : first_, what == Drag::End ? last_ + by : last_);
            return true;
        }
        return e.type == ui::EventType::MouseMove;
    }
    ui::CursorKind cursorKind() const override { return ui::CursorKind::Hand; }

    void render(ui::Batch2D& b, const ui::Theme&, float, float) const override {
        const ui::Font font{1.f};
        b.pushScissor(abs);
        b.fillRect(abs, {.07f, .09f, .12f, 1.f});
        for (std::size_t t = 0; t < tracks().size(); ++t) {
            const float y = top(int(t)), h = row * float(lanes_.empty() ? 1 : lanes_[t]);
            b.fillRect({abs.x, y, abs.w, h - 1.f}, t % 2 ? Vec4{.10f, .125f, .16f, 1.f} : Vec4{.085f, .105f, .14f, 1.f});
        }
        static const double steps[] = {100, 200, 500, 1000, 2000, 5000, 10000, 30000, 60000, 300000};
        double step = steps[9];
        for (const double one : steps) if (float(one / std::max(1.0, to_ - from_)) * axis() > 46.f) { step = one; break; }
        for (double at = std::ceil(from_ / step) * step; at <= to_ && at <= duration_ + 1.0; at += step) b.fillRect({xOf(at), abs.y + ruler, 1.f, abs.h}, {.20f, .24f, .30f, .7f});
        for (const auto& item : items_) {
            const bool held = drag_ != Drag::None && drag_ != Drag::Seek && held_ == item.path;
            auto shown = item;
            if (held && drag_ != Drag::End) shown.start += by_;
            if (held && drag_ != Drag::Start) shown.end += by_;
            const auto r = box(shown);
            if (r.right() < abs.x + labels || r.x > abs.right()) continue;
            const bool mine = selected == item.path || (selected.size() > item.path.size() && selected.compare(0, item.path.size() + 1, item.path + "/") == 0);
            auto colour = tracks()[std::size_t(item.track)].colour;
            if (item.moment) {
                for (int k = 0; k <= 5; ++k) b.fillRect({r.x + 5.f - float(k), r.y + 1.f + float(k), 2.f * float(k) + 1.f, 11.f - 2.f * float(k)}, mine ? Vec4{1.f, .82f, .35f, 1.f} : warned.count(item.path) ? Vec4{.95f, .62f, .20f, 1.f} : Vec4{colour.x * 1.4f, colour.y * 1.4f, colour.z * 1.4f, 1.f});
                b.text(font, cut(item.label, axis() * .18f), r.x + 14.f, r.y + 3.f, {.80f, .86f, .90f, 1.f});
                continue;
            }
            b.fillRect(r, colour, nullptr, {0, 0, 1, 1}, 3.f);
            if (mine) b.outlineRect(r, {1.f, .82f, .35f, 1.f}, 2.f, 3.f);
            else if (warned.count(item.path)) b.outlineRect(r, {.95f, .62f, .20f, 1.f}, 1.5f, 3.f);
            b.text(font, cut(item.label, r.w - 10.f), std::max(r.x, abs.x + labels) + 5.f, r.y + (item.keys.empty() ? 4.f : 1.5f), {.96f, .97f, .95f, 1.f});
            for (const auto& key : item.keys) {
                const float x = xOf(key.at + (held || held_ == key.path ? (drag_ == Drag::Move ? by_ : 0.0) : 0.0)), y = r.bottom() - 4.f;
                const bool this_ = selected == key.path;
                for (int k = 0; k <= 3; ++k) b.fillRect({x - float(k), y - 3.f + float(k), 2.f * float(k) + 1.f, 7.f - 2.f * float(k)}, this_ ? Vec4{1.f, .82f, .35f, 1.f} : warned.count(key.path) ? Vec4{.95f, .62f, .20f, 1.f} : Vec4{.92f, .95f, .97f, 1.f});
            }
        }
        // the column with the names and the ruler lie over everything
        b.fillRect({abs.x, abs.y + ruler, labels, abs.h}, {.055f, .07f, .10f, 1.f});
        for (std::size_t t = 0; t < tracks().size(); ++t) b.text(font, tracks()[t].name, abs.x + 5.f, top(int(t)) + 4.f, {.72f, .79f, .84f, 1.f});
        b.fillRect({abs.x, abs.y, abs.w, ruler}, {.05f, .07f, .10f, 1.f});
        for (double at = std::ceil(from_ / step) * step; at <= to_ && at <= duration_ + 1.0; at += step) b.text(font, clock(at, step < 1000.0), xOf(at) + 2.f, abs.y + 4.f, {.60f, .68f, .74f, 1.f});
        b.text(font, clock(now, true), abs.x + 5.f, abs.y + 4.f, {1.f, .82f, .35f, 1.f});
        if (const float x = xOf(now); x >= abs.x + labels) { b.fillRect({x - 1.f, abs.y, 2.f, abs.h}, {1.f, .82f, .35f, .9f}); b.fillRect({x - 4.f, abs.y, 9.f, 4.f}, {1.f, .82f, .35f, 1.f}); }
        b.popScissor();
    }
    static std::string clock(double ms, bool tenths) {
        const long long all = std::llround(ms), seconds = all / 1000;
        auto two = std::to_string(seconds % 60);
        if (two.size() < 2) two.insert(0, "0");
        return std::to_string(seconds / 60) + ":" + two + (tenths ? "." + std::to_string(all % 1000 / 100) : "");
    }

private:
    static constexpr float labels = 108.f, ruler = 15.f, row = 16.f;
    enum class Drag { None, Seek, Move, Start, End };

    static std::string labelOf(const Json& one) {
        for (const char* name : {"text", "model", "effect", "picture", "name"}) if (one.contains(name) && !one.at(name).str.empty()) return one.at(name).str;
        if (one.contains("id")) return one.at("id").str;
        return {};
    }
    static std::string cut(const std::string& text, float room) {
        std::size_t bytes = 0;
        for (float x = 8.f; bytes < text.size() && x <= room; x += 8.f) do ++bytes; while (bytes < text.size() && (static_cast<unsigned char>(text[bytes]) & 0xC0) == 0x80);
        return text.substr(0, bytes);
    }
    float axis() const { return std::max(10.f, abs.w - labels - 8.f); }
    double timeAt(float x) const { return from_ + double((x - abs.x - labels) / axis()) * (to_ - from_); }
    float top(int track) const { float y = abs.y + ruler - scroll_; for (int t = 0; t < track && t < int(lanes_.size()); ++t) y += row * float(lanes_[std::size_t(t)]); return y; }
    float height() const { float h = 0.f; for (const int lanes : lanes_) h += row * float(lanes); return h; }
    ui::Rect box(const Item& item) const {
        const float y = top(item.track) + row * float(item.lane) + 1.f;
        if (item.moment) return {xOf(item.start) - 5.f, y, 11.f, row - 3.f};
        const float x = xOf(item.start);
        return {x, y, std::max(4.f, xOf(item.end) - x), row - 3.f};
    }
    bool take(const std::string& path, Drag how, double first, double last) {
        held_ = path, drag_ = how, first_ = first, last_ = last;
        if (chosen) { const auto copy = path; chosen(copy); }
        drag_ = how; // choosing may have shown the document again
        return true;
    }
    /// To the edges of other things and the line of the moment when they are near, else to tenths of a second.
    double snapped(double by) const {
        const double reach = 6.0 / double(axis()) * (to_ - from_);
        double best = reach, out = 0.0;
        bool found = false;
        const auto try_ = [&](double edge) {
            for (const double mine : {first_, last_}) {
                if ((drag_ == Drag::Start && mine != first_) || (drag_ == Drag::End && mine != last_)) continue;
                if (const double off = edge - (mine + by); std::abs(off) < best) best = std::abs(off), out = by + off, found = true;
            }
        };
        for (const auto& item : items_) if (item.path != held_ && held_.compare(0, item.path.size(), item.path) != 0) try_(item.start), try_(item.end);
        try_(now), try_(0.0), try_(duration_);
        if (found) return std::round(out);
        const double mine = drag_ == Drag::End ? last_ : first_;
        return std::round((mine + by) / 100.0) * 100.0 - mine;
    }

    std::vector<Item> items_;
    std::vector<int> lanes_;
    double duration_ = 0.0, shownLength_ = -1.0, from_ = 0.0, to_ = 1.0, first_ = 0.0, last_ = 0.0, by_ = 0.0;
    float scroll_ = 0.f, startX_ = 0.f;
    std::string held_;
    Drag drag_ = Drag::None;
};

} // namespace editor_scene

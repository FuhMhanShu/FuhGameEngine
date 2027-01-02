#include <fuhgame/runtime/hud_renderer.hpp>
#include <fuhgame/runtime/texts.hpp>

#include <fuhgl/gl/texture.hpp>
#include <fuhgl/gl/types.hpp>
#include <fuhglgraphics/ui/batch2d.hpp>

#include <algorithm>
#include <cmath>
#include <memory>

namespace fuhgame::runtime {
namespace ui = fuhglgraphics::ui;
using fuhgl::math::Vec3;
using fuhgl::math::Vec4;

using hud::HudButton;
using hud::HudStock;

namespace {
constexpr int cell = 128, perRow = 8, sheetWidth = cell * perRow; // one texture for letters, pictures and plain areas
constexpr double noteSeconds = 6.0;

Vec4 faded(const Vec4& c, float alpha) { return {c.x, c.y, c.z, c.w * alpha}; }
std::string numberText(double value) { return std::to_string(static_cast<long long>(std::llround(value))); }
} // namespace

struct HudRenderer::Impl {
    ui::Batch2D batch;
    fuhgl::Texture sheet{fuhgl::Texture::Target::Tex2D};
    std::map<std::string, int> slots;
    std::map<std::string, std::unique_ptr<fuhgl::Texture>> large; ///< boards: one texture each
    std::map<std::string, std::unique_ptr<fuhgl::Texture>> scene; ///< pictures of the running cutscene
    std::map<std::string, std::pair<int, int>> sceneSizes;
    std::map<std::string, std::pair<int, int>> sizes;             ///< of the large pictures, pixels
    std::map<std::string, double> notes; ///< first seen
    hud::HudFont font;
    hud::HudStyle look;
    int sheetHeight = 0, picturesTop = 0;
    float s = 1.f;
    std::function<void(const HudRect&, int, double)> figure;

    ui::Rect uv(float x, float y, float w, float h) const { return {x / float(sheetWidth), y / float(sheetHeight), w / float(sheetWidth), h / float(sheetHeight)}; }
    void area(float x, float y, float w, float h, const Vec4& colour, float round) {
        batch.fillRect({x, y, w, h}, colour, &sheet, uv(float(sheetWidth) - 20.f, 20.f, 1.f, 1.f), round); // a white spot of the sheet: all in one draw call
    }
    void picture(const std::string& name, float x, float y, float size, float alpha = 1.f) {
        const auto found = slots.find(name);
        if (found == slots.end()) return;
        const float px = float(found->second % perRow * cell), py = float(picturesTop + found->second / perRow * cell);
        batch.fillRect({x, y, size, size}, {1.f, 1.f, 1.f, alpha}, &sheet, uv(px + 2.f, py + 2.f, float(cell) - 4.f, float(cell) - 4.f)); // nothing of the neighbours
    }
    void letters(const std::string& text, float x, float y, float size, const Vec4& colour) {
        const float k = size / float(font.em);
        for (const auto* glyph : font.layout(text)) {
            const auto& g = *glyph;
            if (g.w > 0.f && g.code != ' ')
                batch.fillRect({x + (g.left - 1.f) * k, y + (g.top - 1.f) * k, (g.w + 2.f) * k, (g.h + 2.f) * k}, colour, &sheet, uv(g.x - 1.f, g.y - 1.f, g.w + 2.f, g.h + 2.f));
            x += g.advance * k;
        }
    }
    /// `y` is the top of the line; `edge` > 0 draws an look.text outline of that many pixels.
    void text(const std::string& text, float x, float y, float size, const Vec4& colour, float edge = 0.f) {
        if (edge > 0.f)
            for (int i = 0; i < 8; ++i) letters(text, x + edge * std::cos(float(i) * .7853982f), y + edge * std::sin(float(i) * .7853982f), size, faded(look.outline, colour.w));
        letters(text, x, y, size, colour);
    }
    void centred(const std::string& value, float middle, float y, float size, const Vec4& colour, float edge = 0.f) { text(value, middle - font.textWidth(value, size) * .5f, y, size, colour, edge); }
    /// Paper with a thick look.text edge, a hard shadow, a light upper edge and printed dots.
    void panel(const HudRect& r, const Vec4& fill, float round = 9.f, float alpha = 1.f) {
        const float edge = std::max(1.f, look.edgeWidth * s), corner = round * look.corners * s;
        alpha *= look.opacity;
        if (look.shadow > 0.f) area(r.x + .5f * s, r.y + 2.f * s, r.w + 1.f * s, r.h + 1.f * s, {0.f, 0.f, 0.f, look.shadow * alpha}, corner);
        area(r.x, r.y, r.w, r.h, faded(look.edge, alpha), corner);
        area(r.x + edge, r.y + edge, r.w - 2.f * edge, r.h - 2.f * edge, {fill.x * .84f, fill.y * .82f, fill.z * .80f, alpha}, std::max(0.f, corner - edge));
        area(r.x + edge, r.y + edge, r.w - 2.f * edge, r.h - 2.f * edge - 1.8f * s, {fill.x, fill.y, fill.z, alpha}, std::max(0.f, corner - edge));
        if (!look.dots) return;
        const float step = 4.f * s; // dots thin out towards the top left
        for (int row = 0; row < 4; ++row)
            for (int k = 0; k < 7 - row; ++k) {
                const float size = (1.8f - .38f * float(row)) * s, x = r.x + r.w - 7.f * s - float(k) * step - (row % 2 ? step * .5f : 0.f), y = r.y + r.h - 7.5f * s - float(row) * step * .87f;
                if (x < r.x + 8.f * s || y < r.y + 6.f * s) continue;
                area(x - size * .5f, y - size * .5f, size, size, {fill.x * .74f, fill.y * .70f, fill.z * .66f, .55f * alpha}, size * .5f);
            }
    }
    void bar(float x, float y, float w, float h, float share, const Vec4& colour) {
        const float edge = std::max(1.f, 1.3f * s);
        area(x, y, w, h, look.edge, h * .5f);
        area(x + edge, y + edge, w - 2.f * edge, h - 2.f * edge, faded(look.outline, .75f), h * .5f - edge);
        const float full = (w - 2.f * edge) * std::clamp(share, 0.f, 1.f);
        if (full > h - 2.f * edge) {
            area(x + edge, y + edge, full, h - 2.f * edge, colour, h * .5f - edge);
            area(x + edge + 3.f * s, y + edge + 1.5f * s, std::max(0.f, full - 6.f * s), std::max(1.f, (h - 2.f * edge) * .25f), {1.f, 1.f, 1.f, .45f}, 1.5f * s);
        }
    }
    void key(const std::string& first, float right, float y) { // the game names the key it asks for, the player sees the one chosen
        if (first.empty()) return;
        const std::string& letter = hud::shownKey(first);
        const float w = std::max(13.f, font.textWidth(letter, 9.f) + 7.f) * s, x = right - w;
        area(x, y, w, 13.f * s, look.edge, 3.5f * s);
        area(x + s, y + s, w - 2.f * s, 11.f * s, look.key, 2.5f * s);
        centred(letter, x + w * .5f, y + .2f * s, 9.f * s, look.text);
    }
    Vec4 buttonFill(const HudButton& button, bool hover, const Vec3& accent) const {
        Vec4 fill = button.chosen ? Vec4{accent.x, accent.y, accent.z, 1.f} : look.panel;
        if (!button.enabled) return look.disabled;
        if (hover) fill = {std::min(1.f, fill.x * .5f + look.highlight.x * .5f + .05f), std::min(1.f, fill.y * .5f + look.highlight.y * .5f + .05f), fill.z * .5f + look.highlight.z * .5f, 1.f};
        return fill;
    }
    void chip(const HudStock& stock, const HudRect& r) {
        panel(r, look.panel, 9.f);
        picture(stock.picture(), r.x - 2.f * s, r.y - 4.f * s, 35.f * s);
        text(numberText(stock.amount) + stock.suffix, r.x + 34.f * s, r.y + 2.6f * s, 15.f * s, look.text);
    }
    void wide(const HudButton& button, const HudRect& r, bool hover, const Vec3& accent, float size, bool brief = false) { // picture, title and key in one row
        panel(r, buttonFill(button, hover, accent), 7.f);
        picture(button.picture, r.x + 3.f * s, r.y + (r.h - 24.f * s) * .5f, 24.f * s, button.enabled ? 1.f : .5f);
        if (!brief) text(button.title, r.x + 28.f * s, r.y + (r.h - size * 1.42f * s) * .5f - .5f * s, size * s, button.enabled ? look.text : look.disabledText);
        key(button.key, r.x + r.w - 5.f * s, r.y + (r.h - 13.f * s) * .5f - .5f * s);
    }
    void board(const hud::HudBoard& board, const hud::GameHudLayout& at, const Vec3& accent, const HudButton* hover, int width, int height) {
        area(0.f, 0.f, float(width), float(height), faded(look.outline, .55f), 0.f);
        const float solid = look.opacity;
        look.opacity = 1.f; // nothing of the world shines through
        panel(at.board, look.panel, 14.f);
        text(board.title, at.board.x + 16.f * s, at.board.y + 5.f * s, 21.f * s, look.text);
        const auto& map = at.boardPicture;
        const float edge = std::max(1.f, look.edgeWidth * s);
        area(map.x - edge, map.y - edge, map.w + 2.f * edge, map.h + 2.f * edge, look.edge, 0.f);
        if (const auto found = large.find(board.picture); found != large.end()) batch.fillRect({map.x, map.y, map.w, map.h}, {1.f, 1.f, 1.f, 1.f}, found->second.get(), {0.f, 0.f, 1.f, 1.f});
        else area(map.x, map.y, map.w, map.h, look.bubble, 0.f);
        const auto middle = [&](const std::string& id) -> const HudRect* {
            for (std::size_t i = 0; i < std::min(board.marks.size(), at.boardMarks.size()); ++i)
                if (board.marks[i].button.id == id) return &at.boardMarks[i];
            return nullptr;
        };
        for (const auto& link : board.links) {
            const auto *a = middle(link.from), *b = middle(link.to);
            if (!a || !b) continue;
            const float ax = a->x + a->w * .5f, ay = a->y + a->h * .5f, dx = b->x + b->w * .5f - ax, dy = b->y + b->h * .5f - ay, way = std::hypot(dx, dy);
            const float bend = .10f * way, dot = (link.strong ? 5.6f : 4.2f) * s;
            const int count = std::clamp(int(way / (9.f * s)), 1, 120);
            for (int i = 1; i < count; ++i) { // slightly curved, like drawn by hand
                const float t = float(i) / float(count), off = bend * 4.f * t * (1.f - t), x = ax + dx * t - dy / std::max(1.f, way) * off, y = ay + dy * t + dx / std::max(1.f, way) * off;
                area(x - dot * .5f - s, y - dot * .5f - s, dot + 2.f * s, dot + 2.f * s, faded(look.outline, link.strong ? .9f : .45f), dot);
                area(x - dot * .5f, y - dot * .5f, dot, dot, link.strong ? look.highlight : faded(look.bubble, .75f), dot * .5f);
            }
        }
        for (std::size_t i = 0; i < std::min(board.marks.size(), at.boardMarks.size()); ++i) {
            const auto& mark = board.marks[i];
            auto r = at.boardMarks[i];
            const bool on = hover == &mark.button;
            if (mark.button.chosen || on) { const float more = (mark.button.chosen ? 5.f : 3.f) * s; area(r.x - more, r.y - more, r.w + 2.f * more, r.h + 2.f * more, mark.button.chosen ? look.title : look.light, r.w); }
            Vec4 ground = !mark.button.enabled ? look.disabled : mark.button.tint ? Vec4{mark.button.tint->x, mark.button.tint->y, mark.button.tint->z, 1.f} : look.panel;
            area(r.x, r.y, r.w, r.h, look.edge, r.w * .5f);
            area(r.x + 2.f * s, r.y + 2.f * s, r.w - 4.f * s, r.h - 4.f * s, ground, r.w * .5f);
            picture(mark.button.picture, r.x + 4.f * s, r.y + 4.f * s, r.w - 8.f * s, mark.button.enabled ? 1.f : .6f);
            const float big = 14.f * s, small = 10.f * s, gap = 6.f * s;
            // As far as the next mark beside it or the edge of the picture; a longer name is written smaller.
            float room = mark.left ? r.x - gap - map.x : map.x + map.w - r.x - r.w - gap;
            for (const auto& other : at.boardMarks) {
                if (std::fabs(other.y - r.y) > r.h * .6f) continue;
                const float way = mark.left ? r.x - gap - other.x - other.w : other.x - r.x - r.w - gap;
                if (way > 0.f) room = std::min(room, way);
            }
            const auto label = [&](const std::string& value, float size, float y) {
                const float least = size * .7f, full = font.textWidth(value, size);
                if (full > room) size = std::max(least, size * room / full);
                const float w = font.textWidth(value, size), x = mark.left ? r.x - gap - w : r.x + r.w + gap;
                this->text(value, x, y, size, look.light, 1.5f * s);
            };
            label(mark.button.title, big, r.y + (mark.text.empty() ? 11.f : 4.f) * s);
            if (!mark.text.empty()) label(mark.text, small, r.y + 22.f * s);
            if (!mark.button.badge.empty()) { // a small red seal at the edge
                const float w = std::max(19.f, font.textWidth(mark.button.badge, 13.f) + 9.f) * s, bx = r.x + r.w - 10.f * s, by = r.y - 7.f * s;
                area(bx, by, w, 19.f * s, look.edge, 9.5f * s);
                area(bx + 1.5f * s, by + 1.5f * s, w - 3.f * s, 16.f * s, look.danger, 8.f * s);
                centred(mark.button.badge, bx + w * .5f, by + .2f * s, 13.f * s, look.light);
            }
        }
        for (const auto& label : board.labels) centred(label.text, map.x + label.x * map.w, map.y + label.y * map.h - label.size * .7f * s, label.size * s, look.light, 1.7f * s);
        const auto& side = at.boardSide;
        float y = side.y;
        if (board.info) {
            const auto& info = *board.info;
            area(side.x, y, 57.f * s, 57.f * s, look.edge, 8.f * s);
            area(side.x + 1.2f * s, y + 1.2f * s, 54.6f * s, 54.6f * s, {accent.x, accent.y, accent.z, 1.f}, 7.f * s);
            picture(info.picture, side.x + 1.5f * s, y + 1.5f * s, 54.f * s);
            float size = 19.f;
            while (size > 10.f && font.textWidth(info.title, size * s) > side.w - 68.f * s) size -= .5f;
            text(info.title, side.x + 66.f * s, y + (info.bar >= 0.f ? 2.f : 14.f) * s, size * s, look.text);
            if (info.bar >= 0.f) {
                bar(side.x + 66.f * s, y + 34.f * s, side.w - 68.f * s, 15.f * s, info.bar, look.good);
                centred(info.barText, side.x + 66.f * s + (side.w - 68.f * s) * .5f, y + 34.f * s, 10.f * s, look.light, 1.f * s);
            }
            y += 66.f * s;
            const float end = (at.boardButtons.empty() ? side.y + side.h : at.boardButtons.front().y) - 6.f * s - float(std::min<std::size_t>(board.details.size(), 8)) * 16.f * s;
            for (const auto& line : font.wrap(info.text, 12.5f * s, side.w)) {
                if (y + 16.5f * s > end) break;
                text(line, side.x, y, 12.5f * s, look.text);
                y += 16.5f * s;
            }
            y += 6.f * s;
        }
        for (std::size_t i = 0; i < std::min<std::size_t>(board.details.size(), 8); ++i, y += 16.f * s) text(board.details[i], side.x, y, 11.5f * s, look.text);
        for (std::size_t i = 0; i < at.boardButtons.size(); ++i) wide(board.buttons[i], at.boardButtons[i], hover == &board.buttons[i] && board.buttons[i].enabled, accent, 14.f);
        look.opacity = solid;
    }
    Vec4 judged(int verdict) const { return verdict > 0 ? look.good : verdict < 0 ? look.danger : faded(look.text, .6f); }
    void arrow(int verdict, float x, float y, float size) { picture(verdict > 0 ? "engine.better" : verdict < 0 ? "engine.worse" : "engine.same", x, y, size); }
    /// Paper of one item: name in the colour of its rarity, its lines, a word about it.
    void paper(const hud::HudTip::Card& card, const HudRect& r) {
        const float k = s;
        panel(r, look.panel, 9.f);
        const Vec4 tint = card.tint ? Vec4{card.tint->x, card.tint->y, card.tint->z, 1.f} : look.edge;
        area(r.x + 5.f * k, r.y + 5.f * k, r.w - 10.f * k, 48.f * k, faded(tint, .30f), 6.f * k * look.corners);
        area(r.x + 5.f * k, r.y + 52.f * k, r.w - 10.f * k, 2.2f * k, tint, 1.f * k);
        picture(card.picture, r.x + 7.f * k, r.y + 7.f * k, 44.f * k);
        const float x = r.x + 55.f * k, room = r.w - 62.f * k;
        text(card.head, x, r.y + 5.5f * k, 9.f * k, faded(look.text, .75f));
        float size = 14.f;
        while (size > 8.5f && font.textWidth(card.title, size * k) > room) size -= .5f;
        text(card.title, x, r.y + 16.f * k, size * k, look.text);
        size = 9.5f;
        while (size > 6.5f && font.textWidth(card.kind, size * k) > room) size -= .5f;
        text(card.kind, x, r.y + 35.f * k, size * k, faded(look.text, .85f));
        float y = r.y + 57.f * k;
        for (std::size_t i = 0; i < std::min<std::size_t>(card.lines.size(), 9); ++i, y += 15.f * k) {
            const auto& line = card.lines[i];
            text(line.label, r.x + 10.f * k, y, 11.f * k, look.text);
            text(line.value, r.x + r.w - 10.f * k - font.textWidth(line.value, 11.5f * k), y - .3f * k, 11.5f * k, line.verdict == 0 ? look.text : judged(line.verdict));
        }
        if (card.text.empty()) return;
        y += 4.f * k;
        const auto lines = font.wrap(card.text, 10.f * k, r.w - 18.f * k);
        for (std::size_t i = 0; i < std::min<std::size_t>(lines.size(), 6); ++i, y += 13.f * k) text(lines[i], r.x + 10.f * k, y, 10.f * k, faded(look.text, .8f));
    }
    void tip(const hud::HudTip& tip, const HudRect& beside, int width, int height, bool stacked = false) {
        const auto at = hud::layoutHudTip(tip, font, beside, s, width, height, stacked);
        const float before = s, solid = look.opacity;
        s = at.scale;
        look.opacity = 1.f;
        const float k = s;
        const bool sheet = !tip.changes.empty() || !tip.summary.empty();
        if (tip.other) paper(*tip.other, {at.other.x, at.other.y, at.other.w, at.other.h - (sheet ? 6.f * k : 0.f)});
        paper(tip.card, {at.card.x, at.card.y, at.card.w, at.card.h - (sheet ? 6.f * k : 0.f)});
        if (sheet) {
            const HudRect below{at.changes.x, at.changes.y, at.all.w, at.all.y + at.all.h - at.changes.y};
            panel(below, look.panel, 9.f);
            float y = below.y + 4.f * k;
            if (!tip.changes.empty()) {
                text(tip.heading, below.x + 10.f * k, y, 11.5f * k, faded(look.text, .85f));
                y += 19.f * k;
            }
            for (std::size_t i = 0; i < std::min<std::size_t>(tip.changes.size(), 12); ++i, y += 21.f * k) {
                const auto& c = tip.changes[i];
                const Vec4 colour = judged(c.verdict);
                if (c.verdict != 0) area(below.x + 5.f * k, y - .5f * k, below.w - 10.f * k, 19.5f * k, faded(colour, .16f), 5.f * k * look.corners);
                arrow(c.verdict, below.x + 8.f * k, y + 1.f * k, 17.f * k);
                float label = 12.f;
                while (label > 8.f && font.textWidth(c.label, label * k) > 118.f * k) label -= .5f;
                text(c.label, below.x + 29.f * k, y + (1.f + (12.f - label) * .6f) * k, label * k, look.text);
                const float right = below.x + below.w - 10.f * k;
                text(c.by, right - font.textWidth(c.by, 13.f * k), y + .2f * k, 13.f * k, colour);
                if (c.before.empty() && c.after.empty()) continue; // gained or lost as a whole
                // The same scale before and after: the coloured part is what one wins or loses.
                const float bx = below.x + 154.f * k, bw = 116.f * k, by = y + 6.f * k, bh = 8.f * k, less = std::clamp(std::min(c.from, c.to), 0.f, 1.f), more = std::clamp(std::max(c.from, c.to), 0.f, 1.f);
                area(bx - k, by - k, bw + 2.f * k, bh + 2.f * k, look.edge, 3.f * k);
                area(bx, by, bw, bh, faded(look.outline, .55f), 2.f * k);
                if (less > .01f) area(bx, by, bw * less, bh, {.62f, .62f, .62f, 1.f}, 2.f * k);
                if (more - less > .004f) area(bx + bw * less, by, std::max(2.f * k, bw * (more - less)), bh, colour, 1.f * k);
                const std::string both = c.before + "  >  " + c.after;
                text(both, right - 62.f * k - font.textWidth(both, 10.5f * k), y + 2.f * k, 10.5f * k, look.text);
            }
            if (!tip.summary.empty()) {
                const auto& r = at.summary;
                area(r.x + 5.f * k, r.y + 1.f * k, r.w - 10.f * k, 22.f * k, tip.verdict == 0 ? faded(look.edge, .8f) : judged(tip.verdict), 6.f * k * look.corners);
                centred(tip.summary, r.x + r.w * .5f, r.y + 2.f * k, 13.f * k, look.light, 1.1f * k);
            }
            if (!tip.hint.empty()) centred(tip.hint, below.x + below.w * .5f, below.y + below.h - 17.f * k, 9.5f * k, faded(look.text, .75f));
        } else if (!tip.hint.empty()) centred(tip.hint, at.all.x + at.all.w * .5f, at.all.y + at.all.h - 16.f * k, 9.5f * k, faded(look.text, .75f));
        look.opacity = solid;
        s = before;
    }
    void item(const hud::HudInventory::Item& item, const HudRect& r, bool hover, const Vec3& accent) {
        const Vec4 tint = item.button.tint ? Vec4{item.button.tint->x, item.button.tint->y, item.button.tint->z, 1.f} : look.edge;
        const float in = 1.5f * s, round = 5.f * s * look.corners;
        area(r.x + in, r.y + in, r.w - 2.f * in, r.h - 2.f * in, hover ? look.light : item.button.chosen ? Vec4{accent.x, accent.y, accent.z, 1.f} : tint, round);
        area(r.x + in + 2.f * s, r.y + in + 2.f * s, r.w - 2.f * in - 4.f * s, r.h - 2.f * in - 4.f * s, look.panel, std::max(0.f, round - 2.f * s));
        area(r.x + in + 2.f * s, r.y + in + 2.f * s, r.w - 2.f * in - 4.f * s, r.h - 2.f * in - 4.f * s, faded(tint, hover ? .62f : .42f), std::max(0.f, round - 2.f * s));
        const float shown = std::min(std::min(r.w, r.h) - 7.f * s, 76.f * s);
        picture(item.button.picture, r.x + (r.w - shown) * .5f, r.y + (r.h - shown) * .5f, shown, item.button.enabled ? 1.f : .5f);
        if (item.verdict != 0) arrow(item.verdict, r.x + r.w - 18.f * s, r.y + r.h - 18.f * s, 15.f * s);
        if (!item.button.badge.empty()) text(item.button.badge, r.x + 5.f * s, r.y + 2.f * s, 10.f * s, look.light, 1.f * s);
    }
    void inventory(const hud::HudInventory& bag, const hud::GameHudLayout& at, const Vec3& accent, const HudButton* hover, float hoverX, float hoverY, const hud::GameHud& hud, int width, int height, double seconds) {
        area(0.f, 0.f, float(width), float(height), faded(look.outline, .45f), 0.f);
        const float solid = look.opacity;
        look.opacity = 1.f;
        panel(at.inventory, look.panel, 14.f);
        text(bag.title, at.inventory.x + 16.f * s, at.inventory.y + 5.f * s, 20.f * s, look.text);
        const auto& doll = at.inventoryFigure;
        text(bag.slotsTitle, doll.x + 2.f * s, doll.y - 19.f * s, 12.f * s, faded(look.text, .8f));
        area(doll.x, doll.y, doll.w, doll.h, look.edge, 9.f * s * look.corners);
        area(doll.x + 1.5f * s, doll.y + 1.5f * s, doll.w - 3.f * s, doll.h - 3.f * s, look.bubble, 8.f * s * look.corners);
        if (const auto found = large.find(bag.figure); found != large.end()) {
            const float w = float(found->second->width()), h = float(found->second->height()), edge = 3.f * s, room = doll.w - 2.f * edge, tall = doll.h - 2.f * edge;
            const float fill = std::max(room / w, tall / h), u = room / (w * fill), v = tall / (h * fill); // covers the ground, cut evenly
            batch.fillRect({doll.x + edge, doll.y + edge, room, tall}, {1.f, 1.f, 1.f, 1.f}, found->second.get(), {(1.f - u) * .5f, (1.f - v) * .5f, u, v}, 6.f * s * look.corners);
        } else if (slots.count(bag.figure)) picture(bag.figure, doll.x + (doll.w - 210.f * s) * .5f, doll.y + (doll.h - 210.f * s) * .5f, 210.f * s, .28f);
        if (bag.hero && figure) { // the batch pauses for a moment
            batch.end();
            figure({doll.x + 3.f * s, doll.y + 3.f * s, doll.w - 6.f * s, doll.h - 6.f * s}, height, seconds);
            batch.begin(width, height, 1.f);
        }
        for (std::size_t i = 0; i < std::min(bag.slots.size(), at.inventorySlots.size()); ++i) {
            const auto& slot = bag.slots[i];
            const auto& r = at.inventorySlots[i];
            area(r.x - s, r.y - s, r.w + 2.f * s, r.h + 2.f * s, look.edge, 6.f * s * look.corners);
            area(r.x, r.y, r.w, r.h, look.panel, 5.f * s * look.corners);
            area(r.x, r.y, r.w, r.h, faded(look.outline, .16f), 5.f * s * look.corners);
            if (slot.item) { item(*slot.item, r, hover == &slot.item->button, accent); continue; }
            const float size = std::min(r.w, r.h) - 14.f * s;
            picture(slot.picture, r.x + (r.w - size) * .5f, r.y + (r.h - size) * .5f - 4.f * s, size, .22f);
            centred(slot.title, r.x + r.w * .5f, r.y + r.h - 14.f * s, 9.f * s, faded(look.text, .7f));
        }
        const auto& grid = at.inventoryBag;
        text(bag.bagTitle, grid.x + 2.f * s, grid.y - 19.f * s, 12.f * s, faded(look.text, .8f));
        const int columns = std::clamp(bag.columns, 1, 14), rows = std::clamp(bag.rows, 1, 10);
        const float cellSize = grid.w / float(columns);
        area(grid.x - 1.5f * s, grid.y - 1.5f * s, grid.w + 3.f * s, grid.h + 3.f * s, look.edge, 4.f * s * look.corners);
        for (int row = 0; row < rows; ++row)
            for (int column = 0; column < columns; ++column) {
                const float x = grid.x + cellSize * float(column) + .6f * s, y = grid.y + cellSize * float(row) + .6f * s, side = cellSize - 1.2f * s;
                area(x, y, side, side, look.panel, 2.f * s);
                area(x, y, side, side, faded(look.outline, (row + column) % 2 ? .20f : .15f), 2.f * s);
            }
        for (std::size_t i = 0; i < std::min(bag.items.size(), at.inventoryItems.size()); ++i) item(bag.items[i], at.inventoryItems[i], hover == &bag.items[i].button, accent);
        if (!bag.text.empty()) text(bag.text, grid.x + 2.f * s, grid.y + grid.h + 4.f * s, 10.5f * s, faded(look.text, .85f));
        const auto& sums = at.inventoryTotals;
        for (std::size_t i = 0; i < std::min<std::size_t>(bag.totals.size(), 12); ++i) {
            const auto& total = bag.totals[i];
            const float half = sums.w * .5f, x = sums.x + (i % 2 ? half + 6.f * s : 0.f), y = sums.y + 2.f * s + 17.f * s * float(i / 2), end = x + half - 10.f * s;
            picture(total.picture, x, y, 16.f * s);
            text(total.label, x + 19.f * s, y + .5f * s, 11.f * s, look.text);
            text(total.value, end - font.textWidth(total.value, 12.f * s), y, 12.f * s, look.text);
        }
        for (std::size_t i = 0; i < at.inventoryButtons.size(); ++i) wide(bag.buttons[i], at.inventoryButtons[i], hover == &bag.buttons[i] && bag.buttons[i].enabled, accent, 12.5f);
        HudRect beside;
        if (const auto* over = hud::hudItemAt(hud, at, hoverX, hoverY, &beside); over && !over->tip.card.title.empty()) tip(over->tip, beside, width, height);
        look.opacity = solid;
    }
    void map(const hud::HudMap& map, const HudRect& r, double seconds) {
        panel(r, look.panel, 9.f);
        const float in = 5.f * s, x0 = r.x + in, y0 = r.y + in, side = r.w - 2.f * in, line = std::max(1.f, 1.2f * s);
        if (const auto found = large.find("engine.map"); found != large.end()) batch.fillRect({x0, y0, side, side}, {1.f, 1.f, 1.f, 1.f}, found->second.get(), {0.f, 0.f, 1.f, 1.f}, 5.f * s * look.corners);
        else area(x0, y0, side, side, look.bubble, 5.f * s * look.corners);
        const auto spot = [&](const Vec3& world) { const auto p = map.place(world); return fuhgl::math::Vec2{x0 + p.x * side, y0 + p.y * side}; };
        const auto inside = [&](const fuhgl::math::Vec2& p) { return p.x > x0 + line && p.y > y0 + line && p.x < x0 + side - line && p.y < y0 + side - line; };
        const Vec4 way{map.lineColour.x, map.lineColour.y, map.lineColour.z, .8f};
        for (const auto& points : map.lines) { // dotted, always the same distance apart
            float rest = 0.f;
            for (std::size_t i = 1; i < points.size(); ++i) {
                const auto a = spot(points[i - 1]), b = spot(points[i]);
                const float far = std::hypot(b.x - a.x, b.y - a.y), step = 4.2f * s, dot = 1.9f * s;
                for (; rest < far; rest += step) {
                    const fuhgl::math::Vec2 p{a.x + (b.x - a.x) * rest / far, a.y + (b.y - a.y) * rest / far};
                    if (inside(p)) area(p.x - dot * .5f, p.y - dot * .5f, dot, dot, way, dot * .5f);
                }
                rest -= far;
            }
        }
        for (const auto& mark : map.marks) {
            auto p = spot(mark.point);
            const float size = std::clamp(mark.size, 1.f, 30.f) * s, half = size * .5f, edge = half + line;
            const Vec4 colour{mark.colour.x, mark.colour.y, mark.colour.z, 1.f};
            p = {std::clamp(p.x, x0 + edge, x0 + side - edge), std::clamp(p.y, y0 + edge, y0 + side - edge)};
            const float round = mark.shape == hud::HudMap::Shape::Square ? 1.f * s : half;
            if (mark.alert) { // spreads once a second, no flashing
                const float t = float(seconds - std::floor(seconds)), more = std::min({half + t * 9.f * s, p.x - x0, p.y - y0, x0 + side - p.x, y0 + side - p.y});
                if (more > half) batch.strokeCircle(p.x, p.y, more, faded(colour, 1.f - t), 2.f * s);
            }
            if (mark.shape == hud::HudMap::Shape::Arrow) { // forward is -Z, up on the map
                const float nose = half * .8f, nx = p.x - std::sin(mark.yaw) * half * 1.1f, ny = p.y - std::cos(mark.yaw) * half * 1.1f;
                area(nx - nose * .5f - line, ny - nose * .5f - line, nose + 2.f * line, nose + 2.f * line, look.edge, nose);
                area(p.x - half - line, p.y - half - line, size + 2.f * line, size + 2.f * line, look.edge, half + line);
                area(nx - nose * .5f, ny - nose * .5f, nose, nose, colour, nose * .5f);
            } else area(p.x - half - line, p.y - half - line, size + 2.f * line, size + 2.f * line, look.edge, round + line);
            area(p.x - half, p.y - half, size, size, colour, round);
        }
    }
    void card(const HudButton& button, HudRect r, bool hover, const Vec3& accent) {
        if (hover && button.enabled) r.y -= 2.f * s;
        panel(r, buttonFill(button, hover, accent), 7.f);
        const float middle = r.x + r.w * .5f;
        if (button.tint) { // a coloured frame inside the edge, soft ground behind the picture
            const Vec4 tint{button.tint->x, button.tint->y, button.tint->z, 1.f};
            area(r.x + 3.f * s, r.y + 3.f * s, r.w - 6.f * s, (look.compact ? 30.f : 36.f) * s, faded(tint, .45f), 5.f * s * look.corners);
            area(r.x + 5.f * s, r.y + r.h - 5.5f * s, r.w - 10.f * s, 2.5f * s, tint, 1.2f * s);
        }
        // Small cards: the price takes the place of the name, which the tip still tells.
        const float big = look.compact ? 34.f : 40.f, line = look.compact ? button.cost.empty() ? 36.f : 22.5f : 39.5f;
        picture(button.picture, middle - .5f * big * s, r.y + 1.5f * s, big * s, button.enabled ? 1.f : .5f);
        float size = look.compact ? 9.5f : 11.f;
        while (size > (look.compact ? 7.f : 8.f) && font.textWidth(button.title, size) > r.w / s - 8.f) size -= .5f;
        if (!look.compact || button.cost.empty()) centred(button.title, middle, r.y + line * s, size * s, look.text);
        float total = 0.f;
        for (const auto& cost : button.cost) total += (14.f + font.textWidth(numberText(cost.amount), 10.5f) + 2.f) * s;
        float x = middle - total * .5f;
        for (const auto& cost : button.cost) {
            picture(cost.picture, x - .5f * s, r.y + (line + 14.f) * s, 14.f * s);
            text(numberText(cost.amount), x + 14.f * s, r.y + (line + 13.5f) * s, 10.5f * s, cost.enough ? look.text : look.danger);
            x += (16.f + font.textWidth(numberText(cost.amount), 10.5f)) * s;
        }
        if (button.wait > 0.f) {
            const float high = (r.h - 4.f * s) * std::min(1.f, button.wait);
            area(r.x + 2.f * s, r.y + r.h - 2.f * s - high, r.w - 4.f * s, high, faded(look.outline, .5f), 5.f * s * look.corners);
        }
        if (!button.badge.empty()) text(button.badge, r.x + r.w - 6.f * s - font.textWidth(button.badge, 11.f * s), r.y + 23.f * s, 11.f * s, look.light, 1.1f * s);
        key(button.key, r.x + r.w - 4.f * s, r.y + 4.f * s);
    }
};

HudRenderer::HudRenderer() : impl_(std::make_unique<Impl>()) {}
HudRenderer::~HudRenderer() = default;

void HudRenderer::setFigure(std::function<void(const hud::HudRect&, int, double)> draw) { impl_->figure = std::move(draw); }
void HudRenderer::setMapGround(const hud::HudPicture& ground) {
    if (ground.size <= 0 || ground.height != ground.size || ground.rgba.size() != std::size_t(ground.size) * std::size_t(ground.size) * 4) { impl_->large.erase("engine.map"); return; }
    auto texture = std::make_unique<fuhgl::Texture>(fuhgl::Texture::Target::Tex2D);
    texture->bind();
    texture->setImage2D(0, fuhgl::gl::GL_RGBA8, ground.size, ground.size, fuhgl::gl::GL_RGBA, fuhgl::gl::GL_UNSIGNED_BYTE, ground.rgba.data());
    for (const auto filter : {fuhgl::gl::GL_TEXTURE_MIN_FILTER, fuhgl::gl::GL_TEXTURE_MAG_FILTER}) texture->setParameteri(filter, fuhgl::gl::GL_LINEAR);
    for (const auto wrap : {fuhgl::gl::GL_TEXTURE_WRAP_S, fuhgl::gl::GL_TEXTURE_WRAP_T}) texture->setParameteri(wrap, fuhgl::gl::GL_CLAMP_TO_EDGE);
    impl_->large["engine.map"] = std::move(texture);
}
const hud::HudFont& HudRenderer::font() const { return impl_->font; }

bool HudRenderer::create(const std::vector<hud::HudPicture>& wantedPictures, hud::HudFont wanted) {
    auto& im = *impl_;
    auto pictures = wantedPictures; // and the engine's own signs for better, worse and the same
    const auto sign = [&](const char* name, const std::vector<hud::HudPainter::Point>& points, hud::HudPainter::Colour colour) {
        if (std::none_of(pictures.begin(), pictures.end(), [&](const auto& picture) { return picture.name == name; })) pictures.push_back(hud::HudPainter(64, .06f).polygon(points, colour, .02f).picture(name));
    };
    sign("engine.better", {{.5f, .08f}, {.92f, .52f}, {.68f, .52f}, {.68f, .92f}, {.32f, .92f}, {.32f, .52f}, {.08f, .52f}}, {.30f, .78f, .26f});
    sign("engine.worse", {{.5f, .92f}, {.92f, .48f}, {.68f, .48f}, {.68f, .08f}, {.32f, .08f}, {.32f, .48f}, {.08f, .48f}}, {.90f, .24f, .18f});
    sign("engine.same", {{.14f, .40f}, {.86f, .40f}, {.86f, .60f}, {.14f, .60f}}, {.62f, .62f, .62f});
    if (!im.batch.isCreated() && !im.batch.create(6000)) return false;
    im.font = wanted.valid() ? std::move(wanted) : hud::pixelHudFont();
    const auto& font = im.font;
    im.picturesTop = (font.height + cell - 1) / cell * cell;
    const auto small = std::size_t(std::count_if(pictures.begin(), pictures.end(), [](const auto& picture) { return picture.height == 0; }));
    im.sheetHeight = im.picturesTop + int((small + perRow - 1) / perRow) * cell;
    std::vector<unsigned char> rgba(std::size_t(sheetWidth * im.sheetHeight) * 4, 0);
    const auto pixel = [&](int x, int y) { return &rgba[std::size_t(y * sheetWidth + x) * 4]; };
    for (int y = 0; y < im.picturesTop; ++y)
        for (int x = 0; x < sheetWidth; ++x) { auto* p = pixel(x, y); p[0] = p[1] = p[2] = 255; }
    for (int y = 0; y < font.height; ++y)
        for (int x = 0; x < font.width; ++x) pixel(x, y)[3] = font.coverage[std::size_t(y * font.width + x)];
    for (int y = 0; y < 40; ++y)
        for (int x = sheetWidth - 40; x < sheetWidth; ++x) pixel(x, y)[3] = 255;
    im.slots.clear();
    im.large.clear();
    for (const auto& picture : pictures) {
        if (picture.height != 0) {
            if (picture.size <= 0 || picture.height < 0 || picture.size > hud::HudPicture::largest || picture.height > hud::HudPicture::largest ||
                picture.rgba.size() != std::size_t(picture.size) * std::size_t(picture.height) * 4) return false;
            auto texture = std::make_unique<fuhgl::Texture>(fuhgl::Texture::Target::Tex2D);
            texture->bind();
            texture->setImage2D(0, fuhgl::gl::GL_RGBA8, picture.size, picture.height, fuhgl::gl::GL_RGBA, fuhgl::gl::GL_UNSIGNED_BYTE, picture.rgba.data());
            texture->generateMipmap();
            texture->setParameteri(fuhgl::gl::GL_TEXTURE_MIN_FILTER, fuhgl::gl::GL_LINEAR_MIPMAP_LINEAR);
            texture->setParameteri(fuhgl::gl::GL_TEXTURE_MAG_FILTER, fuhgl::gl::GL_LINEAR);
            texture->setParameteri(fuhgl::gl::GL_TEXTURE_WRAP_S, fuhgl::gl::GL_CLAMP_TO_EDGE);
            texture->setParameteri(fuhgl::gl::GL_TEXTURE_WRAP_T, fuhgl::gl::GL_CLAMP_TO_EDGE);
            if (!im.large.emplace(picture.name, std::move(texture)).second) return false;
            im.sizes[picture.name] = {picture.size, picture.height};
            continue;
        }
        if (picture.size <= 0 || picture.size > cell || picture.rgba.size() != std::size_t(picture.size * picture.size) * 4) return false;
        const int slot = int(im.slots.size());
        if (!im.slots.emplace(picture.name, slot).second) return false;
        for (int y = 0; y < cell; ++y) // enlarged to the cell, bilinear
            for (int x = 0; x < cell; ++x) {
                const float fx = std::clamp((float(x) + .5f) * float(picture.size) / float(cell) - .5f, 0.f, float(picture.size - 1));
                const float fy = std::clamp((float(y) + .5f) * float(picture.size) / float(cell) - .5f, 0.f, float(picture.size - 1));
                const int x0 = int(fx), y0 = int(fy), x1 = std::min(x0 + 1, picture.size - 1), y1 = std::min(y0 + 1, picture.size - 1);
                const float tx = fx - float(x0), ty = fy - float(y0);
                auto* to = pixel(slot % perRow * cell + x, im.picturesTop + slot / perRow * cell + y);
                for (int k = 0; k < 4; ++k) {
                    const auto at = [&](int px, int py) { return float(picture.rgba[std::size_t(py * picture.size + px) * 4 + std::size_t(k)]); };
                    to[k] = static_cast<unsigned char>((at(x0, y0) * (1.f - tx) + at(x1, y0) * tx) * (1.f - ty) + (at(x0, y1) * (1.f - tx) + at(x1, y1) * tx) * ty + .5f);
                }
            }
    }
    auto& t = im.sheet;
    t.bind();
    t.setImage2D(0, fuhgl::gl::GL_RGBA8, sheetWidth, im.sheetHeight, fuhgl::gl::GL_RGBA, fuhgl::gl::GL_UNSIGNED_BYTE, rgba.data());
    t.generateMipmap();
    t.setParameteri(fuhgl::gl::GL_TEXTURE_MIN_FILTER, fuhgl::gl::GL_LINEAR_MIPMAP_LINEAR);
    t.setParameteri(fuhgl::gl::GL_TEXTURE_MAG_FILTER, font.smooth ? fuhgl::gl::GL_LINEAR : fuhgl::gl::GL_NEAREST);
    t.setParameteri(fuhgl::gl::GL_TEXTURE_MAX_LEVEL, 2); // smaller ones would mix neighbouring letters
    return true;
}

void HudRenderer::draw(const hud::GameHud& hud, const HudContent& rules, int width, int height, double seconds, float hoverX, float hoverY) {
    auto& im = *impl_;
    if (!im.batch.isCreated() || width <= 0 || height <= 0) return;
    im.look = hud.style;
    const auto at = hud::layoutGameHud(hud, im.font, width, height);
    const float s = im.s = at.scale;
    HudRect under;
    const auto* hover = hud::hudButtonAt(hud, at, hoverX, hoverY, &under);
    im.batch.begin(width, height, 1.f);
    if (hud.board && rules.banner.empty()) {
        im.board(*hud.board, at, hud.accent, hover, width, height);
        im.batch.end();
        return;
    }
    if (hud.inventory && rules.banner.empty()) {
        im.inventory(*hud.inventory, at, hud.accent, hover, hoverX, hoverY, hud, width, height, seconds);
        im.batch.end();
        return;
    }
    // The reticle is drawn below the rest of the HUD, never above an outcome banner.
    if (hud.reticle && at.reticle.w > 0.f && rules.banner.empty())
        im.picture(hud.reticle->picture, at.reticle.x, at.reticle.y, at.reticle.w);
    for (std::size_t i = 0; i < at.stocks.size(); ++i) im.chip(hud.stocks[i], at.stocks[i]);
    for (std::size_t i = 0; i < at.counters.size(); ++i) im.chip(hud.counters[i], at.counters[i]);
    for (std::size_t i = 0; i < at.corner.size(); ++i) im.wide(hud.corner[i], at.corner[i], hover == &hud.corner[i], hud.accent, 12.f, hud::cornerShort(hud, hud.corner[i]));
    for (std::size_t i = 0; i < std::min(hud.meters.size(), at.meters.size()); ++i) {
        const auto& meter = hud.meters[i];
        const auto& r = at.meters[i];
        const bool full = meter.value >= 1.f;
        const float glow = full ? .5f + .5f * float(std::sin(seconds * 7.0)) : 0.f, more = (2.f + 2.f * glow) * s;
        if (full) im.area(r.x - more, r.y - more, r.w + 2.f * more, r.h + 2.f * more, faded(im.look.title, .55f + .4f * glow), 11.f * s);
        im.panel(r, im.look.panel, 9.f);
        im.picture(meter.picture, r.x + 1.f * s, r.y - 1.f * s, 35.f * s);
        im.text(meter.title, r.x + 38.f * s, r.y + .5f * s, 11.f * s, im.look.text);
        const Vec4 colour = meter.tint ? Vec4{meter.tint->x, meter.tint->y, meter.tint->z, 1.f} : im.look.highlight;
        im.bar(r.x + 38.f * s, r.y + 17.f * s, r.w - 46.f * s, 12.f * s, std::clamp(meter.value, 0.f, 1.f), colour);
        im.centred(meter.text, r.x + 38.f * s + (r.w - 46.f * s) * .5f, r.y + 16.6f * s, 8.5f * s, im.look.light, 1.f * s);
        for (std::size_t k = 0; k < std::min(meter.buttons.size(), at.meterButtons[i].size()); ++k)
            im.wide(meter.buttons[k], at.meterButtons[i][k], hover == &meter.buttons[k] && meter.buttons[k].enabled, hud.accent, 12.5f);
    }
    if (hud.clock) {
        const auto& r = at.clock;
        im.panel(r, im.look.panel, 9.f);
        im.picture(hud.clock->picture, r.x + 1.f * s, r.y - 2.f * s, 39.f * s);
        im.text(hud.clock->title, r.x + 41.f * s, r.y + .5f * s, 14.f * s, im.look.text);
        im.text(hud.clock->text, r.x + 41.f * s, r.y + 16.f * s, 11.f * s, im.look.text);
        if (hud.clock->progress >= 0.f) im.bar(r.x + 10.f * s, r.y + r.h - 3.5f * s, r.w - 20.f * s, 6.5f * s, hud.clock->progress, im.look.highlight);
    }
    if (hud.guide) {
        const auto& r = at.guide;
        const auto& guide = *hud.guide;
        im.panel(r, im.look.panel, 9.f);
        im.picture(guide.picture, r.x + 5.f * s, r.y + 5.f * s, 44.f * s);
        im.text(guide.title, r.x + 53.f * s, r.y + 3.f * s, 15.f * s, im.look.text);
        const auto lines = im.font.wrap(guide.text, 12.f * s, r.w - 62.f * s);
        for (std::size_t i = 0; i < std::min<std::size_t>(lines.size(), 4); ++i) im.text(lines[i], r.x + 53.f * s, r.y + (22.f + 15.5f * float(i)) * s, 12.f * s, im.look.text);
        for (int i = 0; i < std::min(guide.steps, 12); ++i) // one little bar per step
            im.bar(r.x + (53.f + float(i) * 24.f) * s, r.y + r.h - 10.f * s, 20.f * s, 5.f * s, i < guide.step ? 1.f : 0.f, im.look.good);
    }
    if (!hud.warning.empty()) { // swells and shrinks a little
        const float size = (16.f + .8f * float(std::sin(seconds * 6.0))) * s, w = im.font.textWidth(hud.warning, size) + 24.f * s;
        const HudRect r{(float(width) - w) * .5f, hud.guide ? at.guide.y + at.guide.h + 6.f * s : 56.f * s, w, size * 1.42f + 6.f * s};
        im.panel(r, im.look.danger, 6.f);
        im.centred(hud.warning, float(width) * .5f, r.y + 2.5f * s, size, im.look.title, 1.3f * s);
    }
    // Tabs behind the panel they belong to; the current one touches it.
    for (std::size_t i = 0; i < at.modes.size(); ++i) {
        auto r = at.modes[i];
        if (hud.modes[i].chosen) { r.y -= 3.f * s; r.h += 3.f * s; }
        im.wide(hud.modes[i], r, hover == &hud.modes[i] && !hud.modes[i].chosen, hud.accent, 12.5f);
    }
    if (hud.info) {
        const auto& r = at.info;
        const auto& info = *hud.info;
        im.panel(r, im.look.panel, 8.f);
        const float face = im.look.compact ? 42.f : 57.f; // portrait
        im.area(r.x + 6.f * s, r.y + .5f * (r.h - face * s), face * s, face * s, im.look.edge, 8.f * s);
        im.area(r.x + 7.2f * s, r.y + .5f * (r.h - (face - 2.4f) * s), (face - 2.4f) * s, (face - 2.4f) * s, {hud.accent.x, hud.accent.y, hud.accent.z, 1.f}, 7.f * s);
        im.picture(info.picture, r.x + 7.5f * s, r.y + .5f * (r.h - (face - 3.f) * s), (face - 3.f) * s);
        const float x = r.x + (face + 12.f) * s, room = r.w - (face + 19.f) * s;
        float title = 13.5f;
        while (title > 9.f && im.font.textWidth(info.title, title * s) > room) title -= .5f;
        im.text(info.title, x, r.y + 3.f * s, title * s, im.look.text);
        const std::size_t most = im.look.compact ? info.bar >= 0.f ? 1 : 2 : info.bar >= 0.f ? 2 : 4;
        auto lines = im.font.wrap(info.text, 10.f * s, room);
        if (lines.size() > most) { lines.resize(most); lines.back() += "…"; }
        for (std::size_t i = 0; i < lines.size(); ++i) im.text(lines[i], x, r.y + ((im.look.compact ? 18.5f : 21.f) + 11.8f * float(i)) * s, 10.f * s, im.look.text);
        if (info.bar >= 0.f) {
            im.bar(x, r.y + r.h - 21.f * s, room, 13.5f * s, info.bar, info.bar > .5f ? im.look.good : info.bar > .25f ? im.look.highlight : im.look.danger);
            if (info.progress >= 0.f) im.bar(x, r.y + r.h - 6.8f * s, room, 4.2f * s, info.progress, im.look.highlight);
            im.centred(info.barText, x + room * .5f, r.y + r.h - 21.f * s, 9.5f * s, im.look.light, 1.f * s);
        }
    }
    if (hud.map) im.map(*hud.map, at.map, seconds);
    if (!hud.details.empty()) {
        im.panel(at.details, im.look.panel, 7.f);
        for (std::size_t i = 0; i < std::min<std::size_t>(hud.details.size(), 8); ++i)
            im.text(hud.details[i], at.details.x + 9.f * s, at.details.y + (3.f + 13.5f * float(i)) * s, 10.5f * s, im.look.text);
    }
    if (hud.dialog) {
        const auto& r = at.dialog;
        const auto& dialog = *hud.dialog;
        im.panel(r, im.look.panel, 9.f);
        float x = r.x + 14.f * s, y = r.y + 4.f * s;
        if (!dialog.picture.empty()) {
            im.area(r.x + 8.f * s, r.y + 8.f * s, 70.f * s, 70.f * s, im.look.edge, 8.f * s);
            im.picture(dialog.picture, r.x + 10.f * s, r.y + 10.f * s, 66.f * s);
            x = r.x + 86.f * s;
        }
        if (!dialog.title.empty()) { im.text(dialog.title, x, y, 15.f * s, im.look.text); y += 21.f * s; }
        auto lines = im.font.wrap(dialog.text, 14.f * s, r.x + r.w - 14.f * s - x);
        if (lines.size() > 6) { lines.resize(6); lines.back() += "…"; }
        for (std::size_t i = 0; i < lines.size(); ++i) im.text(lines[i], x, y + 18.f * float(i) * s, 14.f * s, im.look.text);
        for (std::size_t i = 0; i < std::min(dialog.options.size(), at.dialogOptions.size()); ++i)
            im.wide(dialog.options[i], at.dialogOptions[i], hover == &dialog.options[i] && dialog.options[i].enabled, hud.accent, 13.f);
        for (int i = 0; i < std::min(dialog.steps, 12); ++i)
            im.bar(x + float(i) * 24.f * s, r.y + r.h - 12.f * s, 20.f * s, 5.f * s, i < dialog.step ? 1.f : 0.f, im.look.good);
    }
    for (std::size_t i = 0; i < at.actions.size(); ++i) im.card(hud.actions[i], at.actions[i], hover == &hud.actions[i], hud.accent);

    // Speech bubbles, newest lowest. Each stays for some seconds after it first appeared.
    std::vector<std::string> now = hud.notes;
    now.insert(now.end(), rules.messages.begin(), rules.messages.end());
    for (auto old = im.notes.begin(); old != im.notes.end();) old = std::find(now.begin(), now.end(), old->first) == now.end() ? im.notes.erase(old) : std::next(old);
    float bottom = at.notesBottom;
    const float letters = now.size() > 2 ? 10.5f : 13.f; // many at once: credits, a story
    for (auto note = now.rbegin(); note != now.rend(); ++note) {
        const double age = seconds - im.notes.emplace(*note, seconds).first->second;
        if (note->empty() || age > noteSeconds) continue;
        const float alpha = float(std::clamp((noteSeconds - age) / .6, 0., 1.)), size = letters * s, w = im.font.textWidth(*note, size) + 20.f * s, h = letters * 1.42f * s + 4.5f * s;
        const HudRect r{at.notesMiddle - w * .5f, bottom - h, w, h};
        im.panel(r, im.look.bubble, 10.f, alpha);
        im.text(*note, r.x + 10.f * s, r.y + 1.2f * s, size, faded(im.look.text, alpha));
        bottom -= h + 4.f * s;
    }
    for (std::size_t i = 0; i < hud.corner.size(); ++i) // what a short button is called
        if (hover == &hud.corner[i] && hud::cornerShort(hud, hud.corner[i]) && !hover->tip) {
            const float w = im.font.textWidth(hover->title, 12.f * s) + 18.f * s;
            const HudRect r{std::min(under.x, float(width) - w - 9.f * s), under.y + under.h + 4.f * s, w, 23.f * s};
            im.panel(r, im.look.bubble, 8.f);
            im.text(hover->title, r.x + 9.f * s, r.y + 2.f * s, 12.f * s, im.look.text);
        }
    if (hover && hover->tip && rules.banner.empty()) im.tip(*hover->tip, under, width, height, true);
    if (!rules.banner.empty()) {
        float size = 46.f * s;
        while (size > 14.f * s && im.font.textWidth(rules.banner, size) > float(width) * .8f) size *= .95f;
        const float w = std::max(im.font.textWidth(rules.banner, size), im.font.textWidth(rules.hint, 17.f * s)) + 60.f * s, h = size * 1.42f + 56.f * s;
        const HudRect r{(float(width) - w) * .5f, (float(height) - h) * .42f, w, h};
        im.panel(r, rules.won ? im.look.good : im.look.danger, 18.f);
        im.centred(rules.banner, float(width) * .5f, r.y + 12.f * s, size, im.look.title, 3.f * s);
        im.centred(rules.hint, float(width) * .5f, r.y + h - 40.f * s, 17.f * s, im.look.light, 1.4f * s);
    }
    im.batch.end();
}

void HudRenderer::drawNumbers(const std::vector<HudNumber>& numbers, const hud::HudStyle& style, int width, int height) {
    auto& im = *impl_;
    if (numbers.empty() || !im.batch.isCreated() || width <= 0 || height <= 0) return;
    im.look = style;
    const float s = std::max(.5f, std::min(float(width) / 1100.f, float(height) / 620.f)) * std::clamp(style.size, .5f, 2.f);
    im.batch.begin(width, height, 1.f);
    for (const auto& n : numbers) {
        const float pop = n.age < .12f ? .6f + 6.f * n.age : 1.32f - .32f * std::min(1.f, (n.age - .12f) / .12f); // jumps up, settles
        const float size = 15.f * s * pop * n.size, alpha = std::clamp((1.f - n.age) / .35f, 0.f, 1.f);
        const Vec4 colour = faded(n.own ? style.hitOwn : style.hitOthers, alpha);
        im.centred(n.text, n.x * float(width) + n.shift * 9.f * s, n.y * float(height) - size * 1.2f - 18.f * s * std::sqrt(n.age), size, colour, 1.2f * s * std::min(1.4f, n.size));
    }
    im.batch.end();
}

void HudRenderer::drawPointer(float x, float y, int width, int height) {
    auto& im = *impl_;
    if (!im.batch.isCreated() || width <= 0 || height <= 0) return;
    const float s = std::max(.5f, std::min(float(width) / 960.f, float(height) / 540.f));
    im.batch.begin(width, height, 1.f);
    const auto ring = [&](float r, const Vec4& colour) { im.area(x - r * s, y - r * s, 2.f * r * s, 2.f * r * s, colour, r * s); };
    ring(8.f, {.08f, .07f, .10f, .85f});
    ring(6.f, {1.f, .93f, .62f, .95f});
    ring(2.f, {.08f, .07f, .10f, .9f});
    im.batch.end();
}

void HudRenderer::drawMenu(const PlayMenu& menu, const hud::HudStyle& style, int width, int height) {
    auto& im = *impl_;
    if (!menu.open() || !im.batch.isCreated() || width <= 0 || height <= 0) return;
    const float s = im.s = std::max(.5f, std::min(float(width) / 960.f, float(height) / 540.f)), middle = float(width) * .5f;
    im.look = style;
    const bool title = menu.screen() == MenuScreen::Title;
    im.batch.begin(width, height, 1.f);
    im.area(0.f, 0.f, float(width), float(height), {.05f, .05f, .10f, title ? .55f : .45f}, 0.f);
    const auto rects = menuItemRects(menu, width, height, std::max(1.f, float(height) / 540.f));
    float size = (title && !menu.onOptions() ? 64.f : 46.f) * s;
    while (size > 16.f * s && im.font.textWidth(menu.title(), size) > float(width) - 60.f * s) size *= .95f;
    const float top = rects.empty() ? float(height) * .4f : rects.front().y;
    im.centred(menu.title(), middle, std::max(8.f * s, top - size * 1.42f - 22.f * s), size, im.look.title, 4.f * s);
    for (std::size_t i = 0; i < rects.size(); ++i) {
        const auto& item = menu.items()[i];
        const bool chosen = int(i) == menu.selected();
        im.panel(rects[i], !item.enabled ? im.look.disabled : chosen ? im.look.highlight : im.look.panel, 11.f);
        float letters = 24.f * s; // shrinks until it fits its item
        while (letters > 10.f * s && im.font.textWidth(item.label, letters) > rects[i].w - 14.f * s) letters *= .95f;
        im.centred(item.label, rects[i].x + rects[i].w * .5f, rects[i].y + (rects[i].h - letters * 1.42f) * .5f - 1.f * s, letters, item.enabled ? im.look.text : im.look.disabledText);
    }
    float y = rects.empty() ? top : rects.back().y + rects.back().h + 14.f * s;
    if (const auto notice = menu.notice().empty() ? menu.help() : menu.notice(); !notice.empty()) im.centred(notice, middle, y, 16.f * s, im.look.light, 1.6f * s);
    std::vector<std::string> lines{menu.assigning() >= 0 ? text("engine.hint.waiting") : menu.onControlsPage() ? text("engine.hint.controls") : menu.onGraphicsPage() || menu.onComfortPage() ? text("engine.hint.switches") : menu.onOptions() ? text("engine.hint.page") : title ? text("engine.hint.title") : text("engine.hint.pause")};
    if (title) for (auto& credit : menu.credits()) lines.push_back(std::move(credit));
    y = float(height) - 8.f * s - 15.5f * s * float(lines.size());
    for (const auto& line : lines) { im.centred(line, middle, y, 10.5f * s, im.look.light, 1.f * s); y += 15.5f * s; }
    im.batch.end();
}

void HudRenderer::newLevel() { impl_->notes.clear(); impl_->scene.clear(), impl_->sceneSizes.clear(); }

bool HudRenderer::setScenePicture(const std::string& id, int width, int height, const unsigned char* rgba, bool still) {
    auto& im = *impl_;
    if (!im.batch.isCreated() || width <= 0 || height <= 0 || width > hud::HudPicture::largest || height > hud::HudPicture::largest || !rgba) return false;
    auto& texture = im.scene[id];
    if (!texture) texture = std::make_unique<fuhgl::Texture>(fuhgl::Texture::Target::Tex2D);
    texture->bind();
    texture->setImage2D(0, fuhgl::gl::GL_RGBA8, width, height, fuhgl::gl::GL_RGBA, fuhgl::gl::GL_UNSIGNED_BYTE, rgba);
    if (still) texture->generateMipmap();
    texture->setParameteri(fuhgl::gl::GL_TEXTURE_MIN_FILTER, still ? fuhgl::gl::GL_LINEAR_MIPMAP_LINEAR : fuhgl::gl::GL_LINEAR);
    texture->setParameteri(fuhgl::gl::GL_TEXTURE_MAG_FILTER, fuhgl::gl::GL_LINEAR);
    texture->setParameteri(fuhgl::gl::GL_TEXTURE_WRAP_S, fuhgl::gl::GL_CLAMP_TO_EDGE);
    texture->setParameteri(fuhgl::gl::GL_TEXTURE_WRAP_T, fuhgl::gl::GL_CLAMP_TO_EDGE);
    im.sceneSizes[id] = {width, height};
    return true;
}
void HudRenderer::dropScenePicture(const std::string& id) { impl_->scene.erase(id), impl_->sceneSizes.erase(id); }

std::vector<hud::HudRect> HudRenderer::cinematicOptionRects(std::size_t count, float textSize, int width, int height) {
    const float s = std::max(.5f, std::min(float(width) / 960.f, float(height) / 540.f)) * std::clamp(textSize, .8f, 1.6f);
    const float wide = std::min(float(width) - 40.f * s, 520.f * s), tall = 32.f * s, gap = 7.f * s;
    std::vector<hud::HudRect> out;
    float y = std::max(8.f * s, float(height) * .74f - (float(count) * (tall + gap) - gap)); // between faces and subtitles
    for (std::size_t i = 0; i < count; ++i, y += tall + gap) out.push_back({(float(width) - wide) * .5f, y, wide, tall});
    return out;
}

void HudRenderer::drawCinematic(const CinematicFrame& frame, const std::string& hint, const hud::HudStyle& style, int width, int height) {
    auto& im = *impl_;
    if (!im.batch.isCreated() || width <= 0 || height <= 0) return;
    const float s = im.s = std::max(.5f, std::min(float(width) / 960.f, float(height) / 540.f)) * std::clamp(style.size, .8f, 1.6f), w = float(width), h = float(height);
    im.look = style;
    im.look.opacity = 1.f;
    im.batch.begin(width, height, 1.f);
    for (const auto& picture : frame.pictures) {
        const auto found = im.scene.find(picture.id);
        if (found == im.scene.end()) continue; // still on its way, or broken
        const auto size = im.sceneSizes.at(picture.id);
        const float own = float(size.first) / float(size.second);
        float tall = picture.size * h;
        if (picture.fit != project::CinematicFit::Free) tall *= (own > w / h) == (picture.fit == project::CinematicFit::Contain) ? w / (own * h) : 1.f;
        im.batch.fillRect({picture.x * w - tall * own * .5f, picture.y * h - tall * .5f, tall * own, tall}, {1.f, 1.f, 1.f, picture.opacity}, found->second.get(), {0.f, 0.f, 1.f, 1.f});
    }
    const float bar = std::clamp(frame.bars, 0.f, .25f) * h, side = std::max(24.f * s, (w - h * 16.f / 9.f) * .5f); // words stay within 16:9 on wide screens
    if (bar > 0.f) for (const float y : {0.f, h - bar}) im.area(0.f, y, w, bar, {0.f, 0.f, 0.f, 1.f}, 0.f);
    if (frame.cover[3] > 0.f) im.area(0.f, 0.f, w, h, {frame.cover[0], frame.cover[1], frame.cover[2], std::min(1.f, frame.cover[3])}, 0.f);
    if (frame.title) {
        const auto& title = *frame.title;
        float size = 52.f * s;
        while (size > 18.f * s && im.font.textWidth(title.text, size) > w - 2.f * side) size *= .95f;
        im.centred(title.text, w * .5f, h * .44f - size * .5f, size, faded(im.look.title, title.opacity), 3.f * s);
        if (!title.speaker.empty()) im.centred(title.speaker, w * .5f, h * .44f + size * .75f, 18.f * s, faded(im.look.light, title.opacity), 1.5f * s);
    }
    if (frame.subtitle) {
        const auto& words = *frame.subtitle;
        const float size = 17.f * s, row = 24.f * s;
        auto lines = im.font.wrap(words.text, size, std::min(w - 2.f * side, 620.f * s));
        if (lines.size() > 4) lines.resize(4);
        const bool named = !words.speaker.empty();
        float wide = named ? im.font.textWidth(words.speaker, 14.f * s) : 0.f;
        for (const auto& line : lines) wide = std::max(wide, im.font.textWidth(line, size));
        const float tall = row * float(lines.size()) + (named ? 20.f * s : 0.f), top = h - std::max(bar + 10.f * s, 26.f * s) - tall;
        im.area(w * .5f - wide * .5f - 14.f * s, top - 8.f * s, wide + 28.f * s, tall + 14.f * s, {0.f, 0.f, 0.f, .62f * words.opacity}, 8.f * s); // readable on every picture
        float y = top;
        if (named) { im.centred(words.speaker, w * .5f, y, 14.f * s, faded(im.look.title, words.opacity), 0.f); y += 20.f * s; }
        for (const auto& line : lines) { im.centred(line, w * .5f, y, size, faded({1.f, 1.f, 1.f, 1.f}, words.opacity), 0.f); y += row; }
    }
    const auto options = cinematicOptionRects(frame.options.size(), style.size, width, height);
    for (std::size_t i = 0; i < options.size(); ++i) {
        const auto& r = options[i];
        im.panel(r, int(i) == frame.option ? im.look.highlight : im.look.panel, 9.f);
        const auto line = std::to_string(i + 1) + "  " + frame.options[i];
        float size = 17.f * s;
        while (size > 9.f * s && im.font.textWidth(line, size) > r.w - 20.f * s) size *= .95f;
        im.centred(line, r.x + r.w * .5f, r.y + (r.h - size * 1.42f) * .5f, size, im.look.text);
    }
    if (!hint.empty()) {
        const float size = 13.f * s, wide = im.font.textWidth(hint, size);
        im.area(w - side - wide - 20.f * s, std::max(bar, 14.f * s) + 8.f * s, wide + 20.f * s, 24.f * s, {0.f, 0.f, 0.f, .62f}, 7.f * s);
        im.text(hint, w - side - wide - 10.f * s, std::max(bar, 14.f * s) + 12.f * s, size, {1.f, 1.f, 1.f, 1.f});
    }
    im.batch.end();
}

void HudRenderer::drawLoading(const hud::HudLoading& view, float share, const std::string& step, int width, int height) {
    auto& im = *impl_;
    if (!im.batch.isCreated() || width <= 0 || height <= 0) return;
    const float s = im.s = std::max(.5f, std::min(float(width) / 960.f, float(height) / 540.f)), w = float(width), h = float(height), middle = w * .5f;
    im.look = view.style;
    im.look.opacity = 1.f;
    im.batch.begin(width, height, 1.f);
    im.area(0.f, 0.f, w, h, im.look.outline, 0.f);
    if (!im.large.empty()) { // fills the window; what is too long is cut on both sides
        const auto& picture = *im.large.begin();
        const auto size = im.sizes.at(picture.first);
        const float screen = w / h, own = float(size.first) / float(size.second);
        const float u = own > screen ? screen / own : 1.f, v = own > screen ? 1.f : own / screen;
        im.batch.fillRect({0.f, 0.f, w, h}, {1.f, 1.f, 1.f, 1.f}, picture.second.get(), {(1.f - u) * .5f, (1.f - v) * .5f, u, v});
    }
    const float long_ = std::min(w - 60.f * s, 560.f * s), barHeight = 20.f * s;
    const auto hint = im.font.wrap(view.hint, 14.f * s, long_);
    const float top = h - 74.f * s - 20.f * s * float(std::min<std::size_t>(hint.size(), 3));
    for (int i = 0; i < 12; ++i) im.area(0.f, top - 120.f * s + 10.f * s * float(i), w, h, faded(im.look.outline, .075f), 0.f); // darker towards the bottom, under the writing
    float size = 46.f * s;
    while (size > 16.f * s && im.font.textWidth(view.title, size) > w - 60.f * s) size *= .95f;
    im.centred(view.title, middle, top - 22.f * s - (view.subtitle.empty() ? 0.f : 24.f * s) - size * 1.2f, size, im.look.title, 3.f * s);
    if (!view.subtitle.empty()) im.centred(view.subtitle, middle, top - 36.f * s, 17.f * s, im.look.light, 1.5f * s);
    im.area(middle - long_ * .5f - 1.5f * s, top - 1.5f * s, long_ + 3.f * s, barHeight + 3.f * s, faded(im.look.light, .7f), barHeight * .5f + 1.5f * s); // to be seen on any picture
    im.bar(middle - long_ * .5f, top, long_, barHeight, share, im.look.highlight);
    im.centred(std::to_string(int(std::clamp(share, 0.f, 1.f) * 100.f)) + " %", middle, top + 2.f * s, 12.f * s, im.look.light, 1.2f * s);
    if (!step.empty()) im.centred(step + " …", middle, top + barHeight + 5.f * s, 12.f * s, faded(im.look.light, .85f), 1.f * s);
    float y = top + barHeight + 28.f * s;
    for (std::size_t i = 0; i < std::min<std::size_t>(hint.size(), 3); ++i, y += 20.f * s) im.centred(hint[i], middle, y, 14.f * s, im.look.light, 1.2f * s);
    im.batch.end();
}

} // namespace fuhgame::runtime

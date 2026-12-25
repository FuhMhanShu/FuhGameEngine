#include <fuhgame/runtime/game_hud.hpp>
#include "comic_font_data.hpp"

#include <fuhgl/gl/texture.hpp>
#include <fuhgl/gl/types.hpp>
#include <fuhglgraphics/ui/batch2d.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {
namespace ui = fuhglgraphics::ui;
using fuhgl::math::Vec3;
using fuhgl::math::Vec4;

namespace comic { std::vector<unsigned> decode(const std::string& text); } // game_hud.cpp

namespace {
constexpr int cell = 128, perRow = 8, sheetWidth = cell * perRow; // one texture for letters, pictures and plain areas
const Vec4 ink{0.11f, 0.08f, 0.09f, 1.f}, paper{0.99f, 0.94f, 0.82f, 1.f}, sun{1.f, 0.80f, 0.24f, 1.f}, red{0.86f, 0.18f, 0.13f, 1.f}, green{0.36f, 0.70f, 0.25f, 1.f},
    white{1.f, 1.f, 1.f, 1.f};
constexpr double noteSeconds = 6.0;

std::vector<unsigned char> fontCoverage() {
    std::vector<unsigned char> out;
    unsigned buffer = 0;
    int bits = 0;
    const auto value = [](char c) { return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1; };
    for (const char* line : comic::coverage)
        for (; *line; ++line) {
            const int v = value(*line);
            if (v < 0) continue;
            buffer = buffer << 6 | unsigned(v);
            if ((bits += 6) < 8) continue;
            bits -= 8;
            const unsigned byte = buffer >> bits & 255u;
            out.push_back(static_cast<unsigned char>((byte >> 4) * 17));
            out.push_back(static_cast<unsigned char>((byte & 15u) * 17));
        }
    out.resize(std::size_t(comic::atlasWidth * comic::atlasHeight), 0);
    return out;
}
std::string numberText(double value) { return std::to_string(static_cast<long long>(std::llround(value))); }
} // namespace

struct ComicHud::Impl {
    ui::Batch2D batch;
    fuhgl::Texture sheet{fuhgl::Texture::Target::Tex2D};
    std::map<std::string, int> slots;
    std::map<std::string, double> notes; ///< first seen
    int sheetHeight = 0, picturesTop = 0;
    float s = 1.f;

    ui::Rect uv(float x, float y, float w, float h) const { return {x / float(sheetWidth), y / float(sheetHeight), w / float(sheetWidth), h / float(sheetHeight)}; }
    void area(float x, float y, float w, float h, const Vec4& colour, float round) {
        batch.fillRect({x, y, w, h}, colour, &sheet, uv(float(sheetWidth) - 20.f, 20.f, 1.f, 1.f), round); // a white spot of the sheet: all in one draw call
    }
    void picture(const std::string& name, float x, float y, float size, float alpha = 1.f) {
        const auto found = slots.find(name);
        if (found == slots.end()) return;
        const float px = float(found->second % perRow * cell), py = float(picturesTop + found->second / perRow * cell);
        batch.fillRect({x, y, size, size}, {1.f, 1.f, 1.f, alpha}, &sheet, uv(px, py, float(cell), float(cell)));
    }
    void letters(const std::string& text, float x, float y, float size, const Vec4& colour) {
        const float k = size / float(comic::em);
        for (const unsigned code : comic::decode(text)) {
            const auto* g = std::find_if(std::begin(comic::glyphs), std::end(comic::glyphs), [&](const comic::Glyph& one) { return one.code == code; });
            if (g->w > 0)
                batch.fillRect({x + float(g->left - 1) * k, y + float(g->top - 1) * k, float(g->w + 2) * k, float(g->h + 2) * k}, colour, &sheet,
                               uv(float(g->x - 1), float(g->y - 1), float(g->w + 2), float(g->h + 2)));
            x += float(g->advance) / 16.f * k;
        }
    }
    /// `y` is the top of the line; `edge` > 0 draws an ink outline of that many pixels.
    void text(const std::string& text, float x, float y, float size, const Vec4& colour, float edge = 0.f) {
        if (edge > 0.f)
            for (int i = 0; i < 8; ++i) letters(text, x + edge * std::cos(float(i) * .7853982f), y + edge * std::sin(float(i) * .7853982f), size, {ink.x, ink.y, ink.z, colour.w});
        letters(text, x, y, size, colour);
    }
    void centred(const std::string& value, float middle, float y, float size, const Vec4& colour, float edge = 0.f) { text(value, middle - comicTextWidth(value, size) * .5f, y, size, colour, edge); }
    /// Paper with a thick ink edge, a hard shadow, a light upper edge and printed dots.
    void panel(const HudRect& r, const Vec4& fill, float round = 9.f, float alpha = 1.f) {
        const float edge = 2.6f * s, corner = round * s;
        area(r.x + 1.f * s, r.y + 3.5f * s, r.w + 2.f * s, r.h + 1.5f * s, {0.f, 0.f, 0.f, .35f * alpha}, corner);
        area(r.x, r.y, r.w, r.h, {ink.x, ink.y, ink.z, alpha}, corner);
        area(r.x + edge, r.y + edge, r.w - 2.f * edge, r.h - 2.f * edge, {fill.x * .84f, fill.y * .82f, fill.z * .80f, alpha}, std::max(0.f, corner - edge));
        area(r.x + edge, r.y + edge, r.w - 2.f * edge, r.h - 2.f * edge - 3.f * s, {fill.x, fill.y, fill.z, alpha}, std::max(0.f, corner - edge));
        const float step = 5.5f * s; // dots thin out towards the top left
        for (int row = 0; row < 4; ++row)
            for (int k = 0; k < 7 - row; ++k) {
                const float size = (2.6f - .55f * float(row)) * s, x = r.x + r.w - 9.f * s - float(k) * step - (row % 2 ? step * .5f : 0.f), y = r.y + r.h - 10.f * s - float(row) * step * .87f;
                if (x < r.x + 8.f * s || y < r.y + 6.f * s) continue;
                area(x - size * .5f, y - size * .5f, size, size, {fill.x * .74f, fill.y * .70f, fill.z * .66f, .55f * alpha}, size * .5f);
            }
    }
    void bar(float x, float y, float w, float h, float share, const Vec4& colour) {
        const float edge = 2.f * s;
        area(x, y, w, h, ink, h * .5f);
        area(x + edge, y + edge, w - 2.f * edge, h - 2.f * edge, {.36f, .29f, .27f, 1.f}, h * .5f - edge);
        const float full = (w - 2.f * edge) * std::clamp(share, 0.f, 1.f);
        if (full > h - 2.f * edge) {
            area(x + edge, y + edge, full, h - 2.f * edge, colour, h * .5f - edge);
            area(x + edge + 3.f * s, y + edge + 1.5f * s, std::max(0.f, full - 6.f * s), std::max(1.f, (h - 2.f * edge) * .25f), {1.f, 1.f, 1.f, .45f}, 1.5f * s);
        }
    }
    void key(const std::string& letter, float right, float y) {
        if (letter.empty()) return;
        const float w = std::max(17.f, comicTextWidth(letter, 11.f) + 9.f) * s, x = right - w;
        area(x, y, w, 17.f * s, ink, 5.f * s);
        area(x + 1.5f * s, y + 1.5f * s, w - 3.f * s, 13.f * s, white, 3.5f * s);
        centred(letter, x + w * .5f, y + 1.2f * s, 11.f * s, ink);
    }
    Vec4 buttonFill(const HudButton& button, bool hover, const Vec3& accent) const {
        Vec4 fill = button.chosen ? Vec4{accent.x, accent.y, accent.z, 1.f} : paper;
        if (!button.enabled) return {.72f, .69f, .64f, 1.f};
        if (hover) fill = {std::min(1.f, fill.x * .5f + sun.x * .5f + .05f), std::min(1.f, fill.y * .5f + sun.y * .5f + .05f), fill.z * .5f + sun.z * .5f, 1.f};
        return fill;
    }
    void chip(const HudStock& stock, const HudRect& r) {
        panel(r, paper, 13.f);
        picture(stock.picture(), r.x - 4.f * s, r.y - 6.f * s, 50.f * s);
        text(numberText(stock.amount) + stock.suffix, r.x + 46.f * s, r.y + 4.5f * s, 20.f * s, ink);
    }
    void wide(const HudButton& button, const HudRect& r, bool hover, const Vec3& accent, float size) { // picture, title and key in one row
        panel(r, buttonFill(button, hover, accent), 10.f);
        picture(button.picture, r.x + 3.f * s, r.y + (r.h - 34.f * s) * .5f - 1.f * s, 34.f * s, button.enabled ? 1.f : .5f);
        text(button.title, r.x + 38.f * s, r.y + (r.h - size * 1.42f * s) * .5f - 1.f * s, size * s, ink);
        key(button.key, r.x + r.w - 7.f * s, r.y + (r.h - 17.f * s) * .5f - 1.f * s);
    }
    void card(const HudButton& button, HudRect r, bool hover, const Vec3& accent) {
        if (hover && button.enabled) r.y -= 3.f * s;
        panel(r, buttonFill(button, hover, accent), 10.f);
        const float middle = r.x + r.w * .5f;
        picture(button.picture, middle - 27.f * s, r.y + 2.f * s, 54.f * s, button.enabled ? 1.f : .5f);
        float size = 13.f;
        while (size > 9.f && comicTextWidth(button.title, size) > r.w / s - 10.f) size -= .5f;
        centred(button.title, middle, r.y + 54.f * s, size * s, ink);
        float total = 0.f;
        for (const auto& cost : button.cost) total += (18.f + comicTextWidth(numberText(cost.amount), 13.f) + 3.f) * s;
        float x = middle - total * .5f;
        for (const auto& cost : button.cost) {
            picture(cost.picture, x - 1.f * s, r.y + 72.f * s, 19.f * s);
            text(numberText(cost.amount), x + 18.f * s, r.y + 72.f * s, 13.f * s, cost.enough ? ink : red);
            x += (21.f + comicTextWidth(numberText(cost.amount), 13.f)) * s;
        }
        if (!button.badge.empty()) text(button.badge, r.x + r.w - 8.f * s - comicTextWidth(button.badge, 15.f * s), r.y + 31.f * s, 15.f * s, white, 1.6f * s);
        key(button.key, r.x + r.w - 6.f * s, r.y + 6.f * s);
    }
};

ComicHud::ComicHud() : impl_(std::make_unique<Impl>()) {}
ComicHud::~ComicHud() = default;

bool ComicHud::create(const std::vector<HudPicture>& pictures) {
    auto& im = *impl_;
    if (!im.batch.isCreated() && !im.batch.create(6000)) return false;
    im.picturesTop = (comic::atlasHeight + cell - 1) / cell * cell;
    im.sheetHeight = im.picturesTop + int((pictures.size() + perRow - 1) / perRow) * cell;
    std::vector<unsigned char> rgba(std::size_t(sheetWidth * im.sheetHeight) * 4, 0);
    const auto pixel = [&](int x, int y) { return &rgba[std::size_t(y * sheetWidth + x) * 4]; };
    for (int y = 0; y < im.picturesTop; ++y)
        for (int x = 0; x < sheetWidth; ++x) { auto* p = pixel(x, y); p[0] = p[1] = p[2] = 255; }
    const auto coverage = fontCoverage();
    for (int y = 0; y < comic::atlasHeight; ++y)
        for (int x = 0; x < comic::atlasWidth; ++x) pixel(x, y)[3] = coverage[std::size_t(y * comic::atlasWidth + x)];
    for (int y = 0; y < 40; ++y)
        for (int x = sheetWidth - 40; x < sheetWidth; ++x) pixel(x, y)[3] = 255;
    im.slots.clear();
    for (const auto& picture : pictures) {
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
    t.setParameteri(fuhgl::gl::GL_TEXTURE_MAG_FILTER, fuhgl::gl::GL_LINEAR);
    t.setParameteri(fuhgl::gl::GL_TEXTURE_MAX_LEVEL, 2); // smaller ones would mix neighbouring letters
    return true;
}

void ComicHud::draw(const GameHud& hud, const HudContent& rules, int width, int height, double seconds, float hoverX, float hoverY) {
    auto& im = *impl_;
    if (!im.batch.isCreated() || width <= 0 || height <= 0) return;
    const auto at = layoutGameHud(hud, width, height);
    const float s = im.s = at.scale;
    const auto* hover = hudButtonAt(hud, at, hoverX, hoverY);
    im.batch.begin(width, height, 1.f);
    for (std::size_t i = 0; i < at.stocks.size(); ++i) im.chip(hud.stocks[i], at.stocks[i]);
    for (std::size_t i = 0; i < at.counters.size(); ++i) im.chip(hud.counters[i], at.counters[i]);
    for (std::size_t i = 0; i < at.corner.size(); ++i) im.wide(hud.corner[i], at.corner[i], hover == &hud.corner[i], hud.accent, 15.f);
    if (hud.clock) {
        const auto& r = at.clock;
        im.panel(r, paper, 13.f);
        im.picture(hud.clock->picture, r.x + 2.f * s, r.y - 3.f * s, 54.f * s);
        im.text(hud.clock->title, r.x + 56.f * s, r.y + 2.f * s, 18.f * s, ink);
        im.text(hud.clock->text, r.x + 56.f * s, r.y + 23.f * s, 13.f * s, ink);
        if (hud.clock->progress >= 0.f) im.bar(r.x + 14.f * s, r.y + r.h - 6.f * s, r.w - 28.f * s, 10.f * s, hud.clock->progress, sun);
    }
    if (!hud.warning.empty()) { // swells and shrinks a little
        const float size = (22.f + 1.2f * float(std::sin(seconds * 6.0))) * s, w = comicTextWidth(hud.warning, size) + 34.f * s;
        const HudRect r{(float(width) - w) * .5f, 74.f * s, w, size * 1.42f + 10.f * s};
        im.panel(r, red, 8.f);
        im.centred(hud.warning, float(width) * .5f, r.y + 4.f * s, size, {1.f, .93f, .45f, 1.f}, 2.f * s);
    }
    // Tabs behind the panel they belong to; the current one touches it.
    for (std::size_t i = 0; i < at.modes.size(); ++i) {
        auto r = at.modes[i];
        if (hud.modes[i].chosen) { r.y -= 5.f * s; r.h += 5.f * s; }
        im.wide(hud.modes[i], r, hover == &hud.modes[i] && !hud.modes[i].chosen, hud.accent, 16.f);
    }
    if (hud.info) {
        const auto& r = at.info;
        const auto& info = *hud.info;
        im.panel(r, paper, 11.f);
        im.area(r.x + 8.f * s, r.y + 9.f * s, 78.f * s, 78.f * s, ink, 12.f * s);
        im.area(r.x + 10.f * s, r.y + 11.f * s, 74.f * s, 74.f * s, {hud.accent.x, hud.accent.y, hud.accent.z, 1.f}, 10.f * s);
        im.picture(info.picture, r.x + 10.f * s, r.y + 11.f * s, 74.f * s);
        const float x = r.x + 94.f * s, room = r.w - 104.f * s;
        float title = 17.f;
        while (title > 11.f && comicTextWidth(info.title, title * s) > room) title -= .5f;
        im.text(info.title, x, r.y + 5.f * s, title * s, ink);
        const std::size_t most = info.bar >= 0.f ? 2 : 4;
        auto lines = comicWrap(info.text, 12.f * s, room);
        if (lines.size() > most) { lines.resize(most); lines.back() += "…"; }
        for (std::size_t i = 0; i < lines.size(); ++i) im.text(lines[i], x, r.y + (28.f + 15.f * float(i)) * s, 12.f * s, ink);
        if (info.bar >= 0.f) {
            im.bar(x, r.y + r.h - 32.f * s, room, 19.f * s, info.bar, info.bar > .5f ? green : info.bar > .25f ? sun : red);
            im.centred(info.barText, x + room * .5f, r.y + r.h - 32.f * s, 13.f * s, white, 1.4f * s);
        }
    }
    for (std::size_t i = 0; i < at.actions.size(); ++i) im.card(hud.actions[i], at.actions[i], hover == &hud.actions[i], hud.accent);

    // Speech bubbles, newest lowest. Each stays for some seconds after it first appeared.
    std::vector<std::string> now = hud.notes;
    now.insert(now.end(), rules.messages.begin(), rules.messages.end());
    for (auto old = im.notes.begin(); old != im.notes.end();) old = std::find(now.begin(), now.end(), old->first) == now.end() ? im.notes.erase(old) : std::next(old);
    float bottom = at.notesBottom;
    const float letters = now.size() > 2 ? 12.f : 16.f; // many at once: credits, a story
    for (auto note = now.rbegin(); note != now.rend(); ++note) {
        const double age = seconds - im.notes.emplace(*note, seconds).first->second;
        if (note->empty() || age > noteSeconds) continue;
        const float alpha = float(std::clamp((noteSeconds - age) / .6, 0., 1.)), size = letters * s, w = comicTextWidth(*note, size) + 26.f * s, h = letters * 1.42f * s + 7.f * s;
        const HudRect r{at.notesMiddle - w * .5f, bottom - h, w, h};
        im.panel(r, white, 14.f, alpha);
        im.text(*note, r.x + 13.f * s, r.y + 2.f * s, size, {ink.x, ink.y, ink.z, alpha});
        bottom -= h + 6.f * s;
    }
    if (!rules.banner.empty()) {
        float size = 46.f * s;
        while (size > 14.f * s && comicTextWidth(rules.banner, size) > float(width) * .8f) size *= .95f;
        const float w = std::max(comicTextWidth(rules.banner, size), comicTextWidth(rules.hint, 17.f * s)) + 60.f * s, h = size * 1.42f + 56.f * s;
        const HudRect r{(float(width) - w) * .5f, (float(height) - h) * .42f, w, h};
        im.panel(r, rules.won ? green : red, 18.f);
        im.centred(rules.banner, float(width) * .5f, r.y + 12.f * s, size, {1.f, .93f, .45f, 1.f}, 3.f * s);
        im.centred(rules.hint, float(width) * .5f, r.y + h - 40.f * s, 17.f * s, white, 1.4f * s);
    }
    im.batch.end();
}

void ComicHud::drawMenu(const PlayMenu& menu, int width, int height) {
    auto& im = *impl_;
    if (!menu.open() || !im.batch.isCreated() || width <= 0 || height <= 0) return;
    const float s = im.s = std::max(.5f, std::min(float(width) / 960.f, float(height) / 540.f)), middle = float(width) * .5f;
    const bool title = menu.screen() == MenuScreen::Title;
    im.batch.begin(width, height, 1.f);
    im.area(0.f, 0.f, float(width), float(height), {.05f, .05f, .10f, title ? .55f : .45f}, 0.f);
    const auto rects = menuItemRects(menu, width, height, std::max(1.f, float(height) / 540.f));
    float size = (title ? 64.f : 46.f) * s;
    while (size > 16.f * s && comicTextWidth(menu.title(), size) > float(width) - 60.f * s) size *= .95f;
    const float top = rects.empty() ? float(height) * .4f : rects.front().y;
    im.centred(menu.title(), middle, std::max(8.f * s, top - size * 1.42f - 22.f * s), size, sun, 4.f * s);
    for (std::size_t i = 0; i < rects.size(); ++i) {
        const auto& item = menu.items()[i];
        const bool chosen = int(i) == menu.selected();
        im.panel(rects[i], !item.enabled ? Vec4{.72f, .69f, .64f, 1.f} : chosen ? sun : paper, 11.f);
        im.centred(item.label, middle, rects[i].y + (rects[i].h - 24.f * 1.42f * s) * .5f - 1.f * s, 24.f * s, item.enabled ? ink : Vec4{.45f, .42f, .40f, 1.f});
    }
    float y = rects.empty() ? top : rects.back().y + rects.back().h + 14.f * s;
    if (!menu.notice().empty()) im.centred(menu.notice(), middle, y, 16.f * s, white, 1.6f * s);
    std::vector<std::string> lines{title ? "Pfeile + Enter oder Maus   Esc: Beenden" : "Pfeile + Enter oder Maus   Esc: Weiter"};
    if (title) lines.insert(lines.end(), engineCredits().begin(), engineCredits().end());
    y = float(height) - 10.f * s - 20.f * s * float(lines.size());
    for (const auto& line : lines) { im.centred(line, middle, y, 13.f * s, white, 1.4f * s); y += 20.f * s; }
    im.batch.end();
}

} // namespace fuhgame::runtime

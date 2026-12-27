#include <fuhgame/runtime/hud_renderer.hpp>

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
    std::map<std::string, double> notes; ///< first seen
    hud::HudFont font;
    hud::HudStyle look;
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
        const float k = size / float(font.em);
        for (const auto* glyph : font.layout(text)) {
            const auto& g = *glyph;
            if (g.w > 0.f)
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
    void key(const std::string& letter, float right, float y) {
        if (letter.empty()) return;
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
    void wide(const HudButton& button, const HudRect& r, bool hover, const Vec3& accent, float size) { // picture, title and key in one row
        panel(r, buttonFill(button, hover, accent), 7.f);
        picture(button.picture, r.x + 3.f * s, r.y + (r.h - 24.f * s) * .5f, 24.f * s, button.enabled ? 1.f : .5f);
        text(button.title, r.x + 28.f * s, r.y + (r.h - size * 1.42f * s) * .5f - .5f * s, size * s, look.text);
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
            const auto label = [&](const std::string& value, float size, float y) {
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
    void card(const HudButton& button, HudRect r, bool hover, const Vec3& accent) {
        if (hover && button.enabled) r.y -= 2.f * s;
        panel(r, buttonFill(button, hover, accent), 7.f);
        const float middle = r.x + r.w * .5f;
        if (button.tint) { // a coloured frame inside the edge, soft ground behind the picture
            const Vec4 tint{button.tint->x, button.tint->y, button.tint->z, 1.f};
            area(r.x + 3.f * s, r.y + 3.f * s, r.w - 6.f * s, 36.f * s, faded(tint, .45f), 5.f * s * look.corners);
            area(r.x + 5.f * s, r.y + r.h - 5.5f * s, r.w - 10.f * s, 2.5f * s, tint, 1.2f * s);
        }
        picture(button.picture, middle - 20.f * s, r.y + 1.5f * s, 40.f * s, button.enabled ? 1.f : .5f);
        float size = 11.f;
        while (size > 8.f && font.textWidth(button.title, size) > r.w / s - 8.f) size -= .5f;
        centred(button.title, middle, r.y + 39.5f * s, size * s, look.text);
        float total = 0.f;
        for (const auto& cost : button.cost) total += (14.f + font.textWidth(numberText(cost.amount), 10.5f) + 2.f) * s;
        float x = middle - total * .5f;
        for (const auto& cost : button.cost) {
            picture(cost.picture, x - .5f * s, r.y + 53.5f * s, 14.f * s);
            text(numberText(cost.amount), x + 14.f * s, r.y + 53.f * s, 10.5f * s, cost.enough ? look.text : look.danger);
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

const hud::HudFont& HudRenderer::font() const { return impl_->font; }

bool HudRenderer::create(const std::vector<hud::HudPicture>& pictures, hud::HudFont wanted) {
    auto& im = *impl_;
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
    const auto* hover = hud::hudButtonAt(hud, at, hoverX, hoverY);
    im.batch.begin(width, height, 1.f);
    if (hud.board && rules.banner.empty()) {
        im.board(*hud.board, at, hud.accent, hover, width, height);
        im.batch.end();
        return;
    }
    for (std::size_t i = 0; i < at.stocks.size(); ++i) im.chip(hud.stocks[i], at.stocks[i]);
    for (std::size_t i = 0; i < at.counters.size(); ++i) im.chip(hud.counters[i], at.counters[i]);
    for (std::size_t i = 0; i < at.corner.size(); ++i) im.wide(hud.corner[i], at.corner[i], hover == &hud.corner[i], hud.accent, 12.f);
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
        im.area(r.x + 6.f * s, r.y + 7.f * s, 57.f * s, 57.f * s, im.look.edge, 8.f * s);
        im.area(r.x + 7.2f * s, r.y + 8.2f * s, 54.6f * s, 54.6f * s, {hud.accent.x, hud.accent.y, hud.accent.z, 1.f}, 7.f * s);
        im.picture(info.picture, r.x + 7.5f * s, r.y + 8.5f * s, 54.f * s);
        const float x = r.x + 69.f * s, room = r.w - 76.f * s;
        float title = 13.5f;
        while (title > 9.f && im.font.textWidth(info.title, title * s) > room) title -= .5f;
        im.text(info.title, x, r.y + 3.f * s, title * s, im.look.text);
        const std::size_t most = info.bar >= 0.f ? 2 : 4;
        auto lines = im.font.wrap(info.text, 10.f * s, room);
        if (lines.size() > most) { lines.resize(most); lines.back() += "…"; }
        for (std::size_t i = 0; i < lines.size(); ++i) im.text(lines[i], x, r.y + (21.f + 11.8f * float(i)) * s, 10.f * s, im.look.text);
        if (info.bar >= 0.f) {
            im.bar(x, r.y + r.h - 21.f * s, room, 13.5f * s, info.bar, info.bar > .5f ? im.look.good : info.bar > .25f ? im.look.highlight : im.look.danger);
            if (info.progress >= 0.f) im.bar(x, r.y + r.h - 6.8f * s, room, 4.2f * s, info.progress, im.look.highlight);
            im.centred(info.barText, x + room * .5f, r.y + r.h - 21.f * s, 9.5f * s, im.look.light, 1.f * s);
        }
    }
    if (!hud.details.empty()) {
        im.panel(at.details, im.look.panel, 7.f);
        for (std::size_t i = 0; i < std::min<std::size_t>(hud.details.size(), 8); ++i)
            im.text(hud.details[i], at.details.x + 9.f * s, at.details.y + (3.f + 13.5f * float(i)) * s, 10.5f * s, im.look.text);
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

void HudRenderer::drawMenu(const PlayMenu& menu, const hud::HudStyle& style, int width, int height) {
    auto& im = *impl_;
    if (!menu.open() || !im.batch.isCreated() || width <= 0 || height <= 0) return;
    const float s = im.s = std::max(.5f, std::min(float(width) / 960.f, float(height) / 540.f)), middle = float(width) * .5f;
    im.look = style;
    const bool title = menu.screen() == MenuScreen::Title;
    im.batch.begin(width, height, 1.f);
    im.area(0.f, 0.f, float(width), float(height), {.05f, .05f, .10f, title ? .55f : .45f}, 0.f);
    const auto rects = menuItemRects(menu, width, height, std::max(1.f, float(height) / 540.f));
    float size = (title && !menu.onGraphicsPage() ? 64.f : 46.f) * s;
    while (size > 16.f * s && im.font.textWidth(menu.title(), size) > float(width) - 60.f * s) size *= .95f;
    const float top = rects.empty() ? float(height) * .4f : rects.front().y;
    im.centred(menu.title(), middle, std::max(8.f * s, top - size * 1.42f - 22.f * s), size, im.look.title, 4.f * s);
    for (std::size_t i = 0; i < rects.size(); ++i) {
        const auto& item = menu.items()[i];
        const bool chosen = int(i) == menu.selected();
        im.panel(rects[i], !item.enabled ? im.look.disabled : chosen ? im.look.highlight : im.look.panel, 11.f);
        im.centred(item.label, middle, rects[i].y + (rects[i].h - 24.f * 1.42f * s) * .5f - 1.f * s, 24.f * s, item.enabled ? im.look.text : im.look.disabledText);
    }
    float y = rects.empty() ? top : rects.back().y + rects.back().h + 14.f * s;
    if (!menu.notice().empty()) im.centred(menu.notice(), middle, y, 16.f * s, im.look.light, 1.6f * s);
    std::vector<std::string> lines{menu.onGraphicsPage() ? "Enter oder Klick: an/aus   Esc: Zurück" : title ? "Pfeile + Enter oder Maus   Esc: Beenden" : "Pfeile + Enter oder Maus   Esc: Weiter"};
    if (title) for (auto& credit : menu.credits()) lines.push_back(std::move(credit));
    y = float(height) - 8.f * s - 15.5f * s * float(lines.size());
    for (const auto& line : lines) { im.centred(line, middle, y, 10.5f * s, im.look.light, 1.f * s); y += 15.5f * s; }
    im.batch.end();
}

} // namespace fuhgame::runtime

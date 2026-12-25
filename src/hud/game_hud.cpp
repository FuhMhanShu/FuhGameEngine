#include <fuhgame/hud/game_hud.hpp>
#include "comic_font_data.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace fuhgame::hud {
using fuhgl::math::Vec2;
using fuhgl::math::Vec3;

// ---- Painter ----------------------------------------------------------------------------------------------------------

namespace {
constexpr int samples = 3; // per side of a pixel
const Vec3 inkColour{0.11f, 0.08f, 0.09f};
} // namespace

HudPainter::HudPainter(int size, float ink)
    : size_(std::clamp(size, 8, 256)), fine_(size_ * samples), ink_(ink), rgba_(std::size_t(fine_ * fine_) * 4, 0.f) {}

void HudPainter::paint(const std::function<float(float, float)>& distance, Colour colour, bool outlined) {
    for (int py = 0; py < fine_; ++py)
        for (int px = 0; px < fine_; ++px) {
            const float x = (float(px) + .5f) / float(fine_), y = (float(py) + .5f) / float(fine_), d = distance(x, y);
            if (d > (outlined ? ink_ : 0.f)) continue;
            Vec3 c = colour;
            if (d > 0.f) c = inkColour;
            else if (outlined) { // light comes from the top left
                const float k = 0.045f;
                if (distance(x + k, y + k) > 0.f) c = colour * 0.68f;
                else if (distance(x - k, y - k) > 0.f) c = colour * 0.55f + Vec3{.45f, .45f, .42f};
            }
            float* to = &rgba_[std::size_t(py * fine_ + px) * 4];
            to[0] = c.x; to[1] = c.y; to[2] = c.z; to[3] = 1.f;
        }
}

HudPainter& HudPainter::ellipse(Point m, Point r, Colour colour) {
    paint([=](float x, float y) {
        const float nx = (x - m.x) / r.x, ny = (y - m.y) / r.y, k = std::sqrt(nx * nx + ny * ny);
        const float g = std::sqrt(nx * nx / (r.x * r.x) + ny * ny / (r.y * r.y));
        return k < 1e-4f ? -std::min(r.x, r.y) : (k - 1.f) * k / g;
    }, colour, true);
    return *this;
}
namespace {
float capsuleDistance(Vec2 a, Vec2 b, float ra, float rb, float x, float y) {
    const float dx = b.x - a.x, dy = b.y - a.y, all = dx * dx + dy * dy;
    const float t = all > 0.f ? std::clamp(((x - a.x) * dx + (y - a.y) * dy) / all, 0.f, 1.f) : 0.f;
    return std::hypot(x - a.x - dx * t, y - a.y - dy * t) - (ra + (rb - ra) * t);
}
} // namespace
HudPainter& HudPainter::capsule(Point a, Point b, float ra, float rb, Colour colour) {
    paint([=](float x, float y) { return capsuleDistance(a, b, ra, rb, x, y); }, colour, true);
    return *this;
}
HudPainter& HudPainter::polygon(const std::vector<Point>& points, Colour colour, float round) {
    if (points.size() < 3) return *this;
    paint([&points, round](float x, float y) {
        float best = std::numeric_limits<float>::max();
        bool inside = false;
        for (std::size_t i = 0, j = points.size() - 1; i < points.size(); j = i++) {
            const Vec2 a = points[i], b = points[j];
            best = std::min(best, capsuleDistance(a, b, 0.f, 0.f, x, y));
            if ((a.y > y) != (b.y > y) && x < (b.x - a.x) * (y - a.y) / (b.y - a.y) + a.x) inside = !inside;
        }
        return (inside ? -best : best) - round;
    }, colour, true);
    return *this;
}
HudPainter& HudPainter::stroke(Point a, Point b, float width, Colour colour) {
    paint([=](float x, float y) { return capsuleDistance(a, b, width * .5f, width * .5f, x, y); }, colour, false);
    return *this;
}
HudPainter& HudPainter::dot(Point m, Point r, Colour colour) {
    paint([=](float x, float y) { return std::hypot((x - m.x) / r.x, (y - m.y) / r.y) - 1.f; }, colour, false);
    return *this;
}
HudPicture HudPainter::picture(std::string name) const {
    HudPicture out{std::move(name), size_, std::vector<unsigned char>(std::size_t(size_ * size_) * 4)};
    for (int y = 0; y < size_; ++y)
        for (int x = 0; x < size_; ++x) {
            float sum[4]{};
            for (int sy = 0; sy < samples; ++sy)
                for (int sx = 0; sx < samples; ++sx)
                    for (int k = 0; k < 4; ++k) sum[k] += rgba_[std::size_t((y * samples + sy) * fine_ + x * samples + sx) * 4 + std::size_t(k)];
            unsigned char* to = &out.rgba[std::size_t(y * size_ + x) * 4];
            // Colour of the covered part only; ink where nothing is, so that filtering leaves no light seam.
            for (int k = 0; k < 3; ++k) {
                const float c = sum[3] > 0.f ? sum[k] / sum[3] : (k == 0 ? inkColour.x : k == 1 ? inkColour.y : inkColour.z);
                to[k] = static_cast<unsigned char>(std::clamp(c, 0.f, 1.f) * 255.f + .5f);
            }
            to[3] = static_cast<unsigned char>(sum[3] / float(samples * samples) * 255.f + .5f);
        }
    return out;
}

// ---- Content ----------------------------------------------------------------------------------------------------------

std::string HudStock::picture() const {
    std::string found = pictures.empty() ? std::string() : pictures.front().second;
    for (const auto& [from, name] : pictures)
        if (amount >= from) found = name;
    return found;
}

void resolveHud(GameHud& hud, const std::function<std::optional<double>(const std::string&)>& value) {
    for (auto* list : {&hud.stocks, &hud.counters})
        for (auto& stock : *list)
            if (!stock.variable.empty()) stock.amount = value(stock.variable).value_or(stock.amount);
    for (auto* list : {&hud.corner, &hud.modes, &hud.actions})
        for (auto& button : *list)
            for (auto& cost : button.cost) cost.enough = value(cost.variable).value_or(0.0) >= cost.amount;
}

// ---- Text -------------------------------------------------------------------------------------------------------------

namespace {
const comic::Glyph* glyphOf(unsigned code) {
    const auto end = std::end(comic::glyphs);
    const auto found = std::find_if(std::begin(comic::glyphs), end, [&](const comic::Glyph& g) { return g.code == code; });
    return found == end ? nullptr : found;
}
} // namespace

namespace {
/// UTF-8 to code points; what the font lacks becomes '?'.
std::vector<unsigned> decode(const std::string& text) {
    std::vector<unsigned> out;
    for (std::size_t i = 0; i < text.size();) {
        const unsigned c = static_cast<unsigned char>(text[i]);
        const int more = c < 0x80 ? 0 : c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
        unsigned code = more == 0 ? c : c & (0x3Fu >> more);
        for (int k = 1; k <= more && i + std::size_t(k) < text.size(); ++k) code = code << 6 | (static_cast<unsigned char>(text[i + std::size_t(k)]) & 0x3Fu);
        i += std::size_t(more) + 1;
        out.push_back(glyphOf(code) ? code : '?');
    }
    return out;
}
} // namespace

float comicTextWidth(const std::string& text, float size) {
    float width = 0.f;
    for (const unsigned code : decode(text)) width += float(glyphOf(code)->advance) / 16.f;
    return width * size / float(comic::em);
}

std::vector<std::string> comicWrap(const std::string& text, float size, float width) {
    std::vector<std::string> lines;
    std::string line;
    for (std::size_t start = 0; start < text.size();) {
        const auto end = std::min(text.find(' ', start), text.size());
        const auto word = text.substr(start, end - start);
        start = end + 1;
        if (word.empty()) continue;
        if (!line.empty() && comicTextWidth(line + ' ' + word, size) > width) { lines.push_back(line); line.clear(); }
        line += (line.empty() ? "" : " ") + word;
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

namespace {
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
} // namespace

ComicFont comicFont() { return {comic::em, comic::atlasWidth, comic::atlasHeight, fontCoverage()}; }

std::vector<ComicGlyph> comicGlyphs(const std::string& text) {
    std::vector<ComicGlyph> out;
    for (const unsigned code : decode(text)) {
        const auto& g = *glyphOf(code);
        out.push_back({float(g.x), float(g.y), float(g.w), float(g.h), float(g.left), float(g.top), float(g.advance) / 16.f});
    }
    return out;
}

// ---- Layout -----------------------------------------------------------------------------------------------------------

namespace {
std::string numberText(double value) { return std::to_string(static_cast<long long>(std::llround(value))); }
constexpr float margin = 10.f, chipHeight = 38.f, cornerHeight = 34.f, bottomHeight = 98.f, infoWidth = 262.f, cardWidth = 102.f, gap = 7.f, tabHeight = 32.f;
} // namespace

GameHudLayout layoutGameHud(const GameHud& hud, int width, int height) {
    GameHudLayout out;
    out.scale = std::max(0.5f, std::min(float(width) / 960.f, float(height) / 540.f));
    const float s = out.scale, wide = float(width) / s, high = float(height) / s;
    const auto put = [&](float x, float y, float w, float h) { return HudRect{x * s, y * s, w * s, h * s}; };
    const auto chip = [&](const HudStock& stock) { return 46.f + comicTextWidth(numberText(stock.amount) + stock.suffix, 20.f) + 11.f; };
    float x = margin;
    for (const auto& stock : hud.stocks) { out.stocks.push_back(put(x, margin, chip(stock), chipHeight)); x += chip(stock) + gap; }
    x = wide - margin;
    for (auto stock = hud.counters.rbegin(); stock != hud.counters.rend(); ++stock) {
        x -= chip(*stock);
        out.counters.insert(out.counters.begin(), put(x, margin, chip(*stock), chipHeight));
        x -= gap;
    }
    if (hud.clock) {
        const float w = std::max(150.f, 56.f + std::max(comicTextWidth(hud.clock->title, 18.f), comicTextWidth(hud.clock->text, 13.f)) + 12.f);
        // In the middle, or as close to it as stocks and counters leave room.
        const float from = out.stocks.empty() ? margin : (out.stocks.back().x + out.stocks.back().w) / s + gap;
        const float to = (out.counters.empty() ? wide - margin : out.counters.front().x / s - gap) - w;
        out.clock = put(std::max(from, std::min((wide - w) * .5f, to)), margin, w, 50.f);
    }
    x = wide - margin;
    for (auto button = hud.corner.rbegin(); button != hud.corner.rend(); ++button) {
        const float w = 38.f + comicTextWidth(button->title, 15.f) + (button->key.empty() ? 12.f : 32.f);
        x -= w;
        out.corner.insert(out.corner.begin(), put(x, margin + chipHeight + 9.f, w, cornerHeight));
        x -= gap;
    }
    const float top = high - margin - bottomHeight;
    x = margin + 6.f;
    for (const auto& mode : hud.modes) {
        const float w = 38.f + comicTextWidth(mode.title, 16.f) + (mode.key.empty() ? 12.f : 30.f);
        out.modes.push_back(put(x, top - tabHeight + 4.f, w, tabHeight));
        x += w + 5.f;
    }
    if (hud.info) out.info = put(margin, top, infoWidth, bottomHeight);
    x = margin + (hud.info ? infoWidth + 10.f : 0.f);
    const float left = x;
    for (std::size_t i = 0; i < std::min<std::size_t>(hud.actions.size(), 6); ++i) { out.actions.push_back(put(x, top, cardWidth, bottomHeight)); x += cardWidth + gap; }
    out.notesBottom = (top - 12.f) * s;
    out.notesMiddle = std::max(wide * .5f, left + 120.f) * s;
    return out;
}

const HudButton* hudButtonAt(const GameHud& hud, const GameHudLayout& layout, float x, float y) {
    const auto find = [&](const std::vector<HudButton>& buttons, const std::vector<HudRect>& rects) -> const HudButton* {
        for (std::size_t i = 0; i < std::min(buttons.size(), rects.size()); ++i)
            if (rects[i].contains(x, y)) return &buttons[i];
        return nullptr;
    };
    if (const auto* found = find(hud.modes, layout.modes)) return found;
    if (const auto* found = find(hud.actions, layout.actions)) return found;
    return find(hud.corner, layout.corner);
}

bool hudCovers(const GameHud& hud, const GameHudLayout& layout, float x, float y) {
    if (hudButtonAt(hud, layout, x, y) || (hud.info && layout.info.contains(x, y)) || (hud.clock && layout.clock.contains(x, y))) return true;
    for (const auto* list : {&layout.stocks, &layout.counters})
        for (const auto& rect : *list)
            if (rect.contains(x, y)) return true;
    return false;
}

const HudButton* hudButton(const GameHud& hud, const std::string& id) {
    for (const auto* list : {&hud.modes, &hud.actions, &hud.corner})
        for (const auto& button : *list)
            if (button.id == id) return &button;
    return nullptr;
}

} // namespace fuhgame::hud

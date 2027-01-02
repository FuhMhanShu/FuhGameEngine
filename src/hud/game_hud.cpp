#include <fuhgame/hud/game_hud.hpp>
#include <fuhgl/render/text.hpp>
#include <fuhglgraphics/io/image.hpp>

#include <algorithm>
#include <tuple>
#include <set>
#include <map>
#include <cmath>
#include <fstream>
#include <iterator>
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
    HudPicture out{std::move(name), size_, std::vector<unsigned char>(std::size_t(size_ * size_) * 4), 0};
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

std::optional<HudPicture> loadHudPicture(const std::string& file, std::string name) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::nullopt;
    const std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(in), {}};
    fuhglgraphics::io::ImageData image;
    if (!fuhglgraphics::io::decodeImage(bytes, image) || !image.valid() || image.width > HudPicture::largest || image.height > HudPicture::largest) return std::nullopt;
    return HudPicture{std::move(name), image.width, std::move(image.rgba), image.height};
}

// ---- Content ----------------------------------------------------------------------------------------------------------

std::string HudStock::picture() const {
    std::string found = pictures.empty() ? std::string() : pictures.front().second;
    for (const auto& [from, name] : pictures)
        if (amount >= from) found = name;
    return found;
}

void makeRoom(GameHud& hud) {
    if (hud.dialog && hud.dialog->bottom) hud.modes.clear(), hud.actions.clear(), hud.details.clear(), hud.info.reset(), hud.map.reset();
}

void resolveHud(GameHud& hud, const std::function<std::optional<double>(const std::string&)>& value) {
    makeRoom(hud);
    for (auto* list : {&hud.stocks, &hud.counters})
        for (auto& stock : *list)
            if (!stock.variable.empty()) stock.amount = value(stock.variable).value_or(stock.amount);
    for (auto* list : {&hud.corner, &hud.modes, &hud.actions})
        for (auto& button : *list)
            for (auto& cost : button.cost) cost.enough = value(cost.variable).value_or(0.0) >= cost.amount;
    for (auto& meter : hud.meters)
        for (auto& button : meter.buttons)
            for (auto& cost : button.cost) cost.enough = value(cost.variable).value_or(0.0) >= cost.amount;
    if (hud.board)
        for (auto& button : hud.board->buttons)
            for (auto& cost : button.cost) cost.enough = value(cost.variable).value_or(0.0) >= cost.amount;
}

// ---- Map ---------------------------------------------------------------------------------------------------------------

fuhgl::math::Vec2 HudMap::place(const fuhgl::math::Vec3& world) const {
    const float wide = 2.f * std::max(1.f, radius);
    return {.5f + (world.x - middle.x) / wide, .5f + (world.z - middle.z) / wide};
}

void resolveMap(HudMap& map, const std::function<bool(const std::string&, fuhgl::math::Vec3&)>& locate) {
    using fuhgl::math::Vec3;
    if (!map.at.empty()) locate(map.at, map.middle);
    bool any = false;
    Vec3 low{}, far{}, at{};
    for (const auto& id : map.fit) {
        if (!locate(id, at)) continue;
        low = any ? Vec3{std::min(low.x, at.x), at.y, std::min(low.z, at.z)} : at;
        far = any ? Vec3{std::max(far.x, at.x), at.y, std::max(far.z, at.z)} : at;
        any = true;
    }
    if (any) map.middle = (low + far) * .5f, map.radius = std::max(30.f, .56f * std::max(far.x - low.x, far.z - low.z) + 8.f);
    std::vector<std::pair<Vec3, float>> watch;
    for (auto& mark : map.marks) {
        if (!mark.at.empty() && !locate(mark.at, mark.point)) mark.size = 0.f; // not in this level
        else if (mark.sight > 0.f) watch.emplace_back(mark.point, mark.sight);
    }
    const auto inside = [](const fuhgl::math::Vec2& p) { return p.x >= 0.f && p.x <= 1.f && p.y >= 0.f && p.y <= 1.f; };
    std::set<std::tuple<int, int, int, int, int>> taken; // spot, shape and colour
    std::vector<HudMap::Mark> kept;
    for (auto mark = map.marks.rbegin(); mark != map.marks.rend(); ++mark) { // the one on top stays
        if (mark->size <= 0.f) continue;
        const auto p = map.place(mark->point);
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || (!mark->alert && !inside(p))) continue;
        constexpr float spots = 48.f;
        const int colour = int(mark->colour.x * 15.f) << 8 | int(mark->colour.y * 15.f) << 4 | int(mark->colour.z * 15.f);
        const std::tuple spot{int(std::clamp(p.x, 0.f, 1.f) * spots), int(std::clamp(p.y, 0.f, 1.f) * spots), int(mark->shape), colour, int(mark->alert)};
        if (!taken.insert(spot).second) continue;
        if (mark->unseen && std::none_of(watch.begin(), watch.end(), [&](const auto& who) { return std::hypot(mark->point.x - who.first.x, mark->point.z - who.first.z) <= who.second; })) {
            taken.erase(spot);
            continue;
        }
        kept.push_back(std::move(*mark));
    }
    map.marks.assign(std::make_move_iterator(kept.rbegin()), std::make_move_iterator(kept.rend()));
}

HudPicture mapGround(const HudMap& map, int size, const std::function<std::optional<bool>(float x, float z)>& walkable) {
    HudPicture out;
    out.name = "engine.map";
    out.size = out.height = std::clamp(size, 16, 512);
    out.rgba.resize(std::size_t(out.size) * std::size_t(out.size) * 4, 255);
    const float step = 2.f * map.radius / float(out.size);
    for (int y = 0; y < out.size; ++y)
        for (int x = 0; x < out.size; ++x) {
            const auto open = walkable(map.middle.x - map.radius + (float(x) + .5f) * step, map.middle.z - map.radius + (float(y) + .5f) * step);
            const unsigned char shade[3][3] = {{104, 92, 80}, {226, 210, 172}, {166, 158, 134}}; // closed, open, unknown
            std::copy_n(shade[open ? int(*open) : 2], 3, out.rgba.begin() + std::ptrdiff_t((y * out.size + x) * 4));
        }
    return out;
}

// ---- Text -------------------------------------------------------------------------------------------------------------

bool HudFont::valid() const {
    if (em <= 0 || width <= 0 || height <= 0 || width > 1024 || height > 1024 || coverage.size() != std::size_t(width * height)) return false;
    bool fallback = false;
    for (const auto& g : glyphs) {
        fallback = fallback || g.code == '?';
        if (g.x < 0.f || g.y < 0.f || g.w < 0.f || g.h < 0.f || g.x + g.w > float(width) || g.y + g.h > float(height)) return false;
    }
    return fallback;
}

std::vector<const HudGlyph*> HudFont::layout(const std::string& text) const {
    const auto find = [&](unsigned code) -> const HudGlyph* {
        const auto found = std::find_if(glyphs.begin(), glyphs.end(), [&](const HudGlyph& g) { return g.code == code; });
        return found == glyphs.end() ? nullptr : &*found;
    };
    std::vector<const HudGlyph*> out;
    for (std::size_t i = 0; i < text.size();) {
        const unsigned c = static_cast<unsigned char>(text[i]);
        const int more = c < 0x80 ? 0 : c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
        unsigned code = more == 0 ? c : c & (0x3Fu >> more);
        for (int k = 1; k <= more && i + std::size_t(k) < text.size(); ++k) code = code << 6 | (static_cast<unsigned char>(text[i + std::size_t(k)]) & 0x3Fu);
        i += std::size_t(more) + 1;
        const auto* glyph = find(code);
        if (!glyph && code == 0x2026) { if (const auto* point = find('.')) out.insert(out.end(), 3, point); continue; } // three dots
        if (glyph == nullptr) glyph = find('?');
        if (glyph) out.push_back(glyph);
    }
    return out;
}

float HudFont::textWidth(const std::string& text, float size) const {
    float all = 0.f;
    for (const auto* glyph : layout(text)) all += glyph->advance;
    return em > 0 ? all * size / float(em) : 0.f;
}

std::vector<std::string> HudFont::wrap(const std::string& text, float size, float room) const {
    std::vector<std::string> lines;
    std::string line;
    for (std::size_t start = 0; start < text.size();) {
        const auto end = std::min(text.find(' ', start), text.size());
        const auto word = text.substr(start, end - start);
        start = end + 1;
        if (word.empty()) continue;
        if (!line.empty() && textWidth(line + ' ' + word, size) > room) { lines.push_back(line); line.clear(); }
        line += (line.empty() ? "" : " ") + word;
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

HudFont pixelHudFont() {
    constexpr int perRow = 16, slot = 10; // one empty pixel around each cell of 8
    std::vector<unsigned> codes;
    for (unsigned code = 32; code < 127; ++code) codes.push_back(code);
    for (const unsigned code : {0xE4u, 0xF6u, 0xFCu, 0xC4u, 0xD6u, 0xDCu, 0xDFu}) codes.push_back(code);
    HudFont font;
    font.em = 8;
    font.smooth = false;
    font.width = perRow * slot;
    font.height = int((codes.size() + perRow - 1) / perRow) * slot;
    font.coverage.assign(std::size_t(font.width * font.height), 0);
    for (std::size_t i = 0; i < codes.size(); ++i) {
        const unsigned code = codes[i];
        const char base = code == 0xE4 ? 'a' : code == 0xF6 ? 'o' : code == 0xFC ? 'u' : code == 0xC4 ? 'A' : code == 0xD6 ? 'O' : code == 0xDC ? 'U' : code == 0xDF ? 'B' : char(code);
        const auto* rows = fuhgl::render::font8x8Glyph(static_cast<unsigned char>(base));
        const bool umlaut = code > 127 && code != 0xDF, capital = umlaut && code < 0xDF;
        const int x = int(i) % perRow * slot + 1, y = int(i) / perRow * slot + 1;
        // A capital loses a middle row, so its dots stand clear of it.
        static const unsigned char sharpS[8] = {0x1C, 0x36, 0x33, 0x1B, 0x33, 0x33, 0x1B, 0x00};
        for (int row = 0; row < 8; ++row) {
            unsigned bits = code == 0xDF ? sharpS[row] : capital ? (row == 0 ? 0x33 : row == 1 ? 0 : rows[row - 2 + (row > 4)]) : umlaut && row < 2 ? (row ? 0 : 0x12) : rows[row];
            for (int k = 0; k < 8; ++k, bits >>= 1)
                if (bits & 1u) font.coverage[std::size_t((y + row) * font.width + x + k)] = 255;
        }
        font.glyphs.push_back({code, float(x), float(y), 8.f, 8.f, 0.f, 2.f, 8.f}); // two pixels down: centred like other fonts
    }
    return font;
}

std::vector<unsigned char> unpackHudCoverage(const char* const* pieces, std::size_t count) {
    std::vector<unsigned char> out;
    unsigned buffer = 0;
    int bits = 0;
    const auto value = [](char c) { return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1; };
    for (std::size_t i = 0; i < count; ++i)
        for (const char* at = pieces[i]; *at; ++at) {
            const int v = value(*at);
            if (v < 0) continue;
            buffer = buffer << 6 | unsigned(v);
            if ((bits += 6) < 8) continue;
            bits -= 8;
            const unsigned byte = buffer >> bits & 255u;
            out.push_back(static_cast<unsigned char>((byte >> 4) * 17));
            out.push_back(static_cast<unsigned char>((byte & 15u) * 17));
        }
    return out;
}

// ---- Layout -----------------------------------------------------------------------------------------------------------

namespace {
std::string numberText(double value) { return std::to_string(static_cast<long long>(std::llround(value))); }
constexpr float margin = 9.f, chipHeight = 27.f, cornerHeight = 25.f, gap = 6.f, tabHeight = 25.f;
} // namespace

namespace {
/// Behind a title: the picture of its key, as wide as the renderer draws it.
float keyRoom(const HudFont& font, const std::string& key) {
    return key.empty() ? 9.f : 12.f + std::max(13.f, font.textWidth(shownKey(key), 9.f) + 7.f);
}
}

bool cornerShort(const GameHud& hud, const HudButton& button) { return hud.style.compact && !button.key.empty() && !button.picture.empty() && !button.chosen; }

float hudShare(const GameHudLayout& at, int width, int height) {
    double covered = 0.0;
    const auto add = [&](const HudRect& r) { covered += double(r.w) * double(r.h); };
    for (const auto* list : {&at.stocks, &at.counters, &at.corner, &at.modes, &at.actions, &at.meters}) for (const auto& r : *list) add(r);
    for (const auto& rows : at.meterButtons) for (const auto& r : rows) add(r);
    for (const auto* r : {&at.clock, &at.info, &at.details, &at.guide, &at.dialog, &at.map}) add(*r);
    return width > 0 && height > 0 ? float(covered / (double(width) * double(height))) : 0.f;
}

GameHudLayout layoutGameHud(const GameHud& hud, const HudFont& font, int width, int height) {
    GameHudLayout out;
    const bool compact = hud.style.compact;
    const float bottomHeight = compact ? 54.f : 72.f, infoWidth = compact ? 186.f : 214.f, cardWidth = compact ? 64.f : 78.f;
    out.scale = std::max(0.5f, std::min(float(width) / 1100.f, float(height) / 620.f) * std::clamp(hud.style.size, 0.5f, hud.board ? 1.15f : 2.f)); // a board fills the window already: larger still, and its marks would cover each other
    const float s = out.scale, wide = float(width) / s, high = float(height) / s;
    const auto put = [&](float x, float y, float w, float h) { return HudRect{x * s, y * s, w * s, h * s}; };
    // Overlay pixels use the same HUD scale but never participate in hit testing.
    if (hud.reticle && !hud.reticle->picture.empty() && std::isfinite(hud.reticle->size) &&
        hud.reticle->size > 0.f && !hud.board && !hud.inventory && !hud.dialog && width > 0 && height > 0) {
        const float side = std::min({std::clamp(hud.reticle->size, 8.f, 128.f) * s, float(width), float(height)});
        out.reticle = {(float(width) - side) * .5f, (float(height) - side) * .5f, side, side};
    }
    // The existing FigureView gets a bounded viewport. Keep its silhouette
    // out of the centre even in portrait windows; no HUD scale or hit target.
    if (hud.viewModel && !hud.viewModel->model.empty() && !hud.board && !hud.inventory &&
        !hud.dialog && width > 0 && height > 0) {
        const auto& view = *hud.viewModel;
        if (std::isfinite(view.turn) && std::isfinite(view.tall) && view.tall > 0.f &&
            std::isfinite(view.height) && view.height > 0.f &&
            std::isfinite(view.aspect) && view.aspect > 0.f) {
            const float aspect = std::clamp(view.aspect, .75f, 2.f);
            const float h = std::min(float(height) * std::clamp(view.height, .15f, .45f), float(width) * .48f / aspect);
            const float w = h * aspect;
            if (w >= 2.f && h >= 2.f) out.viewModel = {float(width) - w, float(height) - h, w, h};
        }
    }
    const auto chip = [&](const HudStock& stock) { return 34.f + font.textWidth(numberText(stock.amount) + stock.suffix, 15.f) + 9.f; };
    float x = margin;
    for (const auto& stock : hud.stocks) { out.stocks.push_back(put(x, margin, chip(stock), chipHeight)); x += chip(stock) + gap; }
    x = wide - margin;
    for (auto stock = hud.counters.rbegin(); stock != hud.counters.rend(); ++stock) {
        x -= chip(*stock);
        out.counters.insert(out.counters.begin(), put(x, margin, chip(*stock), chipHeight));
        x -= gap;
    }
    if (hud.clock) {
        const float w = std::max(118.f, 41.f + std::max(font.textWidth(hud.clock->title, 14.f), font.textWidth(hud.clock->text, 11.f)) + 10.f);
        // In the middle, or as close to it as stocks and counters leave room.
        const float from = out.stocks.empty() ? margin : (out.stocks.back().x + out.stocks.back().w) / s + gap;
        const float to = (out.counters.empty() ? wide - margin : out.counters.front().x / s - gap) - w;
        out.clock = put(std::max(from, std::min((wide - w) * .5f, to)), margin, w, 37.f);
    }
    if (hud.board) {
        const auto& board = *hud.board;
        const float edge = 16.f, side = 286.f, head = 40.f, room = wide - 2.f * edge - side - 30.f, tall = high - 2.f * edge - head - 10.f;
        const float ratio = std::clamp(board.aspect, 0.5f, 3.f), w = std::min(room, tall * ratio), h = w / ratio;
        const float all = w + side + 30.f, left = (wide - all) * .5f, top = (high - h - head - 10.f) * .5f; // centred, the picture keeps its shape
        out.board = put(left, top, all, h + head + 10.f);
        out.boardPicture = put(left + 10.f, top + head, w, h);
        out.boardSide = put(left + w + 20.f, top + head, side, h);
        constexpr float disc = 42.f, row = 34.f;
        for (const auto& mark : board.marks) out.boardMarks.push_back(put(left + 10.f + mark.x * w - disc * .5f, top + head + mark.y * h - disc * .5f, disc, disc));
        const std::size_t rows = std::min<std::size_t>(board.buttons.size(), 4);
        for (std::size_t i = 0; i < rows; ++i) out.boardButtons.push_back(put(left + w + 20.f, top + head + h - float(rows - i) * (row + 6.f) + 6.f, side, row));
    }
    if (hud.inventory) {
        const auto& bag = *hud.inventory;
        const int columns = std::clamp(bag.columns, 1, 14), rows = std::clamp(bag.rows, 1, 10);
        constexpr float head = 38.f, edge = 14.f, space = 16.f, label = 20.f;
        const float totals = bag.totals.empty() ? 0.f : 8.f + 17.f * float((std::min<std::size_t>(bag.totals.size(), 12) + 1) / 2), line = bag.text.empty() ? 0.f : 18.f, foot = bag.buttons.empty() ? 0.f : 40.f;
        const float tall = std::min(high - 16.f, 590.f), cell = std::floor(std::min({46.f, (tall - head - label - line - totals - foot - edge) / float(rows), (wide - 3.f * edge - space - 330.f) / float(columns)}));
        const float right = std::max(cell * float(columns), 330.f), figure = std::min(350.f, wide - right - 2.f * edge - space - 16.f), body = std::max(cell * float(rows) + label + line + totals + foot, 380.f);
        const float all = figure + right + 2.f * edge + space, left = (wide - all) * .5f, top = (high - body - head - edge) * .5f;
        out.inventory = put(left, top, all, body + head + edge);
        out.inventoryFigure = put(left + edge, top + head + label, figure, body - label);
        const float bx = left + edge + figure + space, by = top + head + label;
        out.inventoryBag = put(bx, by, cell * float(columns), cell * float(rows));
        out.inventoryTotals = put(bx, by + cell * float(rows) + line + 6.f, right, totals);
        for (const auto& slot : bag.slots) out.inventorySlots.push_back(put(left + edge + slot.x * figure, top + head + label + slot.y * (body - label), slot.w * figure, slot.h * (body - label)));
        for (const auto& item : bag.items) out.inventoryItems.push_back(put(bx + cell * float(item.x), by + cell * float(item.y), cell * float(std::max(1, item.w)), cell * float(std::max(1, item.h))));
        const auto count = std::min<std::size_t>(bag.buttons.size(), 4);
        for (std::size_t i = 0; i < count; ++i) {
            const float w = (right - 6.f * float(count - 1)) / float(count);
            out.inventoryButtons.push_back(put(bx + float(i) * (w + 6.f), top + head + body - 32.f, w, 32.f));
        }
    }
    x = wide - margin;
    for (auto button = hud.corner.rbegin(); button != hud.corner.rend(); ++button) {
        const float w = cornerShort(hud, *button) ? 25.f + keyRoom(font, button->key) : 28.f + font.textWidth(button->title, 12.f) + keyRoom(font, button->key);
        x -= w;
        out.corner.insert(out.corner.begin(), put(x, margin + chipHeight + 7.f, w, cornerHeight));
        x -= gap;
    }
    float cornerRow = margin + chipHeight + 7.f;
    if (hud.clock && !out.corner.empty() && out.corner.front().x < out.clock.x + out.clock.w + gap * s) { // the clock is taller than the counters
        cornerRow = margin + 37.f + gap;
        for (auto& r : out.corner) r.y = cornerRow * s;
    }
    float y = margin + chipHeight + 8.f;
    for (const auto& meter : hud.meters) {
        constexpr float w = 200.f, h = 34.f, row = 28.f;
        out.meters.push_back(put(margin, y, w, h));
        y += h + 4.f;
        auto& rows = out.meterButtons.emplace_back();
        for (std::size_t i = 0; i < meter.buttons.size(); ++i, y += row + 4.f) rows.push_back(put(margin + 8.f, y, w - 8.f, row));
        y += 4.f;
    }
    if (hud.guide) {
        const float w = 360.f, rows = float(std::min<std::size_t>(font.wrap(hud.guide->text, 12.f, w - 62.f).size(), 4));
        // In the middle, or beside the meters where the window is narrow, and below the corner if that reaches in.
        const float from = out.meters.empty() ? margin : margin + 200.f + gap;
        const float left = std::max(from, std::min((wide - w) * .5f, wide - margin - w));
        const bool under = !out.corner.empty() && out.corner.front().x / s < left + w + gap;
        out.guide = put(left, under ? cornerRow + cornerHeight + gap : 58.f, w, 27.f + 15.5f * rows + (hud.guide->steps > 0 ? 11.f : 3.f));
    }
    const float top = high - margin - bottomHeight;
    x = margin + 6.f;
    for (const auto& mode : hud.modes) {
        const float w = 28.f + font.textWidth(mode.title, 12.5f) + keyRoom(font, mode.key);
        out.modes.push_back(put(x, top - tabHeight + 3.f, w, tabHeight));
        x += w + 5.f;
    }
    if (hud.info) out.info = put(margin, top, infoWidth, bottomHeight);
    x = margin + (hud.info ? infoWidth + 10.f : 0.f);
    const float left = x;
    for (std::size_t i = 0; i < std::min<std::size_t>(hud.actions.size(), HudStyle::mostCards); ++i) { out.actions.push_back(put(x, top, cardWidth, bottomHeight)); x += cardWidth + gap; }
    if (hud.map) { // beside the cards, or above them where they reach that far
        const float side = std::min(std::clamp(hud.map->side, 80.f, 240.f), high * .4f), from = wide - margin - side;
        const bool over = !out.actions.empty() && (out.actions.back().x + out.actions.back().w) / s + gap > from;
        out.map = put(from, (over ? top - 8.f : high - margin) - side, side, side);
    }
    float above = top - 12.f;
    if (!hud.details.empty()) {
        float w = 0.f;
        const auto rows = std::min<std::size_t>(hud.details.size(), 8);
        for (std::size_t i = 0; i < rows; ++i) w = std::max(w, font.textWidth(hud.details[i], 10.5f));
        const float h = 13.5f * float(rows) + 9.f;
        out.details = put(left, top - 8.f - h, std::min(w + 18.f, wide - margin - left), h);
        above = top - 14.f - h;
    }
    if (hud.dialog) {
        const float w = std::min(700.f, wide - 2.f * margin), inset = hud.dialog->picture.empty() ? 14.f : 86.f;
        const float rows = float(std::min<std::size_t>(font.wrap(hud.dialog->text, 14.f, w - inset - 14.f).size(), 6));
        const auto options = std::min<std::size_t>(hud.dialog->options.size(), 6);
        const float words = (hud.dialog->title.empty() ? 8.f : 27.f) + 18.f * rows + 6.f;
        const bool row = hud.dialog->row && options > 0;
        const float h = std::max(words + (row ? 31.f : 0.f), hud.dialog->picture.empty() ? 0.f : 86.f) + (row ? 0.f : 31.f * float(options)) + (options ? 5.f : 0.f);
        above -= tabHeight * float(!hud.modes.empty());
        const float y0 = hud.dialog->bottom ? high - margin - h : above - h;
        out.dialog = put((wide - w) * .5f, y0, w, h);
        if (row) {
            float right = (wide + w) * .5f - 12.f;
            for (std::size_t i = options; i-- > 0;) {
                const auto& button = hud.dialog->options[i];
                const float one = 28.f + font.textWidth(button.title, 13.f) + keyRoom(font, button.key);
                right -= one;
                out.dialogOptions.insert(out.dialogOptions.begin(), put(right, y0 + h - 34.f, one, 28.f));
                right -= gap;
            }
        } else for (std::size_t i = 0; i < options; ++i)
            out.dialogOptions.push_back(put((wide - w) * .5f + inset, y0 + h - 31.f * float(options - i) - 3.f, w - inset - 12.f, 28.f));
        above = y0 - 8.f;
    }
    out.notesBottom = above * s;
    out.notesMiddle = std::max(wide * .5f, left + 120.f) * s;
    return out;
}

const HudInventory::Item* hudItemAt(const GameHud& hud, const GameHudLayout& layout, float x, float y, HudRect* where) {
    if (!hud.inventory || hud.board) return nullptr;
    const auto& bag = *hud.inventory;
    for (std::size_t i = 0; i < std::min(bag.slots.size(), layout.inventorySlots.size()); ++i)
        if (bag.slots[i].item && layout.inventorySlots[i].contains(x, y)) { if (where) *where = layout.inventorySlots[i]; return &*bag.slots[i].item; }
    for (std::size_t i = 0; i < std::min(bag.items.size(), layout.inventoryItems.size()); ++i)
        if (layout.inventoryItems[i].contains(x, y)) { if (where) *where = layout.inventoryItems[i]; return &bag.items[i]; }
    return nullptr;
}

HudTipLayout layoutHudTip(const HudTip& tip, const HudFont& font, const HudRect& beside, float scale, int width, int height, bool stacked) {
    HudTipLayout out;
    constexpr float one = 214.f, between = 8.f;
    const auto cardHeight = [&](const HudTip::Card& card) {
        return 62.f + 15.f * float(std::min<std::size_t>(card.lines.size(), 9)) + (card.text.empty() ? 0.f : 5.f + 13.f * float(std::min<std::size_t>(font.wrap(card.text, 10.f, one - 18.f).size(), 6)));
    };
    const float cards = std::max(cardHeight(tip.card), tip.other ? cardHeight(*tip.other) : 0.f) + 8.f;
    const float changes = tip.changes.empty() ? 0.f : 24.f + 21.f * float(std::min<std::size_t>(tip.changes.size(), 12)), summary = tip.summary.empty() ? 0.f : 27.f, hint = tip.hint.empty() ? 0.f : 17.f;
    const float w = tip.other || !tip.changes.empty() ? 2.f * one + between : one, h = cards + changes + summary + hint;
    const float s = out.scale = std::min(scale, std::min(float(width) / (w + 8.f), float(height) / (h + 8.f))); // a small window shrinks it
    float x = beside.x + beside.w + 10.f * s;
    if (beside.x + beside.w * .5f > float(width) * .5f || x + w * s > float(width)) x = beside.x - 10.f * s - w * s;
    x = std::clamp(x, 4.f * s, std::max(4.f * s, float(width) - w * s - 4.f * s));
    float y = beside.y + beside.h * .5f - h * s * .4f;
    if (stacked) {
        x = std::clamp(beside.x + beside.w * .5f - w * s * .5f, 4.f * s, std::max(4.f * s, float(width) - w * s - 4.f * s));
        y = beside.y > float(height) * .5f ? beside.y - h * s - 8.f * s : beside.y + beside.h + 8.f * s;
    }
    y = std::clamp(y, 4.f * s, std::max(4.f * s, float(height) - h * s - 4.f * s));
    out.all = {x, y, w * s, h * s};
    if (tip.other) out.other = {x, y, one * s, cards * s};
    out.card = {tip.other ? x + (one + between) * s : x, y, (tip.other ? one : w) * s, cards * s};
    out.changes = {x, y + cards * s, w * s, changes * s};
    out.summary = {x, y + (cards + changes) * s, w * s, summary * s};
    return out;
}

bool hudPlaceOf(const GameHud& hud, const GameHudLayout& layout, const std::string& id, float& x, float& y) {
    const auto* wanted = hudButton(hud, id);
    if (!wanted) return false;
    const auto look = [&](const std::vector<HudRect>& rects) {
        for (const auto& r : rects)
            if (const float px = r.x + r.w * .5f, py = r.y + r.h * .5f; hudButtonAt(hud, layout, px, py) == wanted) { x = px; y = py; return true; }
        return false;
    };
    for (const auto* rects : {&layout.inventorySlots, &layout.inventoryItems, &layout.inventoryButtons, &layout.boardMarks, &layout.boardButtons, &layout.dialogOptions, &layout.modes, &layout.actions, &layout.corner})
        if (look(*rects)) return true;
    if (hud.map && wanted == &hud.map->button) return look({layout.map});
    return false;
}

const HudButton* hudButtonAt(const GameHud& hud, const GameHudLayout& layout, float x, float y, HudRect* where) {
    const auto find = [&](const std::vector<HudButton>& buttons, const std::vector<HudRect>& rects) -> const HudButton* {
        for (std::size_t i = 0; i < std::min(buttons.size(), rects.size()); ++i)
            if (rects[i].contains(x, y)) { if (where) *where = rects[i]; return &buttons[i]; }
        return nullptr;
    };
    if (hud.board) {
        for (std::size_t i = hud.board->marks.size(); i-- > 0;) // the last one is drawn on top
            if (i < layout.boardMarks.size() && layout.boardMarks[i].contains(x, y)) { if (where) *where = layout.boardMarks[i]; return &hud.board->marks[i].button; }
        return find(hud.board->buttons, layout.boardButtons);
    }
    if (hud.inventory) {
        if (const auto* item = hudItemAt(hud, layout, x, y, where)) return &item->button;
        return find(hud.inventory->buttons, layout.inventoryButtons);
    }
    if (hud.dialog) if (const auto* found = find(hud.dialog->options, layout.dialogOptions)) return found;
    if (const auto* found = find(hud.modes, layout.modes)) return found;
    if (const auto* found = find(hud.actions, layout.actions)) return found;
    for (std::size_t i = 0; i < std::min(hud.meters.size(), layout.meterButtons.size()); ++i)
        if (const auto* found = find(hud.meters[i].buttons, layout.meterButtons[i])) return found;
    if (hud.map && !hud.map->button.id.empty() && layout.map.contains(x, y)) { if (where) *where = layout.map; return &hud.map->button; }
    return find(hud.corner, layout.corner);
}

bool hudCovers(const GameHud& hud, const GameHudLayout& layout, float x, float y) {
    if (hud.board || hud.inventory) return true;
    if (hudButtonAt(hud, layout, x, y) || (hud.info && layout.info.contains(x, y)) || (!hud.details.empty() && layout.details.contains(x, y)) || (hud.clock && layout.clock.contains(x, y)) || (hud.guide && layout.guide.contains(x, y)) || (hud.dialog && layout.dialog.contains(x, y)) || (hud.map && layout.map.contains(x, y))) return true;
    for (const auto* list : {&layout.stocks, &layout.counters, &layout.meters})
        for (const auto& rect : *list)
            if (rect.contains(x, y)) return true;
    return false;
}

const HudButton* hudButton(const GameHud& hud, const std::string& id) {
    if (hud.board) {
        for (const auto& mark : hud.board->marks) if (mark.button.id == id) return &mark.button;
        for (const auto& button : hud.board->buttons) if (button.id == id) return &button;
        return nullptr;
    }
    if (hud.inventory) {
        for (const auto& slot : hud.inventory->slots) if (slot.item && slot.item->button.id == id) return &slot.item->button;
        for (const auto& item : hud.inventory->items) if (item.button.id == id) return &item.button;
        for (const auto& button : hud.inventory->buttons) if (button.id == id) return &button;
        return nullptr;
    }
    if (hud.dialog) for (const auto& button : hud.dialog->options) if (button.id == id) return &button;
    for (const auto* list : {&hud.modes, &hud.actions, &hud.corner})
        for (const auto& button : *list)
            if (button.id == id) return &button;
    for (const auto& meter : hud.meters)
        for (const auto& button : meter.buttons)
            if (button.id == id) return &button;
    if (hud.map && !id.empty() && hud.map->button.id == id) return &hud.map->button;
    return nullptr;
}

namespace {
std::map<std::string, std::string>& shownKeys() { static std::map<std::string, std::string> all; return all; }
}
void setShownKey(const std::string& key, const std::string& shown) { shownKeys()[key] = shown; }
const std::string& shownKey(const std::string& key) {
    const auto found = shownKeys().find(key);
    return found == shownKeys().end() ? key : found->second;
}

} // namespace fuhgame::hud

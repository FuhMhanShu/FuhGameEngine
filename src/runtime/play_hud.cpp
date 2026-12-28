#include <fuhgame/runtime/play_hud.hpp>
#include <fuhgame/runtime/texts.hpp>
#include <fuhglgraphics/ui/batch2d.hpp>
#include <fuhglgraphics/ui/font.hpp>

#include <algorithm>

namespace fuhgame::runtime {
namespace ui = fuhglgraphics::ui;
using fuhgl::math::Vec4;

HudContent hudContent(const GameLogic* logic, const std::vector<std::string>& extraMessages, const std::string& restartHint) {
    HudContent content;
    if (logic) {
        content.lines = logic->hudLines();
        content.messages = logic->recentMessages();
        for (auto& message : content.messages) message = runtime::text(message);
        if (logic->outcome() != GameOutcome::Playing) {
            content.banner = runtime::text(logic->outcomeText());
            content.won = logic->outcome() == GameOutcome::Won;
            content.hint = restartHint;
            // The banner already says it; do not repeat it as a message.
            content.messages.erase(std::remove(content.messages.begin(), content.messages.end(), content.banner),
                                   content.messages.end());
        }
    }
    for (const auto& message : extraMessages) content.messages.push_back(message);
    if (content.messages.size() > 4) content.messages.erase(content.messages.begin(), content.messages.end() - 4);
    return content;
}

namespace {
struct MenuMetrics {
    float s, itemW, itemH, gap, top;
};
/// Height of a line of the credits; many lines move together.
float creditLine(const PlayMenu& menu, float s) {
    ui::Font small;
    small.scale = 2.f * s;
    return small.lineHeight() + (menu.credits().size() > 5 ? 2.f : 6.f) * s;
}
bool onList(const PlayMenu& menu) { return menu.onOptions(); }
/// A long page: the starts of a mode stand in two columns between the first and the last item, the switches of the
/// graphics page and the controls above the last one, more than 24 in three columns.
bool twoColumns(const PlayMenu& menu) { return (menu.screen() == MenuScreen::Title || onList(menu)) && menu.items().size() > 12; }
std::size_t menuLead(const PlayMenu& menu) { return onList(menu) ? 0 : 1; } ///< items above the columns
std::size_t columnCount(const PlayMenu& menu) { return onList(menu) && menu.items().size() > 24 ? 3 : 2; }
std::size_t columnRows(const PlayMenu& menu) { // all but the lead and the last item
    const std::size_t columns = columnCount(menu);
    return (menu.items().size() - menuLead(menu) - 1 + columns - 1) / columns;
}
std::size_t menuRows(const PlayMenu& menu) { return twoColumns(menu) ? menuLead(menu) + columnRows(menu) + 1 : menu.items().size(); }
MenuMetrics menuMetrics(const PlayMenu& menu, int width, int height, float scale) {
    const float s = std::max(1.f, scale);
    ui::Font font;
    font.scale = 3.f * s;
    float wide = 0.f;
    for (const auto& item : menu.items()) wide = std::max(wide, font.measure(item.label).x);
    const float itemW = std::min(float(width) - 20.f * s, std::max(280.f * s, wide + 48.f * s));
    // Many items move together, so that the last one stays above the hint at the bottom edge.
    const bool many = menuRows(menu) > 6;
    float itemH = font.lineHeight() + (many ? 11.f : 18.f) * s, gap = (many ? 6.f : 10.f) * s;
    const float count = float(menuRows(menu));
    const bool tight = float(height) * 0.32f + count * (itemH + gap) > float(height) - 24.f * s - creditLine(menu, s);
    if (menu.screen() == MenuScreen::Title || onList(menu) || tight) { // between the game's name and the hint with the credits
        const float from = float(height) * (count > 12.f ? 0.19f : count > 8.f ? 0.22f : 0.24f), to = float(height) - 24.f * s - creditLine(menu, s) * float(menu.screen() == MenuScreen::Title ? menu.credits().size() + 1 : 1);
        const float slim = std::min(1.f, (to - from) / std::max(1.f, count * (itemH + gap) - gap));
        itemH = std::max(font.lineHeight() + 1.f * s, itemH * slim);
        gap = std::max(1.f * s, gap * slim);
        const float total = count * (itemH + gap) - gap;
        return {s, itemW, itemH, gap, std::max(from, std::min((float(height) - total) * 0.5f, to - total))};
    }
    const float total = count * (itemH + gap) - gap;
    return {s, itemW, itemH, gap, std::max(float(height) * 0.32f, (float(height) - total) * 0.5f)};
}
} // namespace

std::vector<HudRect> menuItemRects(const PlayMenu& menu, int width, int height, float scale) {
    std::vector<HudRect> rects;
    if (!menu.open() || width <= 0 || height <= 0) return rects;
    const auto m = menuMetrics(menu, width, height, scale);
    const std::size_t count = menu.items().size(), rows = menuRows(menu);
    const auto rowAt = [&](std::size_t row) { return m.top + float(row) * (m.itemH + m.gap); };
    if (twoColumns(menu)) { // down the left column, then down the right one: the order of the arrow keys
        const float side = 8.f * m.s, middle = float(width) * 0.5f, columns = float(columnCount(menu));
        const float wide = std::min(m.itemW, (float(width) - (columns + 1.f) * side) / columns), left = middle - (columns * wide + (columns - 1.f) * side) * 0.5f;
        const std::size_t lead = menuLead(menu), column = columnRows(menu);
        for (std::size_t i = 0; i < count; ++i) {
            if (i < lead || i + 1 == count) rects.push_back({middle - m.itemW * 0.5f, rowAt(i + 1 == count ? rows - 1 : 0), m.itemW, m.itemH});
            else rects.push_back({left + float((i - lead) / column) * (wide + side), rowAt(lead + (i - lead) % column), wide, m.itemH});
        }
        return rects;
    }
    for (std::size_t i = 0; i < count; ++i) rects.push_back({(float(width) - m.itemW) * 0.5f, rowAt(i), m.itemW, m.itemH});
    return rects;
}

struct PlayHud::Impl {
    ui::Batch2D batch;
};

PlayHud::PlayHud() : impl_(std::make_unique<Impl>()) {}
PlayHud::~PlayHud() = default;

bool PlayHud::create() { return impl_->batch.isCreated() || impl_->batch.create(2048); }

void PlayHud::draw(const HudContent& content, int width, int height, float scale) {
    if (content.empty() || !impl_->batch.isCreated() || width <= 0 || height <= 0) return;
    scale = std::max(1.f, scale);
    auto& batch = impl_->batch;
    batch.begin(width, height, 1.f);
    ui::Font font;
    font.scale = 2.f * scale;
    const float pad = 6.f * scale, line = font.lineHeight() + 4.f * scale;
    const Vec4 panel{0.04f, 0.05f, 0.08f, 0.72f}, text{1.f, 0.97f, 0.86f, 1.f};
    float bottom = float(height) - pad;
    if (content.bar && !content.lines.empty()) {
        // One flowing text along the lower edge: the sky and the map stay free.
        ui::Font small;
        small.scale = std::max(1.f, std::floor(1.5f * scale));
        const float row = small.lineHeight() + 4.f * scale, gap = small.measure("   ").x;
        std::vector<std::string> rows{std::string()};
        for (const auto& l : content.lines) {
            if (!rows.back().empty() && small.measure(rows.back()).x + gap + small.measure(l).x > float(width) - 4.f * pad) rows.emplace_back();
            rows.back() += (rows.back().empty() ? "" : "   ") + l;
        }
        const float top = float(height) - row * float(rows.size()) - pad;
        batch.fillRect({0.f, top, float(width), float(height) - top}, panel);
        for (std::size_t i = 0; i < rows.size(); ++i) batch.text(small, rows[i], 2.f * pad, top + pad * 0.5f + row * float(i), text);
        bottom = top - pad;
    } else if (!content.lines.empty()) {
        float wide = 0.f;
        for (const auto& l : content.lines) wide = std::max(wide, font.measure(l).x);
        batch.fillRect({pad, pad, wide + 2 * pad, line * float(content.lines.size()) + pad}, panel, nullptr, {0, 0, 1, 1}, 4.f * scale);
        for (std::size_t i = 0; i < content.lines.size(); ++i)
            batch.text(font, content.lines[i], 2 * pad, pad + pad * 0.5f + line * float(i), text);
    }
    // Messages sit at the bottom centre, newest lowest, clear of the stats panel.
    float y = bottom - (line + pad) * float(content.messages.size());
    for (const auto& message : content.messages) {
        const auto size = font.measure(message);
        const float x = std::max(pad, (float(width) - size.x) * 0.5f);
        batch.fillRect({x - pad, y, size.x + 2 * pad, line + pad * 0.5f}, panel, nullptr, {0, 0, 1, 1}, 4.f * scale);
        batch.text(font, message, x, y + pad * 0.5f, text);
        y += line + pad;
    }
    if (!content.banner.empty()) {
        ui::Font big;
        big.scale = 5.f * scale;
        // Shrink a long banner until it fits the view (glyph cells are 8 px * scale wide).
        const float glyphs = float(ui::Font::toGlyphs(content.banner).size());
        if (glyphs > 0.f) big.scale = std::max(font.scale, std::min(big.scale, (float(width) - 10.f * pad) / (glyphs * 8.f)));
        const auto size = big.measure(content.banner);
        const auto hintSize = font.measure(content.hint);
        const float boxW = std::max(size.x, hintSize.x) + 6 * pad, boxH = size.y + hintSize.y + 6 * pad;
        const float x = (float(width) - boxW) * 0.5f, top = (float(height) - boxH) * 0.5f;
        const Vec4 color = content.won ? Vec4{0.14f, 0.45f, 0.2f, 0.9f} : Vec4{0.55f, 0.14f, 0.12f, 0.9f};
        batch.fillRect({x, top, boxW, boxH}, color, nullptr, {0, 0, 1, 1}, 8.f * scale);
        batch.outlineRect({x, top, boxW, boxH}, {1.f, 0.95f, 0.75f, 0.9f}, 2.f * scale, 8.f * scale);
        batch.text(big, content.banner, (float(width) - size.x) * 0.5f, top + 2 * pad, text);
        if (!content.hint.empty())
            batch.text(font, content.hint, (float(width) - hintSize.x) * 0.5f, top + 4 * pad + size.y, text);
    }
    batch.end();
}

void PlayHud::drawRain(float amount, double seconds, int width, int height) {
    if (amount <= 0.f || !impl_->batch.isCreated() || width <= 0 || height <= 0) return;
    auto& batch = impl_->batch;
    batch.begin(width, height, 1.f);
    const float s = float(height) / 540.f;
    const int drops = int(std::min(amount, 1.f) * 420.f);
    for (int i = 0; i < drops; ++i) {
        // Fixed pseudo random column, speed and start of every drop.
        const auto hash = [i](double k) { const double v = std::sin(double(i) * k) * 43758.5453; return float(v - std::floor(v)); };
        const float near = hash(12.9898), length = (9.f + 16.f * near) * s;
        const double fall = double(hash(78.233)) + seconds * double(1.1f + 0.9f * near);
        const float y = float(fall - std::floor(fall)) * (float(height) + length) - length;
        batch.fillRect({hash(39.425) * float(width), y, std::max(1.f, s), length}, {0.75f, 0.82f, 0.95f, 0.16f + 0.24f * near});
    }
    batch.end();
}

void PlayHud::drawMenu(const PlayMenu& menu, int width, int height, float scale) {
    if (!menu.open() || !impl_->batch.isCreated() || width <= 0 || height <= 0) return;
    const auto m = menuMetrics(menu, width, height, scale);
    const float s = m.s;
    auto& batch = impl_->batch;
    batch.begin(width, height, 1.f);
    const bool title = menu.screen() == MenuScreen::Title;
    batch.fillRect({0.f, 0.f, float(width), float(height)},
                   title ? Vec4{0.03f, 0.04f, 0.07f, 0.86f} : Vec4{0.03f, 0.04f, 0.07f, 0.62f});
    const Vec4 text{1.f, 0.97f, 0.86f, 1.f}, dim{0.55f, 0.56f, 0.6f, 1.f}, accent{0.98f, 0.78f, 0.36f, 1.f};
    // Title: as big as fits.
    ui::Font big;
    big.scale = (title ? 7.f : 5.f) * s;
    const float glyphs = float(ui::Font::toGlyphs(menu.title()).size());
    if (glyphs > 0.f) big.scale = std::max(2.f * s, std::min(big.scale, (float(width) - 40.f * s) / (glyphs * 8.f)));
    const auto titleSize = big.measure(menu.title());
    const float titleY = std::max(12.f * s, m.top - titleSize.y - (title ? 56.f : 36.f) * s);
    batch.text(big, menu.title(), (float(width) - titleSize.x) * 0.5f, titleY, accent);
    ui::Font font;
    font.scale = 3.f * s;
    const auto rects = menuItemRects(menu, width, height, scale);
    for (std::size_t i = 0; i < rects.size(); ++i) {
        const auto& item = menu.items()[i];
        const auto& r = rects[i];
        const bool chosen = int(i) == menu.selected();
        const Vec4 fill = chosen ? Vec4{0.16f, 0.42f, 0.42f, 0.95f} : Vec4{0.1f, 0.12f, 0.17f, 0.92f};
        batch.fillRect({r.x, r.y, r.w, r.h}, fill, nullptr, {0, 0, 1, 1}, 6.f * s);
        if (chosen) batch.outlineRect({r.x, r.y, r.w, r.h}, accent, 2.f * s, 6.f * s);
        auto font = big; // shrinks until it fits its item
        for (font.scale = 3.f * s; font.scale > s && font.measure(item.label).x > r.w - 8.f * s;) font.scale *= 0.95f;
        const auto size = font.measure(item.label);
        batch.text(font, item.label, r.x + (r.w - size.x) * 0.5f, r.y + (r.h - size.y) * 0.5f, item.enabled ? text : dim);
    }
    ui::Font small;
    small.scale = 2.f * s;
    float y = rects.empty() ? m.top : rects.back().y + rects.back().h + 18.f * s;
    if (const auto notice = menu.notice().empty() ? menu.help() : menu.notice(); !notice.empty()) {
        const auto size = small.measure(notice);
        batch.text(small, notice, (float(width) - size.x) * 0.5f, y, accent);
    }
    const std::string hint = menu.assigning() >= 0 ? runtime::text("engine.hint.waiting") : menu.onControlsPage() ? runtime::text("engine.hint.controls") : menu.onGraphicsPage() || menu.onComfortPage() ? runtime::text("engine.hint.switches") : menu.onOptions() ? runtime::text("engine.hint.page") : title ? runtime::text("engine.hint.title") : runtime::text("engine.hint.pause");
    const auto credits = menu.credits();
    const float line = creditLine(menu, s);
    y = float(height) - 14.f * s - line * float(title ? credits.size() + 1 : 1);
    const auto hintSize = small.measure(hint);
    batch.text(small, hint, (float(width) - hintSize.x) * 0.5f, y, dim);
    if (title)
        for (const auto& credit : credits) {
            y += line;
            const auto size = small.measure(credit);
            batch.text(small, credit, (float(width) - size.x) * 0.5f, y, text);
        }
    batch.end();
}

} // namespace fuhgame::runtime

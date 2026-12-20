#include <fuhgame/runtime/play_hud.hpp>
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
        if (logic->outcome() != GameOutcome::Playing) {
            content.banner = logic->outcomeText();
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
    if (!content.lines.empty()) {
        float wide = 0.f;
        for (const auto& l : content.lines) wide = std::max(wide, font.measure(l).x);
        batch.fillRect({pad, pad, wide + 2 * pad, line * float(content.lines.size()) + pad}, panel, nullptr, {0, 0, 1, 1}, 4.f * scale);
        for (std::size_t i = 0; i < content.lines.size(); ++i)
            batch.text(font, content.lines[i], 2 * pad, pad + pad * 0.5f + line * float(i), text);
    }
    // Messages sit at the bottom centre, newest lowest, clear of the stats panel.
    float y = float(height) - pad - (line + pad) * float(content.messages.size());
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

} // namespace fuhgame::runtime

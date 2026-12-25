#pragma once

// Editor-local visual language. Existing FuhGlGraphics widgets keep their
// behavior, focus, callbacks, hit testing and bitmap font. Only their paint and
// layout are specialized here, so changes never affect game/runtime UI.
#include <fuhglgraphics/ui/widgets.hpp>
#include <fuhglgraphics/ui/ui_root.hpp>

#include <algorithm>
#include <cmath>
#include <sstream>
#include <vector>

namespace editor_style {
namespace ui = fuhglgraphics::ui;
using fuhgl::math::Vec4;

inline constexpr Vec4 canvas{0.055f, 0.079f, 0.11f, 1.f};
inline constexpr Vec4 buttonFill{0.13f, 0.20f, 0.27f, 1.f};
inline constexpr Vec4 primaryFill{0.12f, 0.32f, 0.33f, 1.f};
inline constexpr Vec4 dangerFill{0.28f, 0.16f, 0.20f, 1.f};
inline constexpr Vec4 mutedText{0.60f, 0.70f, 0.75f, 1.f};

inline ui::Theme theme() {
    ui::Theme t;
    t.windowBg = canvas;
    t.panelBg = {0.09f, 0.135f, 0.18f, 1.f};
    t.titleBarBg = {0.13f, 0.19f, 0.25f, 1.f};
    t.controlBg = {0.065f, 0.103f, 0.145f, 1.f}; // recessed text fields and lists
    t.controlHover = {0.17f, 0.27f, 0.34f, 1.f};
    t.controlPressed = {0.075f, 0.16f, 0.21f, 1.f};
    t.controlDisabled = {0.095f, 0.13f, 0.17f, 1.f};
    t.text = {0.87f, 0.93f, 0.95f, 1.f};
    t.textDisabled = {0.46f, 0.54f, 0.60f, 1.f};
    t.placeholder = mutedText;
    t.border = {0.20f, 0.29f, 0.36f, 1.f};
    t.accent = {0.34f, 0.82f, 0.74f, 1.f};
    t.selection = {0.13f, 0.33f, 0.37f, 1.f};
    t.checkMark = canvas;
    t.itemHover = {0.34f, 0.82f, 0.74f, 0.12f};
    t.scrollbar = {0.50f, 0.67f, 0.70f, 0.65f};
    t.tooltipBg = {0.10f, 0.16f, 0.21f, 0.98f};
    t.tooltipText = t.text;
    t.cornerRadius = 3.f;
    t.borderWidth = 0.85f;
    t.scrollbarWidth = 6.f;
    t.fontScale = 1.35f;
    return t;
}

/// The UI's global framebuffer scale remains uniform. Readability gets a
/// bounded additional boost in compact windows and in enlarged work areas.
/// Never stretch bitmap glyphs differently along each axis.
inline float typography(float reference, float uiScale, float horizontal = 1.f, float vertical = 1.f) {
    const float space = std::clamp(std::sqrt(std::max(0.01f, horizontal * vertical)), 0.95f, 1.27f);
    const float compact = std::clamp(1.f / std::sqrt(std::max(0.05f, uiScale)), 1.f, 1.20f);
    return reference * 1.13f * space * compact;
}

/// Scale to fit a single-line caption, without changing its hit rectangle.
inline ui::Font fitFont(float desired, const std::string& caption, float width, float height, float minimum = 0.8f) {
    const auto size = ui::Font{1.f}.measure(caption);
    const float fitWidth = size.x > 0.f ? width / size.x : desired;
    const float fitHeight = size.y > 0.f ? height / size.y : desired;
    return ui::Font{std::max(minimum, std::min({desired, fitWidth, fitHeight}))};
}

/// Display an ellipsis instead of painting a long UTF-8 name over its neighbor.
/// The original string remains in the widget/model (and in tooltips/MCP).
inline std::string ellipsis(const std::string& text, const ui::Font& font, float width) {
    auto glyphs = ui::Font::toGlyphs(text);
    const auto cells = static_cast<std::size_t>(std::max(0.f, std::floor(width / font.cell())));
    if (glyphs.size() <= cells) return glyphs;
    if (cells <= 3) return std::string(cells, '.');
    return glyphs.substr(0, cells - 3) + "...";
}

class Label : public ui::Label {
public:
    void render(ui::Batch2D& batch, const ui::Theme& th, float ox, float oy) const override {
        const ui::Rect r{ox + rect.x, oy + rect.y, rect.w, rect.h};
        if (r.w <= 0.f || r.h <= 0.f) return;
        auto f = font();
        std::vector<std::string> lines;
        if (wrap) lines = f.wrap(text.get(), r.w);
        else {
            // Fit ordinary captions modestly; unusually long names get ellipsis.
            f = fitFont(f.scale, text.get(), r.w, r.h, std::max(0.8f, f.scale * 0.75f));
            std::istringstream input(ui::Font::toGlyphs(text.get()));
            for (std::string line; std::getline(input, line);) lines.push_back(std::move(line));
        }
        if (lines.empty()) return;
        // Wrapped text gets leading; the bitmap font's line height is the bare cell.
        const float pitch = wrap ? f.lineHeight() * 1.6f : f.lineHeight();
        const auto maximumLines = static_cast<std::size_t>(std::max(1.f, std::floor(r.h / pitch)));
        if (lines.size() > maximumLines) {
            lines.resize(maximumLines);
            lines.back() += "...";
        }
        batch.pushScissor(r);
        float y = wrap ? r.y : r.y + (r.h - f.lineHeight() * static_cast<float>(lines.size())) * 0.5f;
        const Vec4 ink = color.w > 0.f ? color : (enabled ? th.text : th.textDisabled);
        for (const auto& line : lines) {
            const auto clipped = ellipsis(line, f, r.w);
            const float width = f.measure(clipped).x;
            const float x = align == Align::Center ? r.x + (r.w - width) * 0.5f :
                            align == Align::Right ? r.right() - width : r.x;
            batch.text(f, clipped, x, y, ink);
            y += pitch;
        }
        batch.popScissor();
    }
};

enum class ButtonRole { Normal, Primary, Danger, Tab, Section };

class Button : public ui::Button {
public:
    ButtonRole role = ButtonRole::Normal;
    bool active = false; // tab selection, independent of keyboard focus
    void render(ui::Batch2D& batch, const ui::Theme& th, float ox, float oy) const override {
        const ui::Rect r{ox + rect.x, oy + rect.y, rect.w, rect.h};
        Vec4 fill = role == ButtonRole::Primary ? primaryFill : role == ButtonRole::Danger ? dangerFill : buttonFill;
        if (role == ButtonRole::Tab) fill = active ? th.selection : th.panelBg;
        if (role == ButtonRole::Section) fill = active ? th.selection : th.titleBarBg;
        if (!enabled) fill = th.controlDisabled;
        else if (pressed) fill = th.controlPressed;
        else if (hovered) fill = th.controlHover;
        const Vec4 stroke = enabled && (focused || active || role == ButtonRole::Primary) ? th.accent : th.border;
        batch.fillRect(r, fill, nullptr, {}, th.cornerRadius);
        batch.outlineRect(r, stroke, focused ? 1.4f : th.borderWidth, th.cornerRadius);
        if (role == ButtonRole::Tab && active)
            batch.fillRect({r.x+2.f, r.bottom()-2.5f, r.w-4.f, 2.f}, th.accent);
        if (role == ButtonRole::Section) {
            // Tool box page header: a pixel triangle (right = closed, down = open), then the title left-aligned.
            const float size = std::max(4.f, std::min(r.h * 0.3f, 9.f));
            const float tx = r.x + 9.f, ty = r.y + (r.h - size) * 0.5f;
            const Vec4 ink = active ? th.accent : (enabled ? th.text : th.textDisabled);
            const int rows = std::max(2, int(size));
            for (int i = 0; i < rows; ++i) {
                const float t = float(i) / float(rows - 1);
                if (active) batch.fillRect({tx + size * 0.5f * t, ty + size * 0.6f * t, std::max(1.f, size * (1.f - t)), 1.f}, ink);
                else batch.fillRect({tx, ty + size * t, std::max(1.f, size * 0.6f * (1.f - std::abs(2.f * t - 1.f))), 1.f}, ink);
            }
            const float textX = tx + size + 8.f;
            const auto f = fitFont(effectiveFontScale(), text.get(), r.right()-textX-6.f, r.h-6.f);
            const auto caption = ellipsis(text.get(), f, r.right()-textX-6.f);
            batch.pushScissor(r.inset(2.f));
            batch.text(f, caption, textX, r.y + (r.h-f.lineHeight())*0.5f, active ? th.accent : (enabled ? th.text : th.textDisabled));
            batch.popScissor();
            return;
        }
        const auto f = fitFont(effectiveFontScale(), text.get(), r.w-8.f, r.h-6.f);
        const auto caption = ellipsis(text.get(), f, r.w-8.f);
        const auto metrics = f.measure(caption);
        batch.pushScissor(r.inset(2.f));
        batch.text(f, caption, r.x + (r.w-metrics.x)*0.5f, r.y + (r.h-metrics.y)*0.5f + (pressed ? 1.f : 0.f),
                   enabled ? th.text : th.textDisabled);
        batch.popScissor();
    }
};

inline ButtonRole roleFor(const std::string& caption) {
    if (caption == "Spielen" || caption == "Speichern" || caption == "Übernehmen" || caption == "Erzeugen" ||
        caption == "Raum ändern" || caption == "Anlegen und öffnen" || caption == "Öffnen" || caption == "Hinzufügen")
        return ButtonRole::Primary;
    if (caption == "Löschen" || caption == "Entfernen") return ButtonRole::Danger;
    return ButtonRole::Normal;
}

class Panel : public ui::Panel {
public:
    bool accentTitle = false;
    void render(ui::Batch2D& batch, const ui::Theme& th, float ox, float oy) const override {
        const ui::Rect r{ox + rect.x, oy + rect.y, rect.w, rect.h};
        batch.fillRect(r, th.panelBg, nullptr, {}, th.cornerRadius);
        if (!title.empty()) {
            const ui::Rect bar{r.x, r.y, r.w, titleBarHeight};
            batch.pushScissor(bar);
            batch.fillRect(r, th.titleBarBg, nullptr, {}, th.cornerRadius);
            if (accentTitle) batch.fillRect({r.x+1.f,r.y+4.f,2.f,titleBarHeight-8.f},th.accent);
            const auto f = fitFont(effectiveFontScale(), title, r.w-2*padding, titleBarHeight-4.f);
            const auto caption = ellipsis(title, f, r.w-2*padding);
            batch.text(f, caption, r.x+padding, r.y+(titleBarHeight-f.lineHeight())*0.5f,
                       accentTitle ? th.accent : th.text);
            batch.popScissor();
            batch.fillRect({r.x+1.f,r.y+titleBarHeight,r.w-2.f,1.f},th.border);
        }
        renderChildren(batch, th, r);
        batch.outlineRect(r, th.border, th.borderWidth, th.cornerRadius);
    }
};

/// Keep popups on-screen at every window size. The inherited ComboBox uses this
/// same virtual rectangle for rendering, mouse selection and wheel scrolling.
class ComboBox : public ui::ComboBox {
public:
    ui::Rect popupRect() const override {
        auto popup = ui::ComboBox::popupRect();
        const ui::Widget* root = this;
        while (root->parent) root = root->parent;
        const auto bounds = root->abs;
        if (bounds.w <= 0.f || bounds.h <= 0.f) return popup;
        float preferredWidth = popup.w;
        for (const auto& item : items) preferredWidth = std::max(preferredWidth, font().measure(item).x + 14.f);
        popup.w = std::min(bounds.w, preferredWidth);
        popup.x = std::clamp(popup.x, bounds.x, bounds.right()-popup.w);
        if (popup.bottom() > bounds.bottom()) popup.y = std::max(bounds.y, abs.y-popup.h-2.f);
        popup.h = std::min(popup.h, bounds.h);
        popup.y = std::clamp(popup.y, bounds.y, bounds.bottom()-popup.h);
        return popup;
    }
};

/// A reference-layout strategy for the editor's existing authored panels.
/// Capture once after construction, then rederive every rectangle and metric
/// from the original values. No cumulative drift when growing and shrinking.
/// Internal controls, labels, list rows and text resize together; the same UI
/// tree is used by GL rendering and hit tests, including during native events.
class ReferenceLayout : public ui::Layout {
public:
    ReferenceLayout(ui::Container& container, const ui::UiRoot& root, float verticalLimit = 1.4f, bool stretchLastList = false)
        : root_(root), verticalLimit_(verticalLimit), stretchLastList_(stretchLastList) {
        const auto area = container.contentArea(container.rect);
        referenceWidth_ = std::max(1.f, area.w);
        referenceHeight_ = std::max(1.f, area.h);
        for (auto& child : container.children) {
            const float referenceFont = child->fontScale > 0.f ? child->fontScale : 1.25f;
            float rowHeight = 0.f;
            if (auto* list = dynamic_cast<ui::ListBox*>(child.get())) rowHeight = list->itemHeight;
            if (auto* combo = dynamic_cast<ui::ComboBox*>(child.get())) rowHeight = combo->itemHeight;
            children_.push_back({child.get(), child->rect, referenceFont, rowHeight});
            // Include the complete original design even if a legacy widget was
            // a few pixels outside the panel's padded content rectangle.
            referenceWidth_ = std::max(referenceWidth_, child->rect.right());
            referenceHeight_ = std::max(referenceHeight_, child->rect.bottom());
        }
    }
    void arrange(ui::Container&, ui::Rect area) override {
        if (area.w == previousWidth_ && area.h == previousHeight_ && root_.scale == previousScale_) return;
        previousWidth_ = area.w; previousHeight_ = area.h; previousScale_ = root_.scale;
        const float sx = std::max(0.f, area.w/referenceWidth_);
        const float sy = std::max(0.f, std::min(verticalLimit_, area.h/referenceHeight_));
        for (const auto& state : children_) {
            auto& w = *state.widget;
            const auto r = state.rect;
            w.rect = {r.x*sx, r.y*sy, r.w*sx, r.h*sy};
            w.fontScale = typography(state.fontScale, root_.scale, sx, sy);
            if (auto* checkbox = dynamic_cast<ui::Checkbox*>(&w))
                w.fontScale = fitFont(w.fontScale, checkbox->label, w.rect.w-20.f, w.rect.h-4.f).scale;
            else if (!dynamic_cast<ui::ListBox*>(&w) && !dynamic_cast<ui::Label*>(&w))
                w.fontScale = std::min(w.fontScale, std::max(0.8f, (w.rect.h-6.f)/8.f));
            if (auto* list = dynamic_cast<ui::ListBox*>(&w)) {
                // Extra vertical space belongs to the scrolling surface, not
                // to oversized rows. This preserves a compact item density.
                if (stretchLastList_ && state.widget == children_.back().widget)
                    w.rect.h = std::max(w.rect.h, area.h - w.rect.y - (referenceHeight_ - r.bottom()) * sy);
                const float newHeight = std::max(state.rowHeight*sy, w.fontScale*8.f+7.f);
                list->scroll = std::clamp(list->scroll*newHeight/list->itemHeight, 0.f,
                                           std::max(0.f, newHeight*float(list->items.size())-w.rect.h));
                list->itemHeight = newHeight;
            }
            if (auto* combo = dynamic_cast<ui::ComboBox*>(&w)) {
                const float newHeight = std::max(state.rowHeight*sy, w.fontScale*8.f+7.f);
                const bool open = combo->isOpen();
                combo->itemHeight = newHeight;
                if (open) combo->setOpen(true); // preserve selection visibility after a resize
            }
        }
    }
private:
    struct State { ui::Widget* widget; ui::Rect rect; float fontScale, rowHeight; };
    const ui::UiRoot& root_;
    float verticalLimit_, referenceWidth_, referenceHeight_;
    bool stretchLastList_;
    float previousWidth_ = -1.f, previousHeight_ = -1.f, previousScale_ = -1.f;
    std::vector<State> children_;
};

/// A column of pages like Qt's QToolBox: one header per page, stacked; the open
/// page fills the space between its header and the next one. Headers are real
/// buttons (role Section: click, tooltip, keyboard focus and --click work), so
/// every title is shown in full instead of crowding a row of tabs. Each page is
/// a ScrollArea: its panels get at least `minPageHeight` and scroll when the
/// window is too low. The owner reacts to header clicks (Button::clicked) and
/// calls setCurrent().
class ToolBox : public ui::Container {
public:
    float headerHeight = 26.f, spacing = 3.f, minPageHeight = 460.f;
    ToolBox() { padding = 0.f; setLayout(std::make_unique<Arrange>(*this)); }
    /// `header` must be a child of this tool box. Returns the page's container.
    ui::ScrollArea& addPage(Button& header) {
        auto& area = add<PageArea>(*this);
        area.padding = 0.f;
        area.setLayout(std::make_unique<Fill>(*this));
        header.role = ButtonRole::Section;
        pages_.push_back({&header, &area});
        setCurrent(current_ < 0 ? 0 : current_);
        return area;
    }
    void setCurrent(int index) {
        if (index < 0 || index >= int(pages_.size())) return;
        if (index != current_ && current_ >= 0 && current_ < int(pages_.size())) pages_[std::size_t(index)].area->scrollY = 0.f;
        current_ = index;
        for (std::size_t i = 0; i < pages_.size(); ++i) {
            pages_[i].header->active = int(i) == index;
            pages_[i].area->visible = int(i) == index;
        }
    }
    int current() const noexcept { return current_; }
    std::size_t count() const noexcept { return pages_.size(); }
    ui::ScrollArea& page(std::size_t index) { return *pages_[index].area; }
    Button& header(std::size_t index) { return *pages_[index].header; }
private:
    struct Page { Button* header; ui::ScrollArea* area; };
    /// Gives the scrollbar strip back to the panels while the page needs no scrolling
    /// (decided by height only, so the width cannot feed back into the layout).
    struct PageArea : ui::ScrollArea {
        const ToolBox& box;
        explicit PageArea(const ToolBox& owner) : box(owner) {}
        ui::Rect contentArea(const ui::Rect& r) const override {
            auto area = ui::ScrollArea::contentArea(r);
            if (area.h >= box.minPageHeight) area.w = r.w - 2.f * padding;
            return area;
        }
    };
    /// Headers above the open page at the top, the rest at the bottom.
    struct Arrange : ui::Layout {
        ToolBox& box;
        explicit Arrange(ToolBox& owner) : box(owner) {}
        void arrange(ui::Container&, ui::Rect area) override {
            const std::size_t n = box.pages_.size();
            // In a low window the headers get slimmer, so that the open page keeps room for its lists.
            const float slim = std::clamp(area.h * .4f / float(std::max<std::size_t>(n, 1)) - box.spacing, 18.f, box.headerHeight);
            const float headers = float(n) * (slim + box.spacing);
            const float pageHeight = std::max(0.f, area.h - headers);
            float y = 0.f;
            for (std::size_t i = 0; i < n; ++i) {
                box.pages_[i].header->rect = {0.f, y, area.w, slim};
                y += slim + box.spacing;
                if (int(i) == box.current_) {
                    box.pages_[i].area->rect = {0.f, y, area.w, pageHeight};
                    y += pageHeight;
                }
            }
        }
    };
    /// Every panel of a page covers the page, at least minPageHeight tall.
    struct Fill : ui::Layout {
        ToolBox& box;
        explicit Fill(ToolBox& owner) : box(owner) {}
        void arrange(ui::Container& page, ui::Rect area) override {
            for (auto& child : page.children) child->rect = {0.f, 0.f, area.w, std::max(area.h, box.minPageHeight)};
        }
    };
    std::vector<Page> pages_;
    int current_ = -1;
};

inline void adaptPanel(ui::Panel& panel, const ui::UiRoot& root, float verticalLimit = 1.4f, bool stretchLastList = false) {
    panel.setLayout(std::make_unique<ReferenceLayout>(panel, root, verticalLimit, stretchLastList));
}

} // namespace editor_style

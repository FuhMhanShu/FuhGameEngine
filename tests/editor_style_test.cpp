// Exercise the editor's visual/layout strategy without needing an OpenGL context.
#include "../tools/editor/retro_style.hpp"
#include "../tools/editor/window_layout.hpp"

#include <cmath>
#include <iostream>

namespace style = editor_style;
namespace ui = fuhglgraphics::ui;
namespace ew = editor_window;

#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << "Failed at line " << __LINE__ << ": " << #condition << '\n'; return 1; } } while (false)

bool near(float a, float b) { return std::abs(a-b) < 0.01f; }

int main() {
    // Smaller UI scale gets a limited readability boost; wider panels can
    // display larger text without distorting the square bitmap glyphs.
    CHECK(style::typography(1.f, .65f) > style::typography(1.f, 1.f));
    CHECK(style::typography(1.f, 1.f, 1.5f, 1.3f) > style::typography(1.f, 1.f));
    CHECK(near(style::typography(1.f, 1.f, 2.f, 2.f), style::typography(1.f, 1.f, 10.f, 10.f)));
    const auto fitted = style::fitFont(2.f, "Übernehmen", 100.f, 20.f);
    CHECK(fitted.measure("Übernehmen").x <= 100.01f);
    CHECK(style::ellipsis("abcdefghijklmn", ui::Font{1.f}, 64.f) == "abcde...");
    CHECK(style::ellipsis("Räume", ui::Font{1.f}, 40.f).size() == 5);

    ui::UiRoot root;
    root.theme = style::theme();
    auto& panel = root.root.add<style::Panel>();
    panel.rect = {12, 68, 250, 262};
    panel.padding = 8; panel.title = "SZENE"; panel.titleBarHeight = 24;
    auto& button = panel.add<style::Button>();
    button.rect = {0, 0, 234, 28}; button.fontScale = 1.f;
    auto& list = panel.add<ui::ListBox>();
    list.rect = {0, 34, 234, 188}; list.itemHeight = 24; list.fontScale = 1.f;
    list.items.assign(100, "Item");
    style::adaptPanel(panel, root, 1.3f, true);
    int clicks = 0;
    button.clicked.connect([&] { ++clicks; });

    // Drive the same adapter as the native editor, so the visual and
    // interactive bounds are tested in the same resize event batch.
    ew::Pointer pointer;
    ew::Input input(root, pointer, [&] { panel.rect = ew::ShellLayout(root).scene(); });
    CHECK(input.synchronize({1120,720,1120,720}));
    const auto original = button.rect;
    const auto originalHeight = list.rect.h;
    const auto originalFont = button.fontScale;
    const auto originalRowHeight = list.itemHeight;
    list.scroll = 4.f * list.itemHeight;
    CHECK(input.synchronize({1600, 1000, 1600, 1000}));
    // This viewport is close to the reference aspect, so test explicitly
    // wide and tall layouts as well.
    CHECK(input.synchronize({1600,720,1600,720}));
    CHECK(button.rect.w > original.w && button.fontScale > originalFont);
    CHECK(near(list.scroll/list.itemHeight, 4.f));
    const auto click = [&] {
        input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Press);
        input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Release);
    };
    input.move(button.abs.right()-4.f, button.abs.y+8.f);
    click();
    CHECK(clicks == 1);
    CHECK(input.synchronize({900,1000,900,1000}));
    CHECK(list.rect.h > originalHeight*1.6f);
    CHECK(list.itemHeight <= originalRowHeight*1.3f + .01f);
    CHECK(list.abs.bottom() <= panel.abs.bottom());
    CHECK(input.synchronize({800,480,800,480}));
    CHECK(button.fontScale > originalFont);
    for (int i = 0; i < 10; ++i) {
        CHECK(input.synchronize({1600,720,1600,720}));
        CHECK(input.synchronize({900,1000,900,1000}));
        CHECK(input.synchronize({1120,720,1120,720}));
    }
    CHECK(near(button.rect.w, original.w) && near(button.rect.h, original.h));
    CHECK(near(button.fontScale, originalFont));
    CHECK(near(list.rect.h, originalHeight) && near(list.itemHeight, originalRowHeight));
    CHECK(near(list.scroll/list.itemHeight, 4.f));

    // A long dropdown near the bottom/right edge must be fully accessible
    // and use the exact same popup rectangle for drawing and hit testing.
    auto& combo = root.root.add<style::ComboBox>();
    combo.rect = {1040, 680, 70, 28};
    combo.items = {"Kurz", "Ein sehr langer Eintrag", "Noch ein Eintrag"};
    root.layout();
    input.move(1070, 694);
    click();
    CHECK(combo.isOpen());
    const auto popup = combo.popupRect();
    CHECK(popup.w > combo.rect.w && popup.right() <= root.logicalWidth());
    CHECK(popup.y >= 0.f && popup.bottom() <= combo.abs.y);
    input.move(popup.x+6.f, popup.y+2.f+combo.itemHeight*1.5f);
    click();
    CHECK(combo.selected.get() == 1 && !combo.isOpen());

    std::cout << "Editor typography, bounded rows, repeated resize, popup and click mapping passed\n";
}

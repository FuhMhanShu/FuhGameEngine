// No GL context required: exercise the exact input adapter used by both live
// editor screens, including native (window) vs framebuffer vs UI units.
#include "../tools/editor/window_layout.hpp"
#include <fuhglgraphics/ui/widgets.hpp>

#include <cmath>
#include <iostream>

namespace ew = editor_window;
namespace ui = fuhglgraphics::ui;

// Unlike assert(), CHECK stays active in the Release builds used by CI.
#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << "Failed at line " << __LINE__ << ": " << #condition << '\n'; return 1; } } while (false)

bool near(float a, float b) { return std::abs(a - b) < 0.01f; }

struct WheelProbe : ui::Widget {
    int wheels = 0;
    bool onEvent(const ui::Event& event) override {
        if (event.type == ui::EventType::Wheel) { ++wheels; return true; }
        return false;
    }
};

int main() {
    ui::UiRoot root;
    auto& button = root.root.add<ui::Button>();
    auto& wheel = root.root.add<WheelProbe>();
    int clicks = 0;
    button.clicked.connect([&] { ++clicks; });
    ew::Pointer pointer;
    ew::Input input(root, pointer, [&] {
        const ew::ShellLayout layout(root);
        button.rect = {layout.inspector().x, 20, 100, 34};
        wheel.rect = {20, 100, 200, 200};
    });
    const auto click = [&] {
        input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Press);
        input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Release);
    };
    CHECK(input.synchronize({1120, 720, 1120, 720}));
    input.move(875, 35);
    CHECK(root.hovered() == &button);
    click();
    CHECK(clicks == 1);

    // Resize and click in the same event batch, *without* another cursor move.
    // The old cursor is not over the right-anchored button anymore.
    CHECK(input.synchronize({1600, 720, 1600, 720}));
    CHECK(root.hovered() != &button);
    click();
    CHECK(clicks == 1);
    input.move(ew::ShellLayout(root).inspector().x + 50.f, 35);
    CHECK(root.hovered() == &button);
    click();
    CHECK(clicks == 2);

    // Window shrinks in screen units, while HiDPI doubles its pixel density.
    CHECK(input.synchronize({560, 360, 1120, 720}));
    CHECK(near(root.scale, 1.f));
    input.move(437.5, 17.5);
    CHECK(root.hovered() == &button);
    click();
    CHECK(clicks == 3);
    input.move(60, 70); // logical (120, 140), inside probe
    input.scroll(0, -1);
    CHECK(wheel.wheels == 1);

    // Change the ratio under a stationary mouse; wheel must not use stale coords.
    CHECK(input.synchronize({1120, 720, 2240, 1440}));
    CHECK(near(root.scale, 2.f));
    CHECK(root.hovered() != &wheel); // logical (60, 70), outside probe
    input.scroll(0, 1);
    CHECK(wheel.wheels == 1);
    input.move(60, 120);
    input.scroll(0, 1);
    CHECK(wheel.wheels == 2);
    input.move(875, 35);
    input.mouseButton(fuhgl::MouseButton::Left, fuhgl::Action::Press);
    CHECK(root.captured() == &button && button.pressed);
    CHECK(!input.synchronize({0, 0, 0, 0}));
    CHECK(!root.captured() && !button.pressed && clicks == 3);
    click();
    CHECK(clicks == 3);
    CHECK(input.synchronize({1120, 720, 1120, 720}));
    CHECK(root.hovered() == &button);
    click();
    CHECK(clicks == 4);

    // The start screen -> main editor transition retains raw pointer position.
    ui::UiRoot nextRoot;
    auto& nextButton = nextRoot.root.add<ui::Button>();
    nextButton.rect = {826, 20, 100, 34};
    ew::Input nextInput(nextRoot, pointer, [] {});
    CHECK(nextInput.synchronize({1120, 720, 1120, 720}));
    CHECK(nextRoot.hovered() == &nextButton);

    // Both dimensions remain at least the baseline; surplus grows the content,
    // keeping panels disjoint and the inspector and console inside the root.
    const ew::Geometry sizes[] = {{800, 450, 800, 450}, {1600, 900, 1600, 900},
                                  {700, 1000, 1400, 2000}, {1000, 700, 2000, 1050},
                                  {1120, 720, 2240, 1440}, {1, 1, 1, 1}};
    for (const auto& geometry : sizes) {
        geometry.apply(root);
        const ew::ShellLayout layout(root);
        CHECK(root.logicalWidth() >= 1119.99f && root.logicalHeight() >= 719.99f);
        CHECK(near(layout.scene().bottom() + 8, layout.assets().y));
        CHECK(near(layout.assets().right() + 8, layout.view().x));
        CHECK(near(layout.view().right() + 8, layout.inspector().x));
        CHECK(near(layout.view().bottom() + 8, layout.console().y));
        CHECK(near(layout.inspector().right() + 12, root.logicalWidth()));
        CHECK(near(layout.console().bottom() + 10, root.logicalHeight()));
        CHECK(near(geometry.windowWidth * geometry.pointerScaleX(), root.logicalWidth()));
        CHECK(near(geometry.windowHeight * geometry.pointerScaleY(), root.logicalHeight()));
    }
    // A tall viewport keeps the same horizontal field of view, while a wider
    // viewport keeps the baseline vertical field and adds horizontal space.
    constexpr float referenceFov = 0.8f;
    constexpr float referenceAspect = float(ew::designViewWidth) / ew::designViewHeight;
    CHECK(near(ew::fitVerticalFov(referenceFov, referenceAspect), referenceFov));
    CHECK(near(ew::fitVerticalFov(referenceFov, 2.f), referenceFov));
    CHECK(near(std::tan(ew::fitVerticalFov(referenceFov, 0.5f) * 0.5f) * 0.5f,
               std::tan(referenceFov * 0.5f) * referenceAspect));
    std::cout << "Editor resize, viewport layout, stationary cursor, HiDPI and minimize/restore passed\n";
}

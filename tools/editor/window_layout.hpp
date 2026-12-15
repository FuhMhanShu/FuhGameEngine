#pragma once

// Shared geometry and input adapter for both editor screens. Kept in the
// tool (rather than the engine API) because 1120 x 720 is an editor design size.
#include <fuhglgraphics/ui/window_input.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <utility>

namespace editor_window {
namespace ui = fuhglgraphics::ui;
constexpr int designWidth = 1120;
constexpr int designHeight = 720;
constexpr int designViewWidth = 532;
constexpr int designViewHeight = 501;

/// Maintain the reference horizontal framing in tall/narrow viewports while
/// allowing extra horizontal view in wide windows. Do not stretch the image.
inline float fitVerticalFov(float referenceFov, float aspect) {
    constexpr float referenceAspect = float(designViewWidth) / designViewHeight;
    if (aspect >= referenceAspect) return referenceFov;
    // Limit extreme aspect ratios to a finite, non-singular perspective.
    return std::min(3.f, 2.f * std::atan(std::tan(referenceFov * 0.5f) * referenceAspect / aspect));
}

/// Native mouse events are in window units; rendering is in framebuffer pixels;
/// widgets and hit tests use logical units. All three are explicitly distinct.
struct Geometry {
    int windowWidth = 0, windowHeight = 0;
    int framebufferWidth = 0, framebufferHeight = 0;

    bool valid() const {
        return windowWidth > 0 && windowHeight > 0 && framebufferWidth > 0 && framebufferHeight > 0;
    }
    bool operator==(const Geometry& other) const {
        return windowWidth == other.windowWidth && windowHeight == other.windowHeight &&
               framebufferWidth == other.framebufferWidth && framebufferHeight == other.framebufferHeight;
    }
    // Keep the entire reference interface visible, even in narrow windows.
    // Extra logical space is allocated to flexible panels instead of stretching widgets.
    float scale() const {
        return std::min(float(framebufferWidth) / designWidth, float(framebufferHeight) / designHeight);
    }
    float pointerScaleX() const { return float(framebufferWidth) / windowWidth / scale(); }
    float pointerScaleY() const { return float(framebufferHeight) / windowHeight / scale(); }
    void apply(ui::UiRoot& root) const {
        root.scale = scale();
        root.setSize(framebufferWidth, framebufferHeight);
    }
    static Geometry from(const fuhgl::Window& window) {
        return {window.width(), window.height(), window.framebufferWidth(), window.framebufferHeight()};
    }
};

/// Shared raw position survives the transition from start page to editor.
/// Never invent a position before the native backend delivers its first event.
using Pointer = std::optional<std::pair<double, double>>;

/// WindowInput still owns key translation, clipboard and cursor shapes. This
/// adapter synchronizes geometry *inside* the native callbacks and before
/// drawing, not only before pollEvents(), which can itself resize the window.
/// Its size and pointer entry points also work without GL or an OS window.
class Input {
public:
    Input(ui::UiRoot& root, Pointer& pointer, std::function<void()> relayout)
        : root_(root), pointer_(pointer), relayout_(std::move(relayout)), input_(root) {}

    void attach(fuhgl::Window& window) {
        input_.attach(window);
        window_ = &window;
        window.setResizeCallback([this](int, int) { sync(); });
        window.setCursorPosCallback([this](double x, double y) {
            sync(); move(x, y);
        });
        window.setMouseButtonCallback([this](fuhgl::MouseButton button, fuhgl::Action action) {
            sync(); mouseButton(button, action);
        });
        window.setScrollCallback([this](double dx, double dy) {
            sync(); scroll(dx, dy);
        });
        sync();
    }
    void setUnhandled(std::function<void(const ui::Event&)> callback) {
        input_.onUnhandled = std::move(callback);
    }
    /// Notify a navigation tool before a synthetic reprojected mouse move.
    /// The tool can cancel its relative gesture without moving the camera.
    void setGeometryChanged(std::function<void()> callback) { geometryChanged_ = std::move(callback); }
    bool sync() { return window_ ? synchronize(Geometry::from(*window_)) : geometry_.valid(); }
    void updateCursor() { input_.update(); }
    const Geometry& geometry() const { return geometry_; }

    /// Apply the render geometry atomically before routing any pointer event.
    /// A stationary cursor must be reprojected too (clicks/wheel use the last
    /// position cached by WindowInput, even when no MouseMove event arrives).
    bool synchronize(const Geometry& next) {
        if (next == geometry_) return next.valid();
        const bool wasValid = geometry_.valid();
        geometry_ = next;
        if (wasValid && geometryChanged_) geometryChanged_();
        if (!next.valid()) {
            if (wasValid) {
                // Release a capture outside the visible area when minimized;
                // do not leave a button pressed or a drag armed until restore.
                input_.onCursorPos(-1, -1);
                if (captureButton_) input_.onMouseButton(*captureButton_, fuhgl::Action::Release);
                captureButton_.reset();
            }
            return false;
        }
        next.apply(root_);
        relayout_();
        root_.layout();
        input_.setPointerScale(next.pointerScaleX(), next.pointerScaleY());
        if (pointer_) input_.onCursorPos(pointer_->first, pointer_->second);
        return true;
    }
    void move(double x, double y) {
        pointer_ = std::make_pair(x, y);
        if (!geometry_.valid()) return;
        root_.layout();
        input_.onCursorPos(x, y);
    }
    /// Scripted editor gestures specify logical widget coordinates, then pass
    /// through the same window-space conversion as native mouse callbacks.
    void moveLogical(float x, float y) {
        if (geometry_.valid()) move(x / geometry_.pointerScaleX(), y / geometry_.pointerScaleY());
    }
    void mouseButton(fuhgl::MouseButton button, fuhgl::Action action) {
        if (!geometry_.valid() || !pointer_) return;
        // UiRoot owns a single capture. Do not steal it or release it when
        // another mouse button is pressed during an active navigation/drag.
        if (action == fuhgl::Action::Press) {
            if (captureButton_) return;
            captureButton_ = button;
        } else if (action == fuhgl::Action::Release) {
            if (!captureButton_ || *captureButton_ != button) return;
            captureButton_.reset();
        }
        // A previous event in the same poll may have opened a different tab.
        root_.layout();
        input_.onMouseButton(button, action);
    }
    /// Scripted text input follows the native WindowInput character path.
    void key(fuhgl::Key key, fuhgl::Action action) { if (geometry_.valid()) input_.onKey(key,action); }
    void character(char32_t codepoint) { if (geometry_.valid()) input_.onChar(codepoint); }
    void scroll(double dx, double dy) {
        if (!geometry_.valid() || !pointer_) return;
        root_.layout();
        input_.onScroll(dx, dy);
    }

private:
    ui::UiRoot& root_;
    Pointer& pointer_;
    std::function<void()> relayout_, geometryChanged_;
    std::optional<fuhgl::MouseButton> captureButton_;
    ui::WindowInput input_;
    fuhgl::Window* window_ = nullptr;
    Geometry geometry_;
};

/// Extra space is shared by the working panels; the viewport still receives
/// the majority. Caps keep the sidebars useful instead of bloating them on
/// ultrawide displays. Each panel then adapts its own internal widgets.
struct ShellLayout {
    float extraWidth, extraHeight;
    explicit ShellLayout(const ui::UiRoot& root)
        : extraWidth(std::max(0.f, root.logicalWidth() - designWidth)),
          extraHeight(std::max(0.f, root.logicalHeight() - designHeight)) {}
    float leftGrowth() const { return std::min(92.f, extraWidth * 0.20f); }
    float rightGrowth() const { return std::min(160.f, extraWidth * 0.30f); }
    ui::Rect scene() const { return {12, 68, 250 + leftGrowth(), 262 + extraHeight * 0.5f}; }
    ui::Rect assets() const { return {12, 338 + extraHeight * 0.5f, 250 + leftGrowth(), 272 + extraHeight * 0.5f}; }
    ui::Rect view() const { return {270 + leftGrowth(), 68, 548 + extraWidth - leftGrowth() - rightGrowth(), 542 + extraHeight}; }
    ui::Rect inspector() const { return {826 + extraWidth - rightGrowth(), 102, 282 + rightGrowth(), 508 + extraHeight}; }
    ui::Rect console() const { return {12, 618 + extraHeight, 1096 + extraWidth, 92}; }
};

} // namespace editor_window

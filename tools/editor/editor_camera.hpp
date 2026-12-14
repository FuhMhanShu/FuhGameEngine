#pragma once

// Editor navigation is view state, not level data. The orbit controller is
// independent of GL, the session, and native window events so it can be tested
// with deterministic logical-pixel gestures on all supported platforms.
#include "window_layout.hpp"
#include <fuhgl/cam/first_person.hpp>
#include <fuhglgraphics/ui/widgets.hpp>

#include <cmath>

namespace editor_camera {
namespace math = fuhgl::math;
namespace ui = fuhglgraphics::ui;

struct Home {
    math::Vec3 target{0.f, 0.7f, 0.f};
    math::Vec3 position{9.f, 8.f, 10.f};
    float nearPlane = 0.1f, farPlane = 1000.f;
};

/// View-only orbit navigation around a movable pivot. Distances are world
/// units, angles radians. The same perspective is used for picking and drawing.
class OrbitCamera {
public:
    bool ready() const { return ready_; }
    const math::Vec3& target() const { return target_; }
    float distance() const { return distance_; }
    float elevation() const { return elevation_; }

    /// Keep a user's view through regular renders/edits. Only a genuinely
    /// different overview (e.g. loading a much larger world) resets the pose.
    void syncHome(const Home& home) {
        const auto equal = [](math::Vec3 a, math::Vec3 b) { return math::lengthSq(a-b) < 1e-8f; };
        if (ready_ && equal(home.target, home_.target) && equal(home.position, home_.position) &&
            home.nearPlane == home_.nearPlane && home.farPlane == home_.farPlane) return;
        home_ = home;
        ready_ = true;
        reset();
    }

    void reset() {
        target_ = home_.target;
        const auto offset = home_.position-home_.target;
        homeDistance_ = std::max(0.75f, math::length(offset));
        distance_ = homeDistance_;
        azimuth_ = std::atan2(offset.x, offset.z);
        elevation_ = std::clamp(std::asin(std::clamp(offset.y/homeDistance_, -1.f, 1.f)),
                                minElevation, maxElevation);
    }

    /// Drag sensitivity is normalized by viewport height, not screen pixels.
    /// Full elevation is bounded away from singular poles and underground views.
    void orbit(float dx, float dy, float viewportHeight) {
        if (!valid(dx, dy, viewportHeight)) return;
        const float turn = 3.f*std::clamp(dx/viewportHeight, -4.f, 4.f);
        const float tilt = 3.f*std::clamp(dy/viewportHeight, -4.f, 4.f);
        azimuth_ = std::remainder(azimuth_-turn, 2.f*math::kPi);
        elevation_ = std::clamp(elevation_+tilt, minElevation, maxElevation);
    }

    void pan(float dx, float dy, float viewportHeight, float aspect) {
        if (!valid(dx, dy, viewportHeight) || !std::isfinite(aspect) || aspect <= 0.f) return;
        const auto pose = camera();
        const float unitsPerPixel = 2.f*distance_*
            std::tan(editor_window::fitVerticalFov(pose.fovY, aspect)*0.5f)/viewportHeight;
        const auto right = pose.right();
        const auto up = math::cross(right, pose.forward());
        // Move opposite to the drag so the world follows the cursor.
        const auto movement = (-dx*right+dy*up)*unitsPerPixel;
        const auto next = target_ + movement;
        if (std::isfinite(next.x) && std::isfinite(next.y) && std::isfinite(next.z)) target_ = next;
    }

    void zoom(float steps) {
        if (!ready_ || !std::isfinite(steps)) return;
        distance_ = clampDistance(distance_ * std::exp(-0.18f*std::clamp(steps, -100.f, 100.f)));
    }

    /// Frame the object at a comfortable distance, keeping the view direction.
    void focus(math::Vec3 centre, float radius) {
        if (!ready_ || !std::isfinite(radius) || !std::isfinite(centre.x) ||
            !std::isfinite(centre.y) || !std::isfinite(centre.z)) return;
        target_ = centre;
        distance_ = clampDistance(std::max(3.f, 3.5f*std::abs(radius)));
    }

    fuhgl::FirstPersonCamera camera() const {
        fuhgl::FirstPersonCamera result;
        const float horizontal = distance_ * std::cos(elevation_);
        result.position = target_ + math::Vec3{horizontal*std::sin(azimuth_),
                                               distance_*std::sin(elevation_),
                                               horizontal*std::cos(azimuth_)};
        const auto direction = math::normalize(target_-result.position);
        result.yaw = std::atan2(direction.x, -direction.z);
        result.pitch = std::asin(std::clamp(direction.y, -1.f, 1.f));
        result.fovY = math::radians(46.f);
        // Keep local objects visible even after zooming into a huge world;
        // extend the far plane when the user zooms out or pans away.
        result.nearPlane = std::min(home_.nearPlane, std::max(0.02f, distance_*0.1f));
        result.farPlane = std::max(home_.farPlane,
                                  distance_+math::length(target_-home_.target)+home_.farPlane*0.5f);
        return result;
    }

private:
    static constexpr float minElevation = 0.08726646f; // 5 degrees
    static constexpr float maxElevation = 1.50098316f; // 86 degrees
    Home home_;
    math::Vec3 target_{};
    bool ready_ = false;
    float homeDistance_ = 15.f, distance_ = 15.f, azimuth_ = 0.f, elevation_ = 0.5f;

    bool valid(float dx, float dy, float height) const {
        return ready_ && std::isfinite(dx) && std::isfinite(dy) && std::isfinite(height) && height > 0.f;
    }
    float clampDistance(float distance) const {
        return std::clamp(distance, 0.75f, std::max(50.f, 8.f*homeDistance_));
    }
};

/// The UI widget distinguishes a click from a camera gesture. It uses UiRoot's
/// normal capture so a drag can finish outside the viewport. The click callback
/// remains reserved for future scene selection/Gizmos and existing room picking.
class ViewportImage : public ui::Image {
public:
    std::function<void(float, float)> clicked;
    std::function<void(float, float)> orbit, pan;
    std::function<void(float)> zoom;
    bool navigationEnabled = true;
    // Optional higher-priority authoring tool. Left press on a handle reserves
    // the same native capture as camera navigation; no camera/selection event
    // escapes until commit or cancellation.
    std::function<bool(float,float)> beginTool;
    std::function<void(float,float)> moveTool;
    std::function<void()> endTool, cancelTool;
    std::function<void(ui::Batch2D&)> overlay;

    void render(ui::Batch2D& batch,const ui::Theme& theme,float ox,float oy) const override {
        ui::Image::render(batch,theme,ox,oy);
        if(overlay) {batch.pushScissor(abs);overlay(batch);batch.popScissor();}
    }

    void cancelGesture() {
        if(toolActive_ && cancelTool) cancelTool();
        toolActive_=false; button_.reset(); dragging_=false;
    }
    ui::CursorKind cursorKind() const override {
        return navigationEnabled && (dragging_ || toolActive_) ? ui::CursorKind::ResizeAll : ui::CursorKind::Arrow;
    }

    bool onEvent(const ui::Event& event) override {
        if (event.type == ui::EventType::Key && event.keyDown && event.key == ui::KeyEscape && toolActive_) {
            cancelGesture(); return true;
        }
        if (event.type == ui::EventType::MouseButton) {
            if (event.down) {
                if (!containsAbs(event.x, event.y) || !navigationEnabled) return false;
                button_ = event.button;
                dragAsPan_ = event.button == ui::MouseButton::Middle || (event.modifiers & ui::ModShift);
                originX_ = lastX_ = event.x; originY_ = lastY_ = event.y; dragging_ = false;
                toolActive_ = event.button == ui::MouseButton::Left && !dragAsPan_ &&
                              beginTool && beginTool(event.x,event.y);
                return true;
            }
            if (!button_ || event.button != *button_) return false;
            if(toolActive_) {
                if((dragging_ || std::hypot(event.x-originX_,event.y-originY_)>=threshold_) && moveTool) moveTool(event.x,event.y);
                toolActive_=false; cancelGesture();
                if(endTool) endTool();
                return true;
            }
            const bool select = !dragging_ && *button_ == ui::MouseButton::Left && !dragAsPan_ &&
                std::hypot(event.x-originX_, event.y-originY_) < threshold_ && containsAbs(event.x, event.y);
            cancelGesture();
            if (select && clicked) clicked(event.x, event.y);
            return true;
        }
        if (event.type == ui::EventType::MouseMove && button_ && navigationEnabled) {
            if(toolActive_) {
                if(std::hypot(event.x-originX_,event.y-originY_)>=threshold_) dragging_=true;
                if(dragging_ && moveTool) moveTool(event.x,event.y);
                return true;
            }
            if (!dragging_ && std::hypot(event.x-originX_, event.y-originY_) < threshold_) return true;
            dragging_ = true;
            const float dx = event.x-lastX_, dy = event.y-lastY_;
            auto& action = dragAsPan_ ? pan : orbit;
            if (action) action(dx, dy);
            lastX_ = event.x; lastY_ = event.y;
            return true;
        }
        if (event.type == ui::EventType::Wheel && navigationEnabled && !button_ && containsAbs(event.x, event.y)) {
            if (zoom) zoom(event.wheelDelta);
            return true;
        }
        return false;
    }

private:
    std::optional<ui::MouseButton> button_;
    bool dragging_ = false, dragAsPan_ = false, toolActive_=false;
    float originX_ = 0.f, originY_ = 0.f, lastX_ = 0.f, lastY_ = 0.f;
    static constexpr float threshold_ = 6.f;
};

} // namespace editor_camera

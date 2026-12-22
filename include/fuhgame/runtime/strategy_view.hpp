#pragma once

/// @file strategy_view.hpp
/// @brief TD-03 (first slice): a free strategy camera and mouse picking. A
/// native module opts in with its own entities; the Player does the rest.

#include <fuhgl/cam/camera.hpp>

#include <string>
#include <vector>

namespace fuhgame::runtime {

/// While such an entity exists the Player shows the strategy camera.
struct StrategyView {
    std::string focus;    ///< placement the camera looks at first
    float distance = 40.f;
};

/// A spot that can be clicked: the position of a placement of the level.
struct PickTarget {
    std::string id;
    float radius = 2.f;
};

/// Result of a left click; `id` is empty when nothing was hit. The module destroys it.
struct Picked {
    std::string id;
};

/// Perspective camera above a focus point, independent of the player figure.
class StrategyCamera final : public fuhgl::Camera {
public:
    void start(fuhgl::math::Vec3 focus, float distance) noexcept;
    /// Move the focus on the ground; `right` and `forward` in metres as seen on screen.
    void pan(float right, float forward) noexcept;
    void zoom(float steps) noexcept;    ///< positive = closer
    void rotate(float radians) noexcept;
    fuhgl::math::Vec3 focus() const noexcept { return focus_; }
    float distance() const noexcept { return distance_; }

    fuhgl::math::Mat4 view() const override;
    fuhgl::math::Mat4 projection(float aspect) const override;
    fuhgl::math::Vec3 eye() const override;
    void update(float) override {}
    float zNear() const override { return 0.5f; }
    float zFar() const override { return 1000.f; }

    /// Direction of the ray through a point of the view; x and y from 0 to 1,
    /// origin top left. Normalized coordinates make it independent of HiDPI.
    fuhgl::math::Vec3 rayDirection(float x, float y, float aspect) const;
    /// Inverse of rayDirection; false when the point is behind the camera.
    bool project(fuhgl::math::Vec3 point, float aspect, float& x, float& y) const;

private:
    fuhgl::math::Vec3 focus_{};
    float distance_ = 40.f;
    float yaw_ = 0.f;
};

struct PickSphere {
    std::string id;
    fuhgl::math::Vec3 center;
    float radius;
};

/// The nearest sphere the ray enters; an empty string when none.
std::string pick(fuhgl::math::Vec3 origin, fuhgl::math::Vec3 direction, const std::vector<PickSphere>& spheres);

} // namespace fuhgame::runtime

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
    float tilt = 55.f;    ///< degrees the camera looks down; about 25 or less shows the sky
    float turn = 0.f;     ///< degrees around the focus, added to the turn of its placement; 0 looks towards -Z (north)
    float fov = 45.f;     ///< vertical, degrees
    bool follow = false;  ///< the module may change it any time: true = always look at the `Hero` (follow_camera.hpp), false = back to the free view
    float followDistance = 26.f, followTilt = 50.f, followFov = 45.f; ///< metres and degrees while following
};

/// A spot that can be clicked: the position of a placement of the level.
struct PickTarget {
    std::string id;
    float radius = 2.f;
    bool marked = true; ///< a disc on the ground; false: only while it is selected
    bool active = true; ///< false: clicks go past it to the ground, no disc
};

/// One piece of a line, see Siting::piece in siting.hpp.
struct SitePiece {
    fuhgl::math::Vec3 at;
    float turn = 0.f; ///< degrees
    bool fits = false;
};

/// Result of a left click; `id` is empty when nothing was hit. The module destroys it.
struct Picked {
    std::string id;
    // With a `Hero` (hero.hpp) or a `Siting` in the level, when no PickTarget was hit:
    std::string npc;            ///< the NPC under the mouse
    bool ground = false;        ///< the ground at `at` was hit
    fuhgl::math::Vec3 at{};
    bool fits = false;          ///< with a `Siting` (siting.hpp): what it looks for can stand at `at`
    std::vector<SitePiece> pieces; ///< of a line
};

/// Perspective camera above a focus point, independent of the player figure.
class StrategyCamera final : public fuhgl::Camera {
public:
    void start(fuhgl::math::Vec3 focus, float distance) noexcept;
    /// Angles in degrees, see StrategyView. start() keeps them.
    void setAngles(float tilt, float turn, float fov) noexcept;
    /// Move the focus on the ground; `right` and `forward` in metres as seen on screen.
    void pan(float right, float forward) noexcept;
    void zoom(float steps) noexcept;    ///< positive = closer; update() glides there
    /// Steering by keys, -1..1 each: starts and stops softly, a second at any frame rate is the same way. Call it once per picture.
    void drive(float right, float forward, float turn, float seconds) noexcept;
    void rotate(float radians) noexcept;
    void tilt(float radians) noexcept;  ///< positive = steeper
    /// Glides between the chosen tilt and a steep view of the map.
    void toggleOverview() noexcept { overview_ = !overview_; }
    /// Glides to a place on the ground, e.g. to follow a figure. `share` 0..1 of the way.
    void approach(fuhgl::math::Vec3 place, float share) noexcept { focus_ = focus_ + (place - focus_) * share; }
    /// The same view somewhere else, e.g. in the neighbouring level.
    void move(fuhgl::math::Vec3 by) noexcept { focus_ = focus_ + by; }
    /// The focus follows the ground.
    void setFocusHeight(float y) noexcept { focus_.y = y; }
    /// Everything at once, in radians and without a smallest height, for a camera that finds its own way.
    void place(fuhgl::math::Vec3 focus, float distance, float tilt, float fov) noexcept;
    /// The view between two steps of the game, `share` 0..1: pictures come at another pace than steps.
    static StrategyCamera between(const StrategyCamera& before, const StrategyCamera& now, float share) noexcept;
    void keepAboveRoofs() noexcept;     ///< the smallest height counts again
    /// Direction from the focus to an eye at this elevation, turned by `swing` more (radians).
    fuhgl::math::Vec3 away(float elevation, float swing = 0.f) const noexcept;
    float elevation() const noexcept;   ///< radians; steeper when close, to stay above the roofs
    fuhgl::math::Vec3 focus() const noexcept { return focus_; }
    float distance() const noexcept { return distance_; }
    float fieldOfView() const noexcept { return fov_; } ///< vertical, radians

    fuhgl::math::Mat4 view() const override;
    fuhgl::math::Mat4 projection(float aspect) const override;
    fuhgl::math::Vec3 eye() const override;
    void update(float seconds) override;
    float zNear() const override { return 1.f; }
    float zFar() const override { return 5000.f; } // hills on the horizon

    /// Direction of the ray through a point of the view; x and y from 0 to 1,
    /// origin top left. Normalized coordinates make it independent of HiDPI.
    fuhgl::math::Vec3 rayDirection(float x, float y, float aspect) const;
    /// Inverse of rayDirection; false when the point is behind the camera.
    bool project(fuhgl::math::Vec3 point, float aspect, float& x, float& y) const;

private:
    fuhgl::math::Vec3 focus_{};
    float distance_ = 40.f, wanted_ = 40.f; // shown, chosen
    float driving_[3] = {};                 // right, forward, turn: how fast, -1..1
    float yaw_ = 0.f;
    float tilt_ = 0.9599311f; // 55 degrees
    float fov_ = 0.7853982f;  // 45 degrees
    float steep_ = 0.f;       // 0 = tilt_ .. 1 = overview
    bool overview_ = false;
    float roof_ = roofHeight;
    static constexpr float roofHeight = 14.f; ///< the eye stays this far above the focus
};

struct PickSphere {
    std::string id;
    fuhgl::math::Vec3 center;
    float radius;
    bool marked = true; ///< see PickTarget
};

/// Of the spheres the ray enters, the one whose centre it passes closest (by radius); empty when none.
std::string pick(fuhgl::math::Vec3 origin, fuhgl::math::Vec3 direction, const std::vector<PickSphere>& spheres);

} // namespace fuhgame::runtime

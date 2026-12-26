#pragma once

/// @file follow_camera.hpp
/// @brief The strategy camera as in an action role-playing game: it always looks at one figure. When
/// something stands in between it goes farther out and steeper, then swings to the side, e.g. behind a house. Where nothing helps it comes close.
/// GL-free; the Player uses it for `StrategyView::follow`.

#include <fuhgame/runtime/strategy_view.hpp>

#include <functional>

namespace fuhgame::runtime {

class FollowCamera {
public:
    /// Which part of the way from a figure to the eye is free, 0..1. `soft` = tree crowns and the like
    /// count as well; they are ignored when every view has one in it.
    using Sight = std::function<float(fuhgl::math::Vec3 from, fuhgl::math::Vec3 to, bool soft)>;

    /// Once per tick. The first call remembers where the camera was and glides over from there.
    void update(StrategyCamera& camera, const StrategyView& view, fuhgl::math::Vec3 feet, const Sight& sight, float seconds);
    /// Once per tick after following ended: glides back to the remembered view. False when it is there.
    bool release(StrategyCamera& camera, float seconds);
    bool active() const noexcept { return active_; }

    void zoom(float steps) noexcept;    ///< positive = closer; the player's wish, kept while following
    void tilt(float radians) noexcept;  ///< positive = steeper
    /// How far the camera had to give way: 0 = the wished view, 1..4 = farther out and steeper, 5.. = from the side, -1 = close.
    int step() const noexcept { return step_; }
    /// Forget everything, e.g. when the camera is placed by hand.
    void reset() noexcept;

private:
    struct Pose { fuhgl::math::Vec3 focus{}; float distance = 0.f, tilt = 0.f, fov = 0.f, swing = 0.f; } before_;
    bool active_ = false, leaving_ = false;
    float near_ = 1.f, lean_ = 0.f; ///< the player's wishes: share of the distance, radians
    float swing_ = 0.f;             ///< turned by this much to see past a house, radians
    float wait_ = 0.f, left_ = 0.f;
    int step_ = 0;
};

} // namespace fuhgame::runtime

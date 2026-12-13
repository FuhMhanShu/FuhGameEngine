#pragma once

#include <fuhgame/physics/collision_world.hpp>
#include <fuhgl/cam/camera.hpp>

namespace fuhgame::gameplay {

/// Orbiting follow camera with a collision-limited boom. GL-free; the existing
/// FuhGLCore renderer consumes its Camera interface. Call follow after movement.
class ThirdPersonCamera final : public fuhgl::Camera {
public:
    void onMouseMove(double dx, double dy) override;
    void onScroll(double dx, double dy) override;
    void update(float) override {} // Input events update orbit; follow updates pose.
    void follow(const physics::CollisionWorld& world, fuhgl::math::Vec3 target);
    /// Turn the orbit so groundForward() follows `direction` on the ground plane
    /// (e.g. the spawn heading); ignored for a vertical or zero direction.
    void lookAlong(fuhgl::math::Vec3 direction) noexcept;
    fuhgl::math::Vec3 groundForward() const noexcept;
    fuhgl::math::Vec3 groundRight() const noexcept;
    fuhgl::math::Mat4 view() const override;
    fuhgl::math::Mat4 projection(float aspect) const override;
    fuhgl::math::Vec3 eye() const override { return eye_; }
    float zNear() const override { return 0.05f; }
    float zFar() const override { return 1000.f; }
    float desiredDistance() const noexcept { return distance_; }

private:
    float yaw_ = 0.f;
    float elevation_ = fuhgl::math::radians(22.f);
    float distance_ = 6.f;
    fuhgl::math::Vec3 target_{};
    fuhgl::math::Vec3 eye_{0.f, 2.f, 6.f};
};

} // namespace fuhgame::gameplay

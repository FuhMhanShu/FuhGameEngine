#pragma once

#include <fuhgame/physics/collision_world.hpp>
#include <fuhgl/cam/camera.hpp>

#include <functional>
#include <optional>

namespace fuhgame::gameplay {

/// Behind: orbit behind the target; Above: steep view from above (isometric
/// style); Eyes: first person from the target's eye height.
enum class CameraMode { Behind, Above, Eyes };

/// Orbiting follow camera with a collision-limited boom. GL-free; the existing
/// FuhGLCore renderer consumes its Camera interface. Call follow after movement.
class ThirdPersonCamera final : public fuhgl::Camera {
public:
    void onMouseMove(double dx, double dy) override;
    void onScroll(double dx, double dy) override;
    void update(float) override {} // Input events update orbit; follow updates pose.
    void follow(const physics::CollisionWorld& world, fuhgl::math::Vec3 target);
    /// Segment query used to shorten the boom; e.g. PlayObjects::raycast so the
    /// camera sees the same native shapes as the solver. An empty query never hits.
    using RayQuery = std::function<std::optional<physics::RayHit>(fuhgl::math::Vec3, fuhgl::math::Vec3)>;
    void follow(const RayQuery& ray, fuhgl::math::Vec3 target);
    /// Turn the orbit so groundForward() follows `direction` on the ground plane
    /// (e.g. the spawn heading); ignored for a vertical or zero direction.
    void lookAlong(fuhgl::math::Vec3 direction) noexcept;
    fuhgl::math::Vec3 groundForward() const noexcept;
    fuhgl::math::Vec3 groundRight() const noexcept;
    /// Unit direction of the eyes rig, immediately updated by mouse input; independent of follow().
    fuhgl::math::Vec3 eyeDirection() const noexcept;
    fuhgl::math::Mat4 view() const override;
    fuhgl::math::Mat4 projection(float aspect) const override;
    fuhgl::math::Vec3 eye() const override { return eye_; }
    float zNear() const override { return 0.05f; }
    float zFar() const override { return 1000.f; }
    float desiredDistance() const noexcept { return distance_; }
    CameraMode mode() const noexcept { return mode_; }
    void setMode(CameraMode mode) noexcept { mode_ = mode; }
    /// Behind -> Above -> Eyes -> Behind.
    CameraMode cycleMode() noexcept;

private:
    float yaw_ = 0.f;
    float elevation_ = fuhgl::math::radians(22.f);
    float eyePitch_ = 0.f; ///< independent of the orbit rig; positive = looking up
    float distance_ = 6.f;
    CameraMode mode_ = CameraMode::Behind;
    fuhgl::math::Vec3 target_{};
    fuhgl::math::Vec3 eye_{0.f, 2.f, 6.f};
};

} // namespace fuhgame::gameplay

#include <fuhgame/gameplay/third_person_camera.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::gameplay {
using namespace fuhgl::math;

void ThirdPersonCamera::onMouseMove(double dx, double dy) {
    if (!std::isfinite(dx) || !std::isfinite(dy)) return;
    yaw_ = std::remainder(yaw_ + static_cast<float>(std::remainder(dx * 0.0025, 2.0 * kPi)), 2.f * kPi);
    if (mode_ == CameraMode::Eyes) {
        // Keep both limits symmetric and away from the pole, so lookAt's
        // fixed world-up vector never becomes parallel to the view direction.
        const double limit = radians(85.f);
        eyePitch_ = static_cast<float>(std::clamp(eyePitch_ - dy * 0.0025, -limit, limit));
    } else {
        elevation_ = static_cast<float>(std::clamp(elevation_ + dy * 0.0025,
            static_cast<double>(radians(5.f)), static_cast<double>(radians(75.f))));
    }
}

void ThirdPersonCamera::onScroll(double, double dy) {
    if (std::isfinite(dy)) distance_ = static_cast<float>(std::clamp(distance_ - dy * 0.5, 2.0, 12.0));
}

void ThirdPersonCamera::lookAlong(Vec3 direction) noexcept {
    const float length = std::sqrt(direction.x * direction.x + direction.z * direction.z);
    if (!std::isfinite(length) || length < 1e-4f) return;
    yaw_ = std::atan2(direction.x, -direction.z); // inverse of groundForward()
}

Vec3 ThirdPersonCamera::groundForward() const noexcept { return {std::sin(yaw_), 0.f, -std::cos(yaw_)}; }
Vec3 ThirdPersonCamera::groundRight() const noexcept { return {std::cos(yaw_), 0.f, std::sin(yaw_)}; }

Vec3 ThirdPersonCamera::eyeDirection() const noexcept {
    return groundForward() * std::cos(eyePitch_) + Vec3{0.f, std::sin(eyePitch_), 0.f};
}

CameraMode ThirdPersonCamera::cycleMode() noexcept {
    mode_ = mode_ == CameraMode::Behind ? CameraMode::Above : mode_ == CameraMode::Above ? CameraMode::Eyes : CameraMode::Behind;
    return mode_;
}

void ThirdPersonCamera::follow(const physics::CollisionWorld& world, Vec3 target) {
    follow([&world](Vec3 start, Vec3 end) -> std::optional<physics::RayHit> {
        physics::RayHit hit;
        if (world.raycast(start, end, hit)) return hit;
        return {};
    }, target);
}

void ThirdPersonCamera::follow(const RayQuery& ray, Vec3 target) {
    if (!std::isfinite(target.x) || !std::isfinite(target.y) || !std::isfinite(target.z)) return;
    if (mode_ == CameraMode::Eyes) {
        // First person: from eye height along the same direction queried by gameplay.
        eye_ = target + Vec3{0.f, 0.45f, 0.f};
        target_ = eye_ + eyeDirection();
        return;
    }
    target_ = target;
    const float elevation = mode_ == CameraMode::Above ? radians(58.f) : elevation_;
    const float distance = mode_ == CameraMode::Above ? std::max(12.f, distance_ * 2.f) : distance_;
    const Vec3 direction = -groundForward() * std::cos(elevation) + Vec3{0.f, std::sin(elevation), 0.f};
    const Vec3 wanted = target + direction * distance;
    // From above, roofs and dungeon walls must not pull the camera in.
    std::optional<physics::RayHit> hit;
    if (mode_ != CameraMode::Above && ray) hit = ray(target, wanted);
    const float boom = hit ? std::max(0.05f, distance * hit->fraction - 0.1f) : distance;
    eye_ = target + direction * boom;
}

Mat4 ThirdPersonCamera::view() const { return lookAt(eye_, target_, {0.f, 1.f, 0.f}); }
Mat4 ThirdPersonCamera::projection(float aspect) const { return perspective(radians(60.f), aspect, zNear(), zFar()); }

} // namespace fuhgame::gameplay

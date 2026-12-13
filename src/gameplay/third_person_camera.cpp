#include <fuhgame/gameplay/third_person_camera.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::gameplay {
using namespace fuhgl::math;

void ThirdPersonCamera::onMouseMove(double dx, double dy) {
    if (!std::isfinite(dx) || !std::isfinite(dy)) return;
    yaw_ = std::remainder(yaw_ + static_cast<float>(std::remainder(dx * 0.0025, 2.0 * kPi)), 2.f * kPi);
    elevation_ = static_cast<float>(std::clamp(elevation_ + dy * 0.0025,
        static_cast<double>(radians(5.f)), static_cast<double>(radians(75.f))));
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

void ThirdPersonCamera::follow(const physics::CollisionWorld& world, Vec3 target) {
    if (!std::isfinite(target.x) || !std::isfinite(target.y) || !std::isfinite(target.z)) return;
    target_ = target;
    const Vec3 direction = -groundForward() * std::cos(elevation_) + Vec3{0.f, std::sin(elevation_), 0.f};
    physics::RayHit hit;
    const Vec3 wanted = target + direction * distance_;
    const float boom = world.raycast(target, wanted, hit)
        ? std::max(0.05f, distance_ * hit.fraction - 0.1f) : distance_;
    eye_ = target + direction * boom;
}

Mat4 ThirdPersonCamera::view() const { return lookAt(eye_, target_, {0.f, 1.f, 0.f}); }
Mat4 ThirdPersonCamera::projection(float aspect) const { return perspective(radians(60.f), aspect, zNear(), zFar()); }

} // namespace fuhgame::gameplay

#include <fuhgame/runtime/strategy_view.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {
using namespace fuhgl::math;
namespace {
constexpr float degree = 0.01745329f;
constexpr float lowest = 12.f * degree, steepest = 80.f * degree, overview = 58.f * degree;
}

void StrategyCamera::start(Vec3 focus, float distance) noexcept {
    focus_ = focus;
    distance_ = wanted_ = std::clamp(distance, 10.f, 200.f);
}
void StrategyCamera::place(Vec3 focus, float distance, float tilt, float fov) noexcept {
    focus_ = focus;
    distance_ = wanted_ = std::clamp(distance, 3.f, 500.f);
    tilt_ = std::clamp(tilt, lowest, steepest);
    fov_ = fov;
    roof_ = 0.f;
    steep_ = 0.f;
    overview_ = false;
}
void StrategyCamera::keepAboveRoofs() noexcept { roof_ = roofHeight; }
Vec3 StrategyCamera::away(float elevation, float swing) const noexcept {
    const float flat = std::cos(elevation);
    return {std::sin(yaw_ + swing) * flat, std::sin(elevation), std::cos(yaw_ + swing) * flat};
}
void StrategyCamera::setAngles(float tilt, float turn, float fov) noexcept {
    tilt_ = std::clamp(tilt * degree, lowest, steepest);
    yaw_ = turn * degree;
    fov_ = std::clamp(fov, 2.f, 90.f) * degree;
}
void StrategyCamera::pan(float right, float forward) noexcept {
    const float s = std::sin(yaw_), c = std::cos(yaw_);
    focus_.x += c * right - s * forward;
    focus_.z += -s * right - c * forward;
}
void StrategyCamera::zoom(float steps) noexcept { if (steps != 0.f) wanted_ = std::clamp(wanted_ * std::pow(0.9f, steps), 10.f, 200.f); }
void StrategyCamera::drive(float right, float forward, float turn, float seconds) noexcept {
    const float wishes[3] = {right, forward, turn}, keep = std::exp(-12.f * seconds);
    float way[3];
    for (int i = 0; i < 3; ++i) {
        const float from = driving_[i] - wishes[i];
        driving_[i] = wishes[i] + from * keep;
        way[i] = wishes[i] * seconds + from * (1.f - keep) / 12.f; // the exact way, whatever the frame rate
        if (wishes[i] == 0.f && std::abs(driving_[i]) < 1e-3f) driving_[i] = 0.f;
    }
    if (way[0] != 0.f || way[1] != 0.f) pan(way[0] * 0.8f * distance_, way[1] * 0.8f * distance_);
    rotate(way[2] * 1.5f);
}
StrategyCamera StrategyCamera::between(const StrategyCamera& before, const StrategyCamera& now, float share) noexcept {
    StrategyCamera shown = now;
    const auto mix = [share](float a, float b) { return a + (b - a) * share; };
    shown.focus_ = before.focus_ + (now.focus_ - before.focus_) * share;
    shown.distance_ = mix(before.distance_, now.distance_);
    shown.yaw_ = mix(before.yaw_, now.yaw_);
    shown.tilt_ = mix(before.tilt_, now.tilt_);
    shown.fov_ = mix(before.fov_, now.fov_);
    shown.steep_ = mix(before.steep_, now.steep_);
    shown.roof_ = mix(before.roof_, now.roof_);
    return shown;
}
void StrategyCamera::rotate(float radians) noexcept { yaw_ += radians; }
void StrategyCamera::tilt(float radians) noexcept {
    if (radians == 0.f) return;
    tilt_ = std::clamp(elevation() + radians, lowest, steepest); // go on from what is shown
    overview_ = false;
    steep_ = 0.f;
}
void StrategyCamera::update(float seconds) {
    distance_ += (wanted_ - distance_) * (1.f - std::exp(-12.f * seconds));
    if (std::abs(wanted_ - distance_) < 0.01f) distance_ = wanted_;
    steep_ += std::clamp((overview_ ? 1.f : 0.f) - steep_, -2.f * seconds, 2.f * seconds);
}
float StrategyCamera::elevation() const noexcept {
    const float t = steep_ * steep_ * (3.f - 2.f * steep_);
    const float chosen = tilt_ + (std::max(tilt_, overview) - tilt_) * t;
    return std::clamp(std::max(chosen, std::asin(std::min(roof_ / distance_, 1.f))), lowest, steepest);
}

Vec3 StrategyCamera::eye() const {
    const float angle = elevation(), flat = std::cos(angle) * distance_;
    return focus_ + Vec3{std::sin(yaw_) * flat, std::sin(angle) * distance_, std::cos(yaw_) * flat};
}
Mat4 StrategyCamera::view() const { return lookAt(eye(), focus_, {0.f, 1.f, 0.f}); }
Mat4 StrategyCamera::projection(float aspect) const { return perspective(fov_, aspect, zNear(), zFar()); }

Vec3 StrategyCamera::rayDirection(float x, float y, float aspect) const {
    const Vec3 forward = normalize(focus_ - eye());
    const Vec3 right = normalize(cross(forward, {0.f, 1.f, 0.f}));
    const Vec3 up = cross(right, forward);
    const float t = std::tan(fov_ * 0.5f);
    return normalize(forward + right * ((2.f * x - 1.f) * t * aspect) + up * ((1.f - 2.f * y) * t));
}
bool StrategyCamera::project(Vec3 point, float aspect, float& x, float& y) const {
    const Vec3 forward = normalize(focus_ - eye());
    const Vec3 right = normalize(cross(forward, {0.f, 1.f, 0.f}));
    const Vec3 up = cross(right, forward);
    const Vec3 to = point - eye();
    const float depth = dot(to, forward);
    if (depth <= zNear()) return false;
    const float t = std::tan(fov_ * 0.5f) * depth;
    x = (dot(to, right) / (t * aspect) + 1.f) * 0.5f;
    y = (1.f - dot(to, up) / t) * 0.5f;
    return true;
}

std::string pick(Vec3 origin, Vec3 direction, const std::vector<PickSphere>& spheres) {
    std::string best;
    float closest = 1e30f;
    for (const auto& sphere : spheres) {
        const Vec3 to = sphere.center - origin;
        const float along = dot(to, direction);
        const float miss = dot(to, to) - along * along;
        if (along <= 0.f || miss > sphere.radius * sphere.radius) continue;
        // Overlapping targets, e.g. a ditch behind a wall: the one aimed at best.
        const float aim = miss / (sphere.radius * sphere.radius);
        if (aim < closest) { closest = aim; best = sphere.id; }
    }
    return best;
}

} // namespace fuhgame::runtime

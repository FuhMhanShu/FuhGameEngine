#include <fuhgame/runtime/follow_camera.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {
using namespace fuhgl::math;
namespace {
constexpr float degree = 0.01745329f;
constexpr float steepest = 80.f * degree, flattest = 25.f * degree;
struct Way { float out, steeper, swing; };
constexpr Way ways[] = {{1.f, 0.f, 0.f}, {1.12f, 7.f, 0.f}, {1.25f, 14.f, 0.f}, {1.4f, 21.f, 0.f}, {1.55f, 30.f, 0.f},
                        {1.12f, 10.f, 35.f}, {1.12f, 10.f, -35.f}, {1.12f, 10.f, 70.f}, {1.12f, 10.f, -70.f},
                        {1.12f, 10.f, 110.f}, {1.12f, 10.f, -110.f}, {1.12f, 10.f, 150.f}, {1.12f, 10.f, -150.f}};
constexpr int straightCount = 5, wayCount = int(sizeof ways / sizeof *ways);
constexpr float chest = 1.3f;       // metres above the feet, what must be seen
constexpr float patience = 0.6f;    // seconds a better view must last before the camera goes back
constexpr float backTime = 0.8f;
constexpr float closest = 4.f;
}

void FollowCamera::reset() noexcept { *this = {}; }
void FollowCamera::zoom(float steps) noexcept { near_ = std::clamp(near_ * std::pow(0.9f, steps), 0.45f, 2.2f); }
void FollowCamera::tilt(float radians) noexcept { lean_ = std::clamp(lean_ + radians, -25.f * degree, 30.f * degree); }

void FollowCamera::update(StrategyCamera& camera, const StrategyView& view, Vec3 feet, const Sight& sight, float seconds) {
    if (!active_ || leaving_) {
        if (!active_) before_ = {camera.focus(), camera.distance(), camera.elevation(), camera.fieldOfView()};
        active_ = true;
        leaving_ = false;
        step_ = 0;
        wait_ = 0.f;
    }
    const Vec3 seen = feet + Vec3{0.f, chest, 0.f};
    const float distance = view.followDistance * near_, tilt = std::clamp(view.followTilt * degree + lean_, flattest, steepest);
    const auto wished = [&](int i) { return Pose{seen, distance * ways[i].out, std::min(tilt + ways[i].steeper * degree, steepest), 0.f, ways[i].swing * degree}; };
    const auto freeWay = [&](const Pose& pose, bool soft) { return sight(seen, seen + camera.away(pose.tilt, pose.swing - swing_) * pose.distance, soft); };
    int best = -1;
    for (const bool soft : {true, false}) // a tree is no reason to swing around
        for (int i = 0; i < straightCount && best < 0; ++i)
            if (freeWay(wished(i), soft) >= 1.f) best = i;
    for (int i = straightCount; i < wayCount && best < 0; ++i)
        if (freeWay(wished(i), false) >= 1.f) best = i;

    // Out at once, back only when the better view lasts: no pumping beside a row of posts.
    if (best >= 0 && step_ >= 0 && best < step_ && freeWay(wished(step_), false) >= 1.f) wait_ += seconds;
    else wait_ = patience;
    if (best == step_ || wait_ >= patience) {
        step_ = best;
        wait_ = 0.f;
    }
    Pose goal = wished(std::max(step_, 0));
    if (step_ < 0) { // walls all around: in front of them
        goal = wished(1);
        goal.distance = std::max(closest, goal.distance * freeWay(goal, false) - 0.6f);
    }
    const auto glide = [&](float rate) { return 1.f - std::exp(-rate * seconds); };
    const float share = glide(4.5f), closeUp = glide(4.f);
    camera.place(camera.focus() + (seen - camera.focus()) * glide(9.f), camera.distance() + (goal.distance - camera.distance()) * share,
                 camera.elevation() + (goal.tilt - camera.elevation()) * share, camera.fieldOfView() + (view.followFov * degree - camera.fieldOfView()) * closeUp);
    const float turn = (goal.swing - swing_) * glide(3.f);
    camera.rotate(turn);
    swing_ += turn;
}

bool FollowCamera::release(StrategyCamera& camera, float seconds) {
    if (!active_) return false;
    if (!leaving_) { leaving_ = true; left_ = backTime; }
    const float share = left_ <= seconds ? 1.f : std::min(1.f, 3.f * seconds / left_);
    left_ -= seconds;
    camera.rotate(-swing_ * share);
    swing_ -= swing_ * share;
    const auto to = [&](float now, float then) { return now + (then - now) * share; };
    camera.place(camera.focus() + (before_.focus - camera.focus()) * share, to(camera.distance(), before_.distance),
                 to(camera.elevation(), before_.tilt), to(camera.fieldOfView(), before_.fov));
    if (share < 1.f) return true;
    camera.keepAboveRoofs();
    active_ = leaving_ = false;
    return false;
}

} // namespace fuhgame::runtime

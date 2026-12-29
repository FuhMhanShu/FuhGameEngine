#include <fuhgame/runtime/camera_reaction.hpp>

#include <cmath>
#include <iostream>
#include <limits>

using namespace fuhgame;
using namespace fuhgl::math;

// A GL-free source camera: projection changes must never alter this controller.
struct TestCamera final : fuhgl::Camera {
    Mat4 view() const override { return translate({2.f, 3.f, 4.f}); }
    Mat4 projection(float) const override { return {}; }
    Vec3 eye() const override { return {5.f, 6.f, 7.f}; }
    float zNear() const override { return .5f; }
    float zFar() const override { return 100.f; }
    void update(float) override { ++updates; }
    int updates = 0;
};

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* message) {
        if (!ok) { std::cerr << "FAIL " << message << '\n'; ++failures; }
    };
    const auto zero = [](Vec2 v) { return v.x == 0.f && v.y == 0.f; };
    const auto same = [](Mat4 a, Mat4 b) {
        for (int i = 0; i < 16; ++i) if (a.m[i] != b.m[i]) return false;
        return true;
    };
    runtime::CameraReaction effect, single;
    check(zero(effect.offset(1.f)), "neutral initial state");
    effect.request(.4f); effect.request(.9f); effect.request(.5f);
    single.request(.9f);
    effect.step(0.f, true); single.step(0.f, true);
    check(zero(effect.offset(1.f)), "zero at start");
    effect.step(.025f, true); single.step(.025f, true);
    const auto offset = effect.offset(1.f);
    check(!zero(offset) && offset.x == single.offset(1.f).x && offset.y == single.offset(1.f).y, "strongest, no stacking");
    check(std::abs(offset.x) <= runtime::CameraReaction::maximumOffset &&
          std::abs(offset.y) <= runtime::CameraReaction::maximumOffset &&
          std::abs(effect.offset(2.f).x * 2.f - offset.x) < 1e-6f, "bounded aspect-correct motion");

    TestCamera original;
    runtime::ReactionCamera active(original, effect, true), disabled(original, effect, false);
    check(same(active.view(), original.view()) && active.eye().x == original.eye().x &&
          active.zNear() == original.zNear() && active.zFar() == original.zFar(), "view and eye unchanged");
    check(!same(active.projection(1.f), original.projection(1.f)) &&
          same(disabled.projection(1.f), original.projection(1.f)), "only enabled projection changes");
    const auto projected = active.projection(1.f) * Vec4{0.f, 0.f, 0.f, 1.f};
    check(projected.x == offset.x && projected.y == offset.y && projected.z == 0.f && projected.w == 1.f, "clip translation only");
    active.update(1.f);
    check(original.updates == 0, "source controller not advanced");

    effect.request(1.f); effect.step(.1f, true);
    effect.request(1.f); effect.step(.1f, true);
    check(zero(effect.offset(1.f)), "no retrigger during cooldown, no queued residue");
    effect.request(1.f); effect.step(.2f, true); effect.step(.02f, true);
    check(!zero(effect.offset(1.f)), "new kick after refractory period");
    effect.request(1.f); effect.step(0.f, false);
    effect.step(.1f, true);
    check(zero(effect.offset(1.f)), "off clears active and pending even on immediate re-enable");
    effect.request(-1.f); effect.request(std::numeric_limits<float>::infinity());
    effect.step(.02f, true);
    check(zero(effect.offset(1.f)), "invalid strength ignored");
    effect.request(100.f); effect.step(0.f, true); effect.step(.03f, true);
    check(std::abs(effect.offset(1.f).x) <= runtime::CameraReaction::maximumOffset &&
          zero(effect.offset(0.f)), "oversized impulse clamped");
    effect.step(1.f, true);
    check(zero(effect.offset(1.f)), "long frame returns to rest");
    std::cout << "camera reaction: " << (failures ? "failed" : "passed") << '\n';
    return failures != 0;
}

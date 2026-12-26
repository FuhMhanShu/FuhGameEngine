// The camera that stays with one figure: gives way to walls, comes back, and returns the old view.
#include <fuhgame/runtime/follow_camera.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>

int main() {
    using namespace fuhgame::runtime;
    using fuhgl::math::Vec3;
    int failures = 0;
    const auto check = [&](bool ok, const char* what) {
        if (!ok) { std::cerr << "FAILED: " << what << '\n'; ++failures; }
    };
    StrategyCamera camera;
    camera.start({0.f, 0.f, 0.f}, 90.f);
    camera.setAngles(18.f, 0.f, 60.f);
    StrategyView view;
    view.follow = true;
    FollowCamera follow;
    bool around = false;
    float wall = 0.f, crown = 0.f; // heights of something 4 m behind the figure, towards the camera
    const auto sight = [&](Vec3 from, Vec3 to, bool soft) {
        if (!around && !soft && to.z - from.z < 4.f) return 1.f;
        if (!around && to.z - from.z < 4.f && crown <= 0.f) return 1.f;
        const float t = around ? 0.2f : 4.f / std::max(4.f, std::abs(to.z - from.z)), y = from.y + (to.y - from.y) * t;
        return y < wall || (soft && y < crown) ? t : 1.f;
    };
    Vec3 feet{10.f, 2.f, 5.f};
    const auto run = [&](float seconds) { for (int i = 0; i < int(seconds * 60.f); ++i) follow.update(camera, view, feet, sight, 1.f / 60.f); };
    const float degree = 0.01745329f;
    run(3.f);
    check(std::abs(camera.distance() - 26.f) < 0.1f && std::abs(camera.elevation() - 50.f * degree) < 0.01f && follow.step() == 0, "wished view");
    check(length(camera.focus() - feet - Vec3{0.f, 1.3f, 0.f}) < 0.05f, "looks at the figure");
    feet = {30.f, 2.f, 5.f};
    run(1.f);
    check(std::abs(camera.focus().x - 30.f) < 0.1f, "goes with it");

    wall = 11.f; // a house: farther out and steeper
    run(2.f);
    check(follow.step() > 0 && camera.distance() > 28.f && camera.elevation() > 60.f * degree, "gives way to a wall");
    check(sight(camera.focus(), camera.eye(), true) >= 1.f, "and sees the figure again");
    wall = 0.f;
    run(0.3f);
    check(follow.step() > 0, "waits before it goes back");
    run(3.f);
    check(follow.step() == 0 && std::abs(camera.distance() - 26.f) < 0.1f, "then comes back");
    wall = 200.f; // only on this side: around it
    run(4.f);
    check(follow.step() > 4 && camera.eye().z < feet.z + 4.f && sight(camera.focus(), camera.eye(), true) >= 1.f, "swings to the side of a high wall");
    around = true;
    run(3.f);
    check(follow.step() < 0 && camera.distance() < 8.f, "closer when nothing else helps");
    around = false;
    wall = 0.f;
    crown = 200.f; // in a wood
    run(3.f);
    check(follow.step() == 0, "ignores crowns when they are everywhere");
    crown = 0.f;
    follow.zoom(3.f);
    run(3.f);
    check(camera.distance() < 20.f, "the player's zoom counts");

    int ticks = 0;
    while (follow.release(camera, 1.f / 60.f) && ticks < 600) ++ticks;
    check(!follow.active() && ticks > 10 && ticks < 120, "lets go");
    check(std::abs(camera.distance() - 90.f) < 0.5f && length(camera.focus()) < 0.5f && std::abs(camera.fieldOfView() - 60.f * degree) < 0.01f, "the old view is back");
    if (failures) std::cerr << failures << " checks failed\n";
    return failures ? 1 : 0;
}

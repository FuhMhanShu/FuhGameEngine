// TD-03 (first slice): strategy camera and picking, without a window.
#include <fuhgame/runtime/strategy_view.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>

int main() {
    using namespace fuhgame::runtime;
    int failures = 0;
    const auto check = [&](bool ok, const char* what) {
        if (!ok) { std::cerr << "FAILED: " << what << '\n'; ++failures; }
    };
    StrategyCamera camera;
    camera.start({10.f, 2.f, -10.f}, 40.f);
    const std::vector<PickSphere> spheres{{"a", {10.f, 2.f, -10.f}, 2.f}, {"b", {20.f, 3.f, -18.f}, 2.f}};
    for (const float aspect : {16.f / 9.f, 0.6f}) { // resize: same targets
        for (const float turn : {0.f, 1.3f}) {
            camera.rotate(turn);
            for (const auto& s : spheres) {
                float x = 0.f, y = 0.f;
                check(camera.project(s.center, aspect, x, y), "target in front");
                check(pick(camera.eye(), camera.rayDirection(x, y, aspect), spheres) == s.id, "picks what it sees");
            }
        }
    }
    check(pick(camera.eye(), camera.rayDirection(0.02f, 0.02f, 1.f), spheres).empty(), "empty ground picks nothing");
    // One target close behind another: both can be clicked at their centre.
    const std::vector<PickSphere> row{{"front", {0.f, 0.f, 0.f}, 2.2f}, {"behind", {0.f, 1.f, -6.f}, 2.2f}};
    for (const auto& s : row) {
        const auto eye = fuhgl::math::Vec3{0.f, 5.f, 30.f};
        check(pick(eye, normalize(s.center - eye), row) == s.id, "picks the target aimed at");
    }
    const auto before = camera.focus();
    camera.pan(0.f, 5.f);
    check(std::abs(length(camera.focus() - before) - 5.f) < 0.01f, "pan distance");
    const auto settle = [&] { for (int i = 0; i < 120; ++i) camera.update(1.f / 60.f); };
    camera.zoom(100.f);
    settle();
    check(camera.distance() == 10.f, "zoom is limited");
    // Flat view: the sky is in the picture, the focus too; close up the camera rises above the roofs.
    camera.start({0.f, 0.f, 0.f}, 90.f);
    camera.setAngles(18.f, 95.f, 60.f);
    check(camera.rayDirection(0.5f, 0.05f, 1.f).y > 0.f, "sky at the top of the picture");
    check(camera.rayDirection(0.5f, 0.5f, 1.f).y < 0.f, "ground in the middle");
    const float flat = camera.elevation();
    camera.zoom(12.f);
    settle();
    check(camera.eye().y > 13.9f && camera.elevation() > flat, "stays above the roofs");
    camera.zoom(-12.f);
    settle();
    camera.toggleOverview();
    for (int i = 0; i < 60; ++i) camera.update(1.f / 60.f);
    check(camera.rayDirection(0.5f, 0.f, 1.f).y < 0.f, "overview looks down on the map");
    camera.toggleOverview();
    for (int i = 0; i < 60; ++i) camera.update(1.f / 60.f);
    check(std::abs(camera.elevation() - flat) < 0.001f, "and back");
    // Steering: soft, and the same way at 20, 60 and at uneven frame rates.
    const auto drive = [&](const std::vector<float>& pictures) {
        StrategyCamera moved;
        moved.start({0.f, 0.f, 0.f}, 50.f);
        float left = 1.f;
        for (std::size_t i = 0; left > 1e-4f; ++i) {
            const float seconds = std::min(left, pictures[i % pictures.size()]);
            moved.drive(1.f, 0.f, 0.f, seconds);
            left -= seconds;
        }
        return moved.focus().x;
    };
    const float even = drive({1.f / 60.f});
    check(even > 30.f && even < 40.f && std::abs(drive({0.05f}) - even) < 0.05f && std::abs(drive({0.004f, 0.033f, 0.016f}) - even) < 0.05f, "a second is a second at any frame rate");
    StrategyCamera wheel;
    wheel.start({0.f, 0.f, 0.f}, 50.f);
    wheel.zoom(2.f);
    check(wheel.distance() == 50.f, "zoom glides");
    for (int i = 0; i < 120; ++i) wheel.update(1.f / 60.f);
    check(std::abs(wheel.distance() - 40.5f) < 0.02f, "and arrives");
    StrategyCamera later = wheel;
    later.start({4.f, 0.f, 0.f}, 50.f);
    check(std::abs(StrategyCamera::between(wheel, later, 0.25f).focus().x - (wheel.focus().x + 0.25f * (later.focus().x - wheel.focus().x))) < 1e-4f, "drawn between two steps");
    return failures == 0 ? 0 : 1;
}

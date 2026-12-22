// TD-03 (first slice): strategy camera and picking, without a window.
#include <fuhgame/runtime/strategy_view.hpp>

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
    const auto before = camera.focus();
    camera.pan(0.f, 5.f);
    check(std::abs(length(camera.focus() - before) - 5.f) < 0.01f, "pan distance");
    camera.zoom(100.f);
    check(camera.distance() == 10.f, "zoom is limited");
    return failures == 0 ? 0 : 1;
}

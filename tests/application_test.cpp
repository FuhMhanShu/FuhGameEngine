#include <fuhgame/platform/application.hpp>
#include "../examples/hello_world/camera_actions.hpp"
#include <cmath>
#include <iostream>

using namespace std::chrono_literals;

int main() {
    // Drive the same real application update path as the demo without creating a window.
    for (int fps : {30, 60, 144}) {
        fuhgame::Application application;
        hello_world::CameraActions actions;
        fuhgl::FirstPersonCamera camera;
        camera.position = {};
        actions.key(fuhgl::Key::W, fuhgl::Action::Press);
        actions.key(fuhgl::Key::S, fuhgl::Action::Press);
        actions.update(camera, 1.0);
        if (camera.position.z != 0.f) return 1;
        actions.key(fuhgl::Key::S, fuhgl::Action::Release);
        int ticks = 0;
        auto previous = 0ns;
        for (int frame = 1; frame <= fps; ++frame) {
            const auto deadline = 1'000'000'000ns * frame / fps;
            application.advanceGameplay(deadline - previous, [&](double seconds) {
                actions.update(camera, seconds);
                ++ticks;
            });
            previous = deadline;
        }
        if (ticks != 60 || std::abs(camera.position.z + camera.moveSpeed) > 0.0001f) {
            std::cerr << "Unexpected camera movement at " << fps << " FPS\n";
            return 1;
        }
    }
}

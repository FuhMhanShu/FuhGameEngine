#include <fuhgame/platform/application.hpp>

namespace fuhgame {

bool Application::open(std::string_view title, int width, int height, std::string& error) {
    if (!window_.create(title, width, height)) {
        error = "Window or OpenGL context creation failed";
        return false;
    }
    if (!renderer_.create()) {
        error = "Forward renderer initialization failed";
        return false;
    }
    error.clear();
    return true;
}

double Application::advanceGameplay(std::chrono::nanoseconds elapsed, const Update& update) {
    const auto steps = clock_.advance(elapsed);
    for (unsigned step = 0; step < steps; ++step) {
        update(clock_.stepSeconds());
    }
    return clock_.interpolation();
}

void Application::run(const Update& update, const Render& render) {
    using Clock = std::chrono::steady_clock;
    auto previous = Clock::now();
    while (window_.isOpen() && !window_.shouldClose()) {
        window_.pollEvents();
        if (!window_.isOpen() || window_.shouldClose()) break;
        const auto now = Clock::now();
        const double alpha = advanceGameplay(
            std::chrono::duration_cast<std::chrono::nanoseconds>(now - previous), update);
        previous = now;
        const int width = window_.framebufferWidth();
        const int height = window_.framebufferHeight();
        if (width > 0 && height > 0) {
            render(width, height, alpha);
            window_.swapBuffers();
        }
    }
}

} // namespace fuhgame

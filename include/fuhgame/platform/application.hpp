#pragma once

#include <fuhgame/core/fixed_step_clock.hpp>
#include <fuhgl/render/forward_renderer.hpp>
#include <fuhgl/window.hpp>

#include <functional>
#include <string>
#include <string_view>

namespace fuhgame {

/// Optional host for a single window and its forward renderer. Create the
/// application before game-owned meshes so GL resources die before the context.
class Application {
public:
    using Update = std::function<void(double stepSeconds)>;
    using Render = std::function<void(int width, int height, double interpolation)>;

    /// Open once, on the thread that will run the loop. Errors describe which
    /// part of startup failed. No graphics context is needed for advanceGameplay.
    bool open(std::string_view title, int width, int height, std::string& error);
    fuhgl::Window& window() noexcept { return window_; }
    fuhgl::render::ForwardRenderer& renderer() noexcept { return renderer_; }

    /// Drive fixed updates from a monotonic wall-time delta. Return the remaining
    /// fraction of a tick for interpolation, including frames with zero updates.
    double advanceGameplay(std::chrono::nanoseconds elapsed, const Update& update);

    /// Poll input, update, render and present until the game or OS closes the window.
    /// Call after open succeeds. Render can request closure after a finite smoke run.
    void run(const Update& update, const Render& render);

private:
    FixedStepClock clock_;
    fuhgl::Window window_;
    fuhgl::render::ForwardRenderer renderer_;
};

} // namespace fuhgame

#pragma once

/// @file loading_screen.hpp
/// @brief The picture with a progress bar while the Player builds a level.

#include <fuhgame/project/native_modules.hpp>
#include <fuhgame/runtime/hud_renderer.hpp>
#include <fuhgame/runtime/loading_progress.hpp>
#include <fuhgl/window.hpp>

#include <array>
#include <chrono>
#include <memory>
#include <optional>
#include <string>

namespace fuhgame::host {

/// Draws between the steps of loading: every call is cheap, at most about 30 pictures per second.
class LoadingScreen {
public:
    /// The steps in the order the Player goes through them.
    enum Step { World, Things, Town, People, Models, Start, Count };

    /// `silent`: nothing is shown (tests without a window to look at), only the times are printed.
    /// `shot`: one picture of the size `width` x `height` as PPM, taken half way.
    LoadingScreen(fuhgl::Window& window, bool silent, std::string shot, int width, int height);
    /// `curtain`: a cutscene ended in this colour; it stays until the level is there, instead of a picture and a bar.
    void begin(const hud::HudLoading& view, const hud::HudFont& font, bool built, const std::optional<std::array<float, 3>>& curtain = {});
    void step(Step step);
    void part(std::size_t done, std::size_t count);
    /// The level is ready; the picture stays until the first one of the game.
    void finish(const std::string& level);

private:
    void draw(bool now);
    void save();

    fuhgl::Window& window_;
    bool silent_ = false, running_ = false, first_ = true;
    std::string shot_;
    int width_ = 0, height_ = 0;
    hud::HudLoading view_;
    std::optional<std::array<float, 3>> curtain_;
    void paint(int width, int height);
    std::unique_ptr<runtime::HudRenderer> renderer_;
    runtime::LoadingProgress progress_;
    std::chrono::steady_clock::time_point drawn_{}, stepped_{};
    int current_ = 0;
    double seconds_[Count] = {};
};

} // namespace fuhgame::host

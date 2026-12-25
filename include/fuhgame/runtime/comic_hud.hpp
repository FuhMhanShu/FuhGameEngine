#pragma once

/// @file comic_hud.hpp
/// @brief Draws hud::GameHud, the menus and the end banner in comic style.

#include <fuhgame/hud/game_hud.hpp>
#include <fuhgame/runtime/play_hud.hpp>

#include <memory>
#include <vector>

namespace fuhgame::runtime {

/// Draws a GameHud. Needs a current GL context.
/// A number that jumps out of something on the screen.
struct HudNumber {
    float x = 0.f, y = 0.f; ///< 0..1, from the top left
    std::string text;
    float age = 0.f;        ///< 0..1 of its life
    float size = 1.f, shift = 0.f;
    bool own = false;       ///< red: the player's side was hit
};

class ComicHud {
public:
    ComicHud();
    ~ComicHud();
    ComicHud(const ComicHud&) = delete;
    ComicHud& operator=(const ComicHud&) = delete;
    bool create(const std::vector<hud::HudPicture>& pictures);
    /// `seconds`: running time, for fading notes. `hover`: pixel of the cursor. `messages` are more notes, `end` the banner.
    void draw(const hud::GameHud& hud, const HudContent& rules, int width, int height, double seconds, float hoverX, float hoverY);
    /// Under the HUD, above the world.
    void drawNumbers(const std::vector<HudNumber>& numbers, int width, int height);
    /// Start screen or pause menu in the same style; clicks as with PlayHud: menuItemRects().
    void drawMenu(const PlayMenu& menu, int width, int height);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace fuhgame::runtime

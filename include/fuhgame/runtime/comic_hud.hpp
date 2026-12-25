#pragma once

/// @file comic_hud.hpp
/// @brief Draws hud::GameHud, the menus and the end banner in comic style.

#include <fuhgame/hud/game_hud.hpp>
#include <fuhgame/runtime/play_hud.hpp>

#include <memory>
#include <vector>

namespace fuhgame::runtime {

/// Draws a GameHud. Needs a current GL context.
class ComicHud {
public:
    ComicHud();
    ~ComicHud();
    ComicHud(const ComicHud&) = delete;
    ComicHud& operator=(const ComicHud&) = delete;
    bool create(const std::vector<hud::HudPicture>& pictures);
    /// `seconds`: running time, for fading notes. `hover`: pixel of the cursor. `messages` are more notes, `end` the banner.
    void draw(const hud::GameHud& hud, const HudContent& rules, int width, int height, double seconds, float hoverX, float hoverY);
    /// Start screen or pause menu in the same style; clicks as with PlayHud: menuItemRects().
    void drawMenu(const PlayMenu& menu, int width, int height);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace fuhgame::runtime

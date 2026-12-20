#pragma once

/// @file play_hud.hpp
/// @brief On-screen display of a play run: the HUD lines of the level's rules
/// (variables and timers marked "hud"), recent messages and the end banner
/// ("Gewonnen!" / "Verloren!"). Shared by the player and the editor's play
/// view. Needs a current GL context; the text layout itself is GL-free.

#include <fuhgame/runtime/game_logic.hpp>

#include <memory>
#include <string>
#include <vector>

namespace fuhgame::runtime {

/// What the HUD shows, as plain text (testable without GL).
struct HudContent {
    std::vector<std::string> lines;     ///< top left ("Münzen: 3")
    std::vector<std::string> messages;  ///< bottom centre, newest last
    std::string banner;                 ///< centre, only when the game is over
    std::string hint;                   ///< under the banner ("R: nochmal")
    bool won = false;
    bool empty() const noexcept { return lines.empty() && messages.empty() && banner.empty(); }
};
/// `extraMessages` (e.g. trigger zone messages) are shown after the rule messages.
HudContent hudContent(const GameLogic* logic, const std::vector<std::string>& extraMessages = {},
                      const std::string& restartHint = "R: nochmal");

class PlayHud {
public:
    PlayHud();
    ~PlayHud();
    PlayHud(const PlayHud&) = delete;
    PlayHud& operator=(const PlayHud&) = delete;
    bool create();
    /// Draws over the bound framebuffer of `width` x `height` pixels; `scale` is the
    /// UI scale (1 = 8 px glyphs; the player uses about height / 270).
    void draw(const HudContent& content, int width, int height, float scale);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace fuhgame::runtime

#pragma once

/// @file play_hud.hpp
/// @brief On-screen display of a play run: the HUD lines of the level's rules
/// (variables and timers marked "hud"), recent messages and the end banner
/// ("Gewonnen!" / "Verloren!"). Shared by the player and the editor's play
/// view. Needs a current GL context; the text layout itself is GL-free.

#include <fuhgame/hud/game_hud.hpp>
#include <fuhgame/runtime/game_logic.hpp>
#include <fuhgame/runtime/play_menu.hpp>

#include <memory>
#include <string>
#include <vector>

namespace fuhgame::runtime {

/// The R restart hint belongs to the host after either end outcome. During
/// play an active native module owns R (for example to charge a tool).
/// Games without a native module retain the traditional R restart key.
inline bool restartKeyStartsFresh(GameOutcome outcome, bool nativeModule) noexcept {
    return outcome != GameOutcome::Playing || !nativeModule;
}

/// What the HUD shows, as plain text (testable without GL).
struct HudContent {
    bool bar = false; ///< `lines` as a bar along the lower edge instead of a panel at the top left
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

using hud::HudRect;
/// Where drawMenu puts the menu items (for mouse hover and clicks). GL-free.
std::vector<HudRect> menuItemRects(const PlayMenu& menu, int width, int height, float scale);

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
    /// Rain streaks across the whole picture, `amount` 0..1, moving with `seconds`.
    void drawRain(float amount, double seconds, int width, int height);
    /// Start screen or pause menu over the dimmed view; nothing when closed.
    void drawMenu(const PlayMenu& menu, int width, int height, float scale);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace fuhgame::runtime

#pragma once

/// @file hud_renderer.hpp
/// @brief Draws hud::GameHud, the menus and the end banner with the font and style the game chose.

#include <fuhgame/hud/game_hud.hpp>
#include <fuhgame/runtime/cinematic.hpp>
#include <fuhgame/runtime/play_hud.hpp>

#include <functional>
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
    bool own = false;       ///< the player's side was hit
};

class HudRenderer {
public:
    HudRenderer();
    ~HudRenderer();
    HudRenderer(const HudRenderer&) = delete;
    HudRenderer& operator=(const HudRenderer&) = delete;
    /// An invalid or empty `font` is replaced by hud::pixelHudFont().
    bool create(const std::vector<hud::HudPicture>& pictures, hud::HudFont font = {});
    const hud::HudFont& font() const;
    /// Forget which notes were shown; pictures and font stay.
    void newLevel();
    /// `seconds`: running time, for fading notes. `hover`: pixel of the cursor. `messages` are more notes, `end` the banner.
    void draw(const hud::GameHud& hud, const HudContent& rules, int width, int height, double seconds, float hoverX, float hoverY);
    /// Called with the ground of HudInventory::hero, between the panel and the slots; the host draws the figure there (FigureView).
    void setFigure(std::function<void(const hud::HudRect& place, int height, double seconds)> draw);
    /// Ground of GameHud::map, from hud::mapGround(); an empty picture removes it.
    void setMapGround(const hud::HudPicture& ground);
    /// Under the HUD, above the world.
    void drawNumbers(const std::vector<HudNumber>& numbers, const hud::HudStyle& style, int width, int height);
    /// A cutscene over the world and instead of the HUD: bars, captions, title, colour. `hint`: how to skip, "" = nothing.
    /// `frame` holds the words to show (texts, no keys).
    /// A picture of CinematicFrame::pictures, by the ID of its track; again = the next one of a film. `still`: stays sharp when it is drawn smaller.
    bool setScenePicture(const std::string& id, int width, int height, const unsigned char* rgba, bool still);
    void dropScenePicture(const std::string& id);
    /// Where the options of a choice are, for clicks.
    static std::vector<hud::HudRect> cinematicOptionRects(std::size_t count, float textSize, int width, int height);
    void drawCinematic(const CinematicFrame& frame, const std::string& hint, const hud::HudStyle& style, int width, int height);
    /// The pointer of a controller, in pixels.
    void drawPointer(float x, float y, int width, int height);
    /// Start screen or pause menu in the same style; clicks as with PlayHud: menuItemRects().
    void drawMenu(const PlayMenu& menu, const hud::HudStyle& style, int width, int height);
    /// The loading screen: picture, title, a bar filled to `share` (0..1) and what is being done.
    void drawLoading(const hud::HudLoading& view, float share, const std::string& step, int width, int height);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace fuhgame::runtime

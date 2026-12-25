#pragma once

/// @file game_hud.hpp
/// @brief A drawn HUD in comic style, described by a native module: stocks with pictures, a clock, two or more modes
/// with their own buttons, speech bubbles. The module says what to show, the engine lays it out, draws it and
/// answers clicks with `runtime::Command{"hud.<id>"}`.

#include <fuhgl/math.hpp>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace fuhgame::hud {

/// Pixel rectangle, (0,0) top left.
struct HudRect {
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    bool contains(float px, float py) const noexcept { return px >= x && px < x + w && py >= y && py < y + h; }
};

/// A square picture, RGBA, 8 bits, rows from the top. Usually from `HudPainter`.
struct HudPicture {
    std::string name;
    int size = 0;
    std::vector<unsigned char> rgba;
};

/// Paints small comic pictures in code: every shape gets an ink outline, a lit and a shaded side.
/// Coordinates 0..1, (0,0) top left.
class HudPainter {
public:
    using Colour = fuhgl::math::Vec3;
    using Point = fuhgl::math::Vec2;
    explicit HudPainter(int size = 96, float ink = 0.035f);
    HudPainter& ellipse(Point middle, Point radius, Colour colour);
    HudPainter& capsule(Point from, Point to, float radiusFrom, float radiusTo, Colour colour);
    HudPainter& polygon(const std::vector<Point>& points, Colour colour, float round = 0.f);
    /// Without outline and shading: eyes, grain, reflections.
    HudPainter& stroke(Point from, Point to, float width, Colour colour);
    HudPainter& dot(Point middle, Point radius, Colour colour);
    HudPicture picture(std::string name) const;

private:
    void paint(const std::function<float(float, float)>& distance, Colour colour, bool outlined);
    int size_, fine_;
    float ink_;
    std::vector<float> rgba_; ///< premultiplied, `fine_` pixels per side
};

/// Something counted, with a picture that may grow with the amount (one log, a few, a pile).
struct HudStock {
    std::string variable;   ///< game or level variable ("game.wood") read by the host; empty: `amount`
    double amount = 0;
    std::vector<std::pair<double, std::string>> pictures; ///< from this amount on, ascending
    std::string suffix;     ///< after the number ("/5")
    std::string picture() const;
};
struct HudCost {
    std::string variable, picture;
    double amount = 0;
    bool enough = true;     ///< set by resolveHud()
};
struct HudButton {
    std::string id;         ///< a click sends `Command{"hud.<id>"}`; "engine.follow" lets the camera follow the hero
    std::string picture, title, key; ///< `key`: letter shown in the corner
    std::vector<HudCost> cost;
    std::string badge;      ///< small number at the picture
    bool enabled = true, chosen = false;
};
struct HudInfo {
    std::string picture, title, text; ///< `text` is wrapped
    float bar = -1.f;       ///< 0..1, below 0: none
    std::string barText;
};
struct HudClock {
    std::string picture, title, text;
    float progress = -1.f;  ///< 0..1, below 0: none
};

struct GameHud {
    std::vector<HudStock> stocks;    ///< top left
    std::vector<HudStock> counters;  ///< top right
    std::optional<HudClock> clock;   ///< top middle
    std::vector<HudButton> corner;   ///< below the counters
    std::vector<HudButton> modes;    ///< tabs above `info`
    std::optional<HudInfo> info;     ///< bottom left
    std::vector<HudButton> actions;  ///< cards along the bottom, at most 6
    std::string warning;             ///< loud, below the clock
    std::vector<std::string> notes;  ///< speech bubbles; each fades some seconds after it first appears
    bool damageNumbers = true;       ///< the damage pops up above whom it hit
    fuhgl::math::Vec3 accent{0.98f, 0.62f, 0.16f}; ///< colour of the current mode
};

/// Fills amounts and `enough` from the rule variables.
void resolveHud(GameHud& hud, const std::function<std::optional<double>(const std::string&)>& value);

/// Pixel rectangles of everything, for drawing and clicks. GL-free.
struct GameHudLayout {
    float scale = 1.f;               ///< pixels per unit; the layout is made for at least 1100 x 620 units
    std::vector<HudRect> stocks, counters, corner, modes, actions;
    HudRect clock, info;
    float notesBottom = 0.f, notesMiddle = 0.f;
};
GameHudLayout layoutGameHud(const GameHud& hud, int width, int height);
/// The button under a pixel, nullptr when there is none.
const HudButton* hudButtonAt(const GameHud& hud, const GameHudLayout& layout, float x, float y);
/// Any part of the HUD: a click there does not reach the world.
bool hudCovers(const GameHud& hud, const GameHudLayout& layout, float x, float y);
const HudButton* hudButton(const GameHud& hud, const std::string& id);

/// Width in pixels of a line in the comic font, `size` = height of its em square.
float comicTextWidth(const std::string& text, float size);
std::vector<std::string> comicWrap(const std::string& text, float size, float width);
/// Glyph picture and metrics for a drawer.
struct ComicGlyph { float x = 0, y = 0, w = 0, h = 0, left = 0, top = 0, advance = 0; };
struct ComicFont { int em = 0, width = 0, height = 0; std::vector<unsigned char> coverage; };
ComicFont comicFont();
/// One entry per character; what the font lacks becomes '?'.
std::vector<ComicGlyph> comicGlyphs(const std::string& text);

} // namespace fuhgame::hud

#pragma once

/// @file comfort.hpp
/// @brief What a player needs to read, tell apart and bear the picture, whatever the style of the game. GL-free, main thread only.

#include <fuhgame/hud/game_hud.hpp>

namespace fuhgame::hud {

struct Comfort {
    float size = 1.f;         ///< factor on the whole HUD, on top of HudStyle::size
    bool clearColours = false;///< blue and orange instead of green and red: told apart with every common colour vision
    bool flashes = true;      ///< false: lightning makes no light and effects do not flash, for players who cannot bear it
    bool hitstop = true; ///< false: figures always follow their animation clock
};
void setComfort(const Comfort& wanted);
const Comfort& comfort();
/// The style as the player wants it.
HudStyle comfortable(HudStyle style);
/// Light on things in the world: "this fits" and "this does not".
fuhgl::math::Vec3 fitLight(bool fits);

} // namespace fuhgame::hud

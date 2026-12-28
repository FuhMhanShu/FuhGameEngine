#pragma once

/// @file pad_pilot.hpp
/// @brief Plays a game made for mouse and keyboard with a controller. Pure: a PadState goes in, what mouse and keys would do comes out.
///
/// Fixed: left stick walks (without a hero to walk it moves the camera), right stick moves the pointer, held left trigger turns the right
/// stick into the camera, A clicks, Start is Esc. In the menu: cross or left stick, A and B. Every other button belongs to the
/// game: "pad" in the controls of game.json (key_map.hpp), one button ("x") or one with a held bumper ("leftbumper+x").

#include <fuhgl/gamepad.hpp>
#include <fuhgl/window.hpp>

#include <map>
#include <set>
#include <string>
#include <vector>

namespace fuhgame::runtime {

/// "x", "leftbumper+x" are names a game may use; a, start, guide and lefttrigger are taken.
bool validPadName(const std::string& name);
/// As printed on it: "X", "LB+X".
std::string padName(const std::string& name);

struct PadSituation {
    bool menu = false;    ///< a menu is open
    bool walking = false; ///< a hero follows the left stick, else the camera does
};
struct PadActions {
    std::vector<fuhgl::Key> keys;          ///< pressed now, as the game asks for them (KeyMap::meaning is not needed)
    float pointerX = 0.f, pointerY = 0.f;  ///< in heights of the window, y down
    bool press = false, release = false;   ///< the left mouse button
    fuhgl::PadStick walk;                  ///< y: away from the camera
    bool halt = false;                     ///< the stick was let go
    float turn = 0.f, tilt = 0.f, zoom = 0.f; ///< camera, -1..1
    bool used = false;                     ///< something happened: show the names of the buttons
};

class PadPilot {
public:
    void bind(const std::string& pad, fuhgl::Key key);
    /// Once per picture. nullptr: no controller; whatever was held is let go.
    PadActions step(const fuhgl::PadState* pad, float seconds, const PadSituation& where);

private:
    std::map<std::string, fuhgl::Key> bound_;
    std::set<std::string> before_;
    fuhgl::Key repeated_ = fuhgl::Key::Unknown; ///< in the menu
    float wait_ = 0.f;
    bool holding_ = false, walked_ = false;
};

} // namespace fuhgame::runtime

#pragma once

/// @file mouse_look.hpp
/// @brief GL-free policy for explicitly requested first-person pointer capture.
namespace fuhgame::host {

struct MouseLookContext {
    bool interactive = false; ///< real running play, not a scripted smoke or finished game
    bool eyes = false;        ///< first-person figure camera, never the strategic view
    bool blocked = true;      ///< menu, modal HUD, or cinematic
    bool gamepad = false;     ///< controller currently owns the input
};

constexpr bool allowsMouseLook(MouseLookContext context) noexcept {
    return context.interactive && context.eyes && !context.blocked && !context.gamepad;
}

/// Only a press while already captured is a gameplay action. The first
/// click obtains capture, release/repeat and non-opt-in modules do nothing.
constexpr bool allowsPrimaryPress(bool allowed, bool alreadyCaptured, bool leftPress, bool optedIn) noexcept {
    return allowed && alreadyCaptured && leftPress && optedIn;
}

/// Track the transition from native capture to a free pointer. The first
/// subsequent absolute event must establish a new origin, not rotate the view.
class MouseLookState {
public:
    bool observe(bool captured) noexcept {
        const bool released = captured_ && !captured;
        captured_ = captured;
        if (released) rebase_ = true;
        return released;
    }
    bool captured() const noexcept { return captured_; }
    bool consumeRebase() noexcept {
        const bool result = rebase_;
        rebase_ = false;
        return result;
    }
private:
    bool captured_ = false;
    bool rebase_ = false;
};

} // namespace fuhgame::host

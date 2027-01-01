#include "../tools/player/mouse_look.hpp"

using namespace fuhgame::host;

int main() {
    // All policy combinations: only unblocked, interactive eyes play with
    // mouse/keyboard permits the explicit request. No GL or window is needed.
    for (unsigned mask = 0; mask < 16; ++mask) {
        const MouseLookContext input{bool(mask & 1), bool(mask & 2), bool(mask & 4), bool(mask & 8)};
        if (allowsMouseLook(input) != (mask == 3)) return 1;
    }
    for (unsigned mask = 0; mask < 16; ++mask)
        if (allowsPrimaryPress(bool(mask & 1), bool(mask & 2), bool(mask & 4), bool(mask & 8)) != (mask == 15)) return 8;
    MouseLookState state;
    if (state.captured() || state.observe(false) || state.consumeRebase()) return 2;
    if (state.observe(true) || !state.captured()) return 3;
    if (state.observe(true) || state.consumeRebase()) return 4;
    if (!state.observe(false) || state.captured()) return 5;
    if (state.observe(false) || !state.consumeRebase() || state.consumeRebase()) return 6;
    if (state.observe(true) || !state.observe(false) || !state.consumeRebase()) return 7;
    return 0;
}

// A controller plays what mouse and keys play: menu, pointer, walking, buttons of the game.
#include <fuhgame/hud/game_hud.hpp>
#include <fuhgame/runtime/key_map.hpp>
#include <fuhgame/runtime/pad_pilot.hpp>
#include <fuhgame/runtime/texts.hpp>

#include <cmath>
#include <iostream>

using namespace fuhgame::runtime;
using fuhgl::Key;
using fuhgl::PadButton;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { ++failures; std::cerr << "FAIL: " << what << '\n'; }
}
fuhgl::PadState with(std::initializer_list<PadButton> down) {
    fuhgl::PadState pad;
    for (const auto button : down) pad.buttons |= 1u << int(button);
    return pad;
}
constexpr float tick = 1.f / 60.f;
using Keys = std::vector<Key>;
} // namespace

int main() {
    check(validPadName("x") && validPadName("leftbumper+x") && validPadName("righttrigger") && validPadName("up"), "names a game may use");
    for (const char* no : {"a", "start", "guide", "lefttrigger", "leftbumper+a", "x+y", "leftbumper+leftbumper", "", "+", "q"}) check(!validPadName(no), no);
    check(padName("leftbumper+x") == "LB+X" && padName("up") == "Hoch", "as printed");

    PadPilot pilot;
    pilot.bind("x", Key::F);
    pilot.bind("leftbumper+x", Key::X);
    pilot.bind("a", Key::Q);
    const PadSituation play{false, true}, menu{true, false}, build{false, false};
    const auto none = fuhgl::PadState{};
    check(!pilot.step(&none, tick, play).used, "at rest");
    auto x = with({PadButton::X}), both = with({PadButton::X, PadButton::LeftBumper}), bumper = with({PadButton::LeftBumper});
    check(pilot.step(&x, tick, play).keys == Keys{Key::F} && pilot.step(&x, tick, play).keys.empty(), "once per press");
    pilot.step(&none, tick, play);
    check(pilot.step(&bumper, tick, play).keys.empty() && pilot.step(&both, tick, play).keys == Keys{Key::X}, "with the bumper held");
    pilot.step(&none, tick, play);

    const auto a = with({PadButton::A}), start = with({PadButton::Start});
    auto act = pilot.step(&a, tick, play);
    check(act.press && !act.release && act.keys.empty(), "A clicks and nothing else");
    check(!pilot.step(&a, tick, play).press, "and holds");
    check(pilot.step(&none, tick, play).release, "and lets go");
    pilot.step(&a, tick, play);
    check(pilot.step(nullptr, tick, play).release, "unplugged: lets go too");
    check(pilot.step(&start, tick, play).keys == Keys{Key::Escape}, "Start opens the menu");
    pilot.step(&none, tick, menu);

    fuhgl::PadState stick;
    stick.leftY = 1.f;
    act = pilot.step(&stick, tick, play);
    check(act.walk.y > .99f && !act.halt && act.keys.empty(), "walks");
    act = pilot.step(&none, tick, play);
    check(act.halt && act.walk.y == 0.f && !pilot.step(&none, tick, play).halt, "stops once");
    pilot.step(&stick, tick, build);
    check(!pilot.step(&none, tick, build).halt, "the camera needs no stop");
    fuhgl::PadState right;
    right.rightX = 1.f;
    act = pilot.step(&right, tick, play);
    check(act.pointerX > 0.f && act.turn == 0.f, "moves the pointer");
    right.leftTrigger = 1.f;
    act = pilot.step(&right, tick, play);
    check(act.pointerX == 0.f && act.turn > .99f, "or the camera");

    const auto down = with({PadButton::Down});
    int steps = 0;
    for (int i = 0; i < 60; ++i) steps += int(pilot.step(&down, tick, menu).keys.size());
    check(steps >= 5 && steps <= 7, "repeats in the menu, first slowly");
    check(pilot.step(&stick, tick, menu).keys == Keys{Key::Up}, "the stick does too");
    pilot.step(&none, tick, menu);
    check(pilot.step(&a, tick, menu).keys == Keys{Key::Enter}, "chooses");
    act = pilot.step(&a, tick, play);
    check(!act.press, "the A that closed the menu does not click behind it");

    KeyMap keys;
    keys.add("f", "Hieb", "x");
    keys.add("n", "Nacht");
    keys.announce(true);
    check(text("{key:f} {key:n}") == "X N", "texts name the button, or the key where there is none");
    check(fuhgame::hud::shownKey("F") == "X" && fuhgame::hud::shownKey("Q") == "Q", "so do pictures of keys");
    keys.announce();
    check(text("{key:f}") == "F" && fuhgame::hud::shownKey("F") == "F", "and back");

    if (failures == 0) std::cout << "pad pilot: ok\n";
    return failures == 0 ? 0 : 1;
}

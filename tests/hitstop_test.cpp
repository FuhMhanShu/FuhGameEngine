#include <fuhgame/runtime/hitstop.hpp>
#include <cstdlib>
#include <iostream>
#include <limits>

using fuhgame::runtime::Hitstop;
void check(bool condition, const char* message) {
    if (!condition) { std::cerr << message << '\n'; std::exit(1); }
}
int main() {
    Hitstop hold;
    check(!hold.active(), "neutral default");
    hold.request(-1.f);
    hold.request(std::numeric_limits<float>::quiet_NaN());
    check(!hold.active(), "invalid requests ignored");
    hold.request(2.f);
    hold.advance(.04f);
    check(hold.active(), "bounded hold is still active");
    hold.request(.075f);
    hold.advance(.036f);
    check(!hold.active(), "repeat does not extend the hold");
    hold.request(.05f);
    check(!hold.active(), "cooldown prevents a second hold");
    hold.advance(.18f);
    hold.request(.05f);
    check(hold.active(), "new request after cooldown");
    hold.clear();
    check(!hold.active(), "reset clears both timers");
    hold.request(.05f);
    check(hold.active(), "reset allows a fresh hit");
    hold.advance(.051f);
    check(!hold.active(), "hold ends after requested duration");
}

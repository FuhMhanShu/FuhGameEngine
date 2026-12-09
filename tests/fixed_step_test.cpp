#include <fuhgame/core/fixed_step_clock.hpp>

#include <cstdlib>
#include <iostream>
#include <stdexcept>

using namespace std::chrono_literals;

namespace {
void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

// Use absolute frame deadlines so all frame schedules cover exactly ten seconds.
// Sample the same gameplay input by simulation tick across all render rates.
void replay(int framesPerSecond) {
    fuhgame::FixedStepClock clock;
    auto previous = 0ns;
    int tick = 0;
    int position = 0;
    for (int frame = 1; frame <= 10 * framesPerSecond; ++frame) {
        const auto deadline = 1'000'000'000ns * frame / framesPerSecond;
        const auto steps = clock.advance(deadline - previous);
        previous = deadline;
        for (int step = 0; step < steps; ++step, ++tick) {
            position += tick < 240 ? 2 : -1;
        }
    }
    require(tick == 600 && position == 120 && clock.interpolation() == 0.0,
            "Frame schedule changed the final gameplay state");
}
}

int main() {
    for (int frameRate : {30, 60, 144}) {
        replay(frameRate);
    }
    fuhgame::FixedStepClock clock({10, 2, 350ms});
    require(clock.stepSeconds() == 0.1, "Fixed delta");
    require(clock.advance(2s) == 2 && clock.interpolation() == 0.5, "Clamp and drop whole backlog");
    require(clock.advance(-1s) == 0 && clock.advance(1ns) == 0, "No deferred backlog");
    clock.setPaused(true);
    const auto beforePause = clock.interpolation();
    require(clock.advance(10s) == 0 && clock.singleStep() == 1, "Paused single step");
    require(clock.interpolation() == beforePause, "Pause changed interpolation");
    clock.setPaused(false);
    clock.setTimeScalePermille(500);
    require(clock.singleStep() == 0 && clock.advance(100ms) == 1, "Fraction survives resume and scaling");
    clock.setTimeScalePermille(0);
    require(clock.advance(300ms) == 0, "Zero scale");
    try {
        fuhgame::FixedStepClock invalid({0, 2, 350ms});
        require(false, "Invalid tick rate accepted");
    } catch (const std::invalid_argument&) {
        // Invalid timing configuration must fail at construction.
    }
}

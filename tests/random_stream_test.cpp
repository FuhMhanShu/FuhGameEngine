#include <fuhgame/core/fixed_step_clock.hpp>
#include <fuhgame/core/random_stream.hpp>

#include <chrono>
#include <cstdint>
#include <iostream>

namespace {
using namespace std::chrono_literals;

// Replay the same movement input for two seconds. Rendering consumes its own
// random stream every frame, while AI and gameplay consume theirs per tick.
std::uint64_t replay(int frameRate, bool extraEffects) {
    fuhgame::RandomStream gameplay(42, "gameplay"), ai(42, "ai"), effects(42, "effects");
    fuhgame::FixedStepClock clock;
    std::uint64_t position = 0, tick = 0, stateHash = 0;
    auto previousDeadline = 0ns;
    for (int frame = 1; frame <= 2 * frameRate; ++frame) {
        const auto deadline = 1'000'000'000ns * frame / frameRate;
        const auto steps = clock.advance(deadline - previousDeadline);
        previousDeadline = deadline;
        effects.next();
        if (extraEffects) {
            effects.next();
        }
        for (int step = 0; step < steps; ++step, ++tick) {
            const auto displacement = 1 + (gameplay.next() & 7);
            position += tick < 60 ? displacement : -displacement;
            stateHash = (stateHash ^ position ^ ai.next()) * 1099511628211ULL;
        }
    }
    return stateHash;
}
}

int main() {
    fuhgame::RandomStream gameplay(42, "gameplay"), ai(42, "ai"), otherSeed(43, "gameplay");
    const auto first = gameplay.next();
    if (first == ai.next() || first == otherSeed.next()) {
        std::cerr << "Changing the stream name or seed must change the reference sequence\n";
        return 1;
    }
    constexpr std::uint64_t expected = 0xf1a3749afe934619ULL;
    for (int frameRate : {30, 60, 144}) {
        if (replay(frameRate, false) != expected || replay(frameRate, true) != expected) {
            std::cerr << "Render cadence or extra effects changed the gameplay replay\n";
            return 1;
        }
    }
}

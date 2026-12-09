#include <fuhgame/core/fixed_step_clock.hpp>

#include <algorithm>
#include <stdexcept>

namespace fuhgame {
namespace {
// Nanoseconds times ticks per second times per-mille scale. Keeping this
// numerator integral avoids drift at rates such as 60 Hz and 144 Hz.
constexpr std::uint64_t unitsPerStep = 1'000'000'000'000ULL;
}

FixedStepClock::FixedStepClock(FixedStepSettings settings) : settings_(settings) {
    // At most 1e9 nanoseconds times two uint16_t factors fits in uint64_t,
    // including the fractional remainder carried over from the previous frame.
    if (settings.ticksPerSecond == 0 || settings.maxStepsPerUpdate == 0 ||
        settings.maxFrameDt.count() <= 0 || settings.maxFrameDt > std::chrono::seconds{1}) {
        throw std::invalid_argument("Invalid fixed-step rate or frame limits");
    }
}

std::uint16_t FixedStepClock::advance(std::chrono::nanoseconds elapsed) noexcept {
    if (paused_ || elapsed.count() <= 0) {
        return 0;
    }
    const auto frameNs = static_cast<std::uint64_t>(std::min(elapsed, settings_.maxFrameDt).count());
    const auto accumulated = remainder_ + frameNs * settings_.ticksPerSecond * scalePermille_;
    remainder_ = accumulated % unitsPerStep;
    return static_cast<std::uint16_t>(
        std::min<std::uint64_t>(accumulated / unitsPerStep, settings_.maxStepsPerUpdate));
}

double FixedStepClock::interpolation() const noexcept {
    return static_cast<double>(remainder_) / unitsPerStep;
}

} // namespace fuhgame

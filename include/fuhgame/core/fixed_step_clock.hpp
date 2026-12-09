#pragma once

#include <chrono>
#include <cstdint>

namespace fuhgame {

struct FixedStepSettings {
    std::uint16_t ticksPerSecond = 60;
    std::uint16_t maxStepsPerUpdate = 8;
    std::chrono::nanoseconds maxFrameDt = std::chrono::milliseconds{250};
};

/// Converts elapsed wall time to a count of fixed gameplay updates. The caller
/// runs gameplay once per returned step, using the same fixed delta every time.
/// Measure elapsed time with a monotonic clock and supply successive differences.
class FixedStepClock {
public:
    /// Rates and limits must be positive. maxFrameDt supports up to one second.
    /// Throws std::invalid_argument for an unsupported configuration.
    explicit FixedStepClock(FixedStepSettings settings = {});

    /// Clamp frame time before scaling. Drop whole steps above the update cap,
    /// preserving the fractional remainder for render interpolation.
    /// Negative durations and time spent paused contribute no new time.
    std::uint16_t advance(std::chrono::nanoseconds elapsed) noexcept;

    /// Pause preserves fractional progress. Call advance even on paused frames
    /// so the caller's next elapsed duration excludes time spent paused.
    void setPaused(bool paused) noexcept { paused_ = paused; }

    /// Issue one gameplay step while paused, independently of scale and remainder.
    /// Returns zero while running. Handle the result just like advance().
    std::uint16_t singleStep() const noexcept { return paused_ ? 1 : 0; }

    /// Change the rate of future time accumulation. 1000 = real time, 500 = half.
    void setTimeScalePermille(std::uint16_t scale) noexcept { scalePermille_ = scale; }

    /// Duration in simulation seconds for each issued gameplay step.
    double stepSeconds() const noexcept { return 1.0 / settings_.ticksPerSecond; }

    /// Fraction of a step already accumulated, in [0, 1).
    double interpolation() const noexcept;

private:
    FixedStepSettings settings_;
    std::uint64_t remainder_ = 0;
    std::uint16_t scalePermille_ = 1000;
    bool paused_ = false;
};

} // namespace fuhgame

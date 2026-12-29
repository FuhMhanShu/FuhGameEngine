#pragma once

/// @file hitstop.hpp
/// @brief Bounded, per-figure presentation timer. Never use it to scale simulation time.
#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {

class Hitstop {
public:
    static constexpr float maximum = .075f; ///< seconds of held pose at most
    static constexpr float spacing = .25f; ///< minimum time between requests on the same figure

    /// A new hit cannot stack with or extend a previous hold.
    void request(float seconds) noexcept {
        if (rest_ > 0.f || !std::isfinite(seconds) || seconds <= 0.f) return;
        left_ = std::min(seconds, maximum);
        rest_ = spacing;
    }
    void advance(float seconds) noexcept {
        if (!std::isfinite(seconds) || seconds <= 0.f) return;
        left_ = std::max(0.f, left_ - seconds);
        rest_ = std::max(0.f, rest_ - seconds);
    }
    bool active() const noexcept { return left_ > 0.f; }
    void clear() noexcept { left_ = rest_ = 0.f; }
private:
    float left_ = 0.f, rest_ = 0.f;
};

} // namespace fuhgame::runtime

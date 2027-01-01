#pragma once

/// @file effect_trails.hpp
/// @brief Where moving effects were a moment ago, for trail layers with
/// `ribbon.seconds` (VFX-C.8). Only the picture. GL-free.

#include <fuhgame/runtime/effect_pool.hpp>

#include <vector>

namespace fuhgame::runtime {

class EffectTrails {
public:
    static constexpr std::size_t maxTrails = 64, maxPoints = 48;
    static constexpr float jump = 8.f; ///< metres in one step: put elsewhere, not flown there
    struct Point { EffectPosition at; double age = 0.0; };

    /// Call after every step of the pool: notes where the layers are and
    /// forgets what is older than their `seconds`, and layers that ended.
    void advance(const EffectPool& pool, double seconds);
    /// From the newest to the oldest; nullptr when nothing is known.
    const std::vector<Point>* find(EffectHandle instance, std::size_t layer) const noexcept;
    void clear() noexcept { trails_.clear(); }
    std::size_t count() const noexcept { return trails_.size(); }

private:
    struct Trail { EffectHandle instance; std::size_t layer = 0; std::vector<Point> points; bool seen = false; };
    std::vector<Trail> trails_;
};

} // namespace fuhgame::runtime

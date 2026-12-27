#pragma once

/// @file loading_progress.hpp
/// @brief How far loading a level is, from steps that take different amounts of time.

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace fuhgame::runtime {

/// Steps in their order, each with the time it usually takes (any unit). The share never goes back.
class LoadingProgress {
public:
    struct Step { std::string text; float weight = 1.f; };
    void start(std::vector<Step> steps) {
        steps_ = std::move(steps);
        current_ = 0;
        share_ = 0.f;
    }
    /// Step `index` begins; the ones before it are done.
    void step(std::size_t index) {
        current_ = std::min(index, steps_.size());
        reach(before(current_));
    }
    /// `done` of `count` parts of the running step are done.
    void part(std::size_t done, std::size_t count) {
        if (current_ >= steps_.size() || count == 0) return;
        const float from = before(current_), to = before(current_ + 1);
        reach(from + (to - from) * float(std::min(done, count)) / float(count));
    }
    float share() const noexcept { return share_; }
    const std::string& text() const noexcept {
        static const std::string none;
        return current_ < steps_.size() ? steps_[current_].text : none;
    }

private:
    float before(std::size_t index) const {
        float all = 0.f, sum = 0.f;
        for (std::size_t i = 0; i < steps_.size(); ++i) {
            const float weight = std::max(0.f, steps_[i].weight);
            all += weight;
            if (i < index) sum += weight;
        }
        return all > 0.f ? sum / all : 0.f;
    }
    void reach(float share) { share_ = std::max(share_, std::clamp(share, 0.f, 1.f)); }

    std::vector<Step> steps_;
    std::size_t current_ = 0;
    float share_ = 0.f;
};

} // namespace fuhgame::runtime

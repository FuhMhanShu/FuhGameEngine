#pragma once

/// @file fluency.hpp
/// @brief Decides when the player saves work per picture: reacts to pictures that take too long and takes a
/// step back that did not help.

#include <algorithm>
#include <cmath>

namespace fuhgame::host {

class Fluency {
public:
    static constexpr double jerky = 0.024; ///< seconds: below about 42 pictures a second movement looks jerky
    /// `tooLong`: seconds a picture may take.
    explicit Fluency(double tooLong = jerky) : tooLong_(tooLong) {}
    static constexpr int settle = 20, measured = 40; ///< pictures skipped after a change, pictures averaged

    /// Once per picture with the time now in seconds. Returns the level to use now: one more than `level`
    /// after `measured` slow pictures, up to `most`. When even the last level gained nothing, the graphics
    /// are not the limit: then it goes back to where it started and stays there. (A single step without a
    /// gain says little: with vertical sync times jump from one screen refresh to the next.)
    int step(double now, int level, int most) {
        const double passed = now - last_;
        last_ = now;
        if (passed > 0.5 || pictures_ < settle) { // loading, a moved window, or fresh targets after a change
            pictures_ = passed > 0.5 ? 0 : pictures_ + 1;
            since_ = now;
            return level;
        }
        if (++pictures_ < settle + measured) return level;
        const double average = (now - since_) / measured;
        pictures_ = settle;
        since_ = now;
        if (average <= tooLong_) { first_ = 0.0; return level; }
        if (given_) return level;
        if (level >= most) {
            if (first_ <= 0.0 || average < first_ * 0.93) return level;
            given_ = true;
            pictures_ = 0;
            return start_;
        }
        if (first_ <= 0.0) { first_ = average; start_ = level; }
        pictures_ = 0;
        return level + 1;
    }

private:
    double tooLong_ = jerky;
    int pictures_ = 0, start_ = 0;
    bool given_ = false;
    double since_ = 0.0, last_ = 0.0, first_ = 0.0; ///< first_: average before the first of the steps in a row
};

/// Scale of the picture's sides so that it has at most `most` pixels (0 = no limit).
inline float pixelScale(int width, int height, double most) {
    const double pixels = double(width) * height;
    return most <= 0.0 || pixels <= most ? 1.f : float(std::sqrt(most / pixels));
}

} // namespace fuhgame::host

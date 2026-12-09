#pragma once

#include <cstdint>
#include <random>
#include <string_view>

namespace fuhgame {

/// A reproducible sequence owned by one gameplay subsystem. Construct each
/// stream once from the session seed and a stable, case-sensitive name such as
/// "gameplay", "ai", or "effects". The name is consumed during construction.
/// Constructing the same pair again restarts the sequence; copying it snapshots
/// the current position. Keep a separate instance per independently updated owner.
class RandomStream {
public:
    RandomStream(std::uint64_t sessionSeed, std::string_view streamName);

    /// Advance this stream by one draw and return all 64 random bits. The
    /// integer engine has a specified sequence across C++17 implementations.
    std::uint64_t next() { return generator_(); }

private:
    std::mt19937_64 generator_;
};

} // namespace fuhgame

#pragma once

/// @file world_fact_observer.hpp
/// @brief Run-local, bounded change detection for exact world fact dependencies.
///
/// This Observer stores only the most recent validated scalar/status per
/// watched address. It never owns gameplay data, calls actions, or delivers
/// callbacks during sampling. Consumers can inspect the same ordered batch.

#include <fuhgame/runtime/world_query.hpp>

#include <cstdint>

namespace fuhgame::runtime {

/// Full structural ordering; namespace, query, scope type and every scope
/// component participate. No concatenated keys, wildcards or fallback.
struct FactAddressLess {
    bool operator()(const FactAddress& left, const FactAddress& right) const noexcept;
};

struct WorldFactChange {
    std::uint64_t tick = 0;
    FactAddress address;
    FactResult previous, current;
};

class WorldFactObserver {
public:
    static constexpr std::size_t maxDependencies = 256;

    /// Replace the exact dependency set atomically. Duplicate addresses are
    /// sampled once; retained dependencies keep their baseline, while new
    /// ones have no baseline. The input itself is bounded to maxDependencies.
    bool setDependencies(const std::vector<FactAddress>& addresses, std::string& error);
    std::size_t dependencyCount() const noexcept { return baselines_.size(); }
    std::uint64_t lastTick() const noexcept { return lastTick_; }

    /// After all world owners finish an eligible fixed tick, sample each
    /// distinct address exactly once in structural order. The first sample
    /// establishes a baseline (no artificial change). Subsequent different
    /// scalar values OR statuses produce one entry each. A successful call
    /// replaces output, even when empty. A rejected call changes nothing.
    /// Strictly increasing, nonzero ticks; gaps are allowed. The caller must
    /// not sample while paused, rebuilding a level or executing actions.
    /// Reader follows the existing read-only WorldQueries contract and must
    /// not reenter this observer. It is borrowed only for this call.
    bool sample(std::uint64_t tick, const FactReader& reader,
                std::vector<WorldFactChange>& output, std::string& error);

    /// Explicit new-run boundary. No subscriptions, baselines or tick remain.
    void reset() noexcept { baselines_.clear(); lastTick_ = 0; }

private:
    using Baselines = std::map<FactAddress, std::optional<FactResult>, FactAddressLess>;
    Baselines baselines_;
    std::uint64_t lastTick_ = 0;
};

} // namespace fuhgame::runtime

#pragma once

#include <fuhgame/project/effect_definition.hpp>

namespace fuhgame::runtime {

/// Graphics-free clock shared by the future effect preview and player adapter.
/// Exposes active half-open layer windows only: no spawn/audio events are
/// dispatched yet. A host owns the instance; stop() is safe on level teardown.
class EffectPlayback {
public:
    /// Validate and snapshot a recipe. A failed start preserves current playback.
    bool start(const project::EffectDefinition& effect, std::string& error);
    void stop() noexcept;
    /// Advance by finite non-negative seconds; invalid delta leaves state intact.
    /// No allocations per tick. Looping timelines wrap even on a large delta.
    bool advance(double deltaSeconds) noexcept;

    bool playing() const noexcept { return playing_; }
    double elapsed() const noexcept { return elapsed_; }
    const project::EffectDefinition& definition() const noexcept { return effect_; }
    /// Query whether the layer at index is currently active (out of range = false).
    bool layerActive(std::size_t index) const noexcept;

private:
    project::EffectDefinition effect_;
    double elapsed_ = 0.0;
    bool playing_ = false;
};

} // namespace fuhgame::runtime

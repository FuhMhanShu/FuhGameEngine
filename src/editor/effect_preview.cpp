#include <fuhgame/editor/effect_preview.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::editor {

bool EffectPreview::start(const project::EffectDefinition& definition, std::string& error) {
    // Registration validates and compiles before retiring the old instance.
    // The single private key bounds the catalog even during repeated edits.
    if (!pool_.registerRecipe("preview", definition, error)) return false;
    pool_.clear();
    handle_ = {};
    open_ = paused_ = false;
    seekRemaining_ = 0;
    seekTarget_ = 0.0;
    accumulator_ = 0.0;
    if (!pool_.start("preview", origin, handle_, error)) {
        pool_.clearRecipes();
        return false;
    }
    definition_ = definition;
    open_ = true;
    return true;
}

bool EffectPreview::refresh(const project::EffectDefinition& definition, std::string& error) {
    if (!open_ || definition_ == definition) return true;
    const bool wasPaused = paused_;
    if (!start(definition, error)) return false;
    paused_ = wasPaused;
    return true;
}

void EffectPreview::stop() noexcept {
    pool_.clearRecipes(); // notify Stop before the host's context disappears
    handle_ = {};
    accumulator_ = 0.0;
    seekRemaining_ = 0;
    seekTarget_ = 0.0;
    open_ = paused_ = false;
}

double EffectPreview::elapsed() const noexcept {
    double seconds = 0.0;
    if (pool_.elapsed(handle_, seconds)) return seconds;
    return open_ ? definition_.duration : 0.0;
}

bool EffectPreview::setPaused(bool paused) noexcept {
    if (!open_ || !active() || seeking()) return false;
    paused_ = paused;
    accumulator_ = 0.0;
    return true;
}

bool EffectPreview::update(double seconds) noexcept {
    if (!std::isfinite(seconds) || seconds < 0.0) return false;
    if (seeking()) { advanceSeek(maxSeekFrameTicks); return true; }
    if (!active() || paused_) return true;
    accumulator_ = std::min(accumulator_ + seconds, maxFrameTicks * fixedStep);
    while (active() && accumulator_ >= fixedStep) {
        accumulator_ -= fixedStep;
        pool_.advance(fixedStep);
    }
    return true;
}

bool EffectPreview::step(unsigned ticks) noexcept {
    if (!paused_ || !active() || ticks == 0 || ticks > maxManualTicks) return false;
    if (seeking()) { advanceSeek(ticks); return true; }
    for (unsigned tick = 0; tick < ticks && active(); ++tick) pool_.advance(fixedStep);
    return true;
}

bool EffectPreview::seek(double seconds, std::string& error) {
    if (!open_ || !std::isfinite(seconds) || seconds < 0.0 || seconds > definition_.duration) {
        error = "Preview seek requires an open preview and seconds within its duration";
        return false;
    }
    // A looping effect's endpoint is exclusive. Never replay through a wrap
    // when scrubbing its first cycle. One-shot end includes its final stop;
    // allow one extra tick to account for accumulated floating-point rounding.
    const double duration = definition_.duration;
    const bool end = !definition_.loop && seconds == duration;
    unsigned ticks = unsigned(std::floor(seconds / fixedStep + 1e-9));
    if (end) ticks = unsigned(std::ceil(duration / fixedStep)) + 1;
    else if (definition_.loop)
        ticks = std::min(ticks, unsigned(std::max(0.0, std::ceil(duration / fixedStep - 1e-9) - 1)));
    // Copy before restarting to avoid depending on an aliased member.
    const auto snapshot = definition_;
    if (!start(snapshot, error)) return false;
    paused_ = true;
    seekTarget_ = seconds;
    seekRemaining_ = ticks;
    return true;
}

void EffectPreview::advanceSeek(unsigned budget) noexcept {
    const unsigned ticks = std::min(budget, seekRemaining_);
    for (unsigned tick = 0; tick < ticks && active(); ++tick) {
        pool_.advance(fixedStep);
        --seekRemaining_;
    }
    if (!active()) seekRemaining_ = 0;
}

} // namespace fuhgame::editor

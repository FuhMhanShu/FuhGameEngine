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
    open_ = paused_ = false;
}

double EffectPreview::elapsed() const noexcept {
    double seconds = 0.0;
    if (pool_.elapsed(handle_, seconds)) return seconds;
    return open_ ? definition_.duration : 0.0;
}

bool EffectPreview::setPaused(bool paused) noexcept {
    if (!open_ || !active()) return false;
    paused_ = paused;
    accumulator_ = 0.0;
    return true;
}

bool EffectPreview::update(double seconds) noexcept {
    if (!std::isfinite(seconds) || seconds < 0.0) return false;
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
    for (unsigned tick = 0; tick < ticks && active(); ++tick) pool_.advance(fixedStep);
    return true;
}

} // namespace fuhgame::editor

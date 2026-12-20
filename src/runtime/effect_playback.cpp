#include <fuhgame/runtime/effect_playback.hpp>

#include <cmath>

namespace fuhgame::runtime {

bool EffectPlayback::start(const project::EffectDefinition& effect, std::string& error) {
    if (!project::validateEffectDefinition(effect, error)) return false;
    effect_ = effect;
    elapsed_ = 0.0;
    playing_ = true;
    return true;
}

void EffectPlayback::stop() noexcept {
    playing_ = false;
    elapsed_ = 0.0;
}

bool EffectPlayback::advance(double deltaSeconds) noexcept {
    if (!std::isfinite(deltaSeconds) || deltaSeconds < 0.0) return false;
    if (!playing_) return true;
    if (effect_.loop) {
        // Reduce first to avoid overflow on a very large finite delta.
        elapsed_ = std::fmod(elapsed_ + std::fmod(deltaSeconds, effect_.duration), effect_.duration);
    } else if (deltaSeconds >= effect_.duration - elapsed_) {
        elapsed_ = effect_.duration;
        playing_ = false;
    } else {
        elapsed_ += deltaSeconds;
    }
    return true;
}

bool EffectPlayback::layerActive(std::size_t index) const noexcept {
    if (!playing_ || index >= effect_.layers.size()) return false;
    const auto& layer = effect_.layers[index];
    return elapsed_ >= layer.start && elapsed_ < layer.end;
}

} // namespace fuhgame::runtime

#include <fuhgame/runtime/effect_sounds.hpp>

#include <algorithm>

namespace fuhgame::runtime {

EffectSounds::~EffectSounds() { silence(); }

void EffectSounds::silence() noexcept {
    if (audio_ && audio_->engine()) for (const auto& voice : voices_) audio_->engine()->stop(voice.sound);
    voices_.clear();
}

void EffectSounds::setAudio(PlayAudio* audio) noexcept {
    silence();
    audio_ = audio;
}

void EffectSounds::setMuted(bool muted) noexcept {
    if (muted && !muted_) silence();
    muted_ = muted;
}

void EffectSounds::begin(const EffectLayerView& view) {
    if (muted_ || !audio_ || !audio_->engine() || view.layer->intensity <= 0.0) return;
    for (auto& voice : voices_) {
        if (voice.instance != view.instance || voice.layer != view.layerIndex || !voice.loop || voice.ending < 0.0) continue;
        voice.ending = -1.0; // the next round of a looping effect: simply go on
        audio_->engine()->setGain(voice.sound, voice.gain);
        return;
    }
    if (voices_.size() >= maxVoices) return;
    const auto& layer = *view.layer;
    audio::PlaySettings settings;
    settings.gain = float(std::min(layer.intensity, maxLoudness));
    settings.pitch = float(layer.sound.pitch);
    settings.loop = layer.sound.loop;
    settings.is3D = !flat_;
    settings.position = {view.position.x, view.position.y, view.position.z};
    settings.minDistance = float(layer.size);
    settings.maxDistance = float(std::clamp(layer.size * 100.0, 20.0, 1000.0));
    const auto sound = audio_->play(layer.assetId, settings);
    if (!sound.valid()) return;
    voices_.push_back({view.instance, view.layerIndex, sound, settings.gain, settings.loop, -1.0});
    ++started_;
}

void EffectSounds::onEffectLayer(EffectTransition transition, const EffectLayerView& view) noexcept {
    if (next_) next_->onEffectLayer(transition, view);
    if (!view.layer || view.layer->kind != project::EffectLayerKind::Sound) return;
    if (transition == EffectTransition::Start) {
        try { begin(view); } catch (...) {} // out of memory: this sound is missing, nothing else
        return;
    }
    for (auto& voice : voices_)
        if (voice.instance == view.instance && voice.layer == view.layerIndex && voice.ending < 0.0) {
            voice.ending = fadeSeconds;
            if (audio_ && audio_->engine() && !voice.loop) audio_->engine()->setGain(voice.sound, 0.f);
        }
}

void EffectSounds::onEffectAdvance(const EffectPool& pool, double seconds) noexcept {
    if (next_) next_->onEffectAdvance(pool, seconds);
    auto* engine = audio_ ? audio_->engine() : nullptr;
    if (voices_.empty() || !engine) return;
    pool.forEachActiveLayer([&](const EffectLayerView& view) {
        if (view.layer->kind != project::EffectLayerKind::Sound) return;
        for (const auto& voice : voices_)
            if (voice.instance == view.instance && voice.layer == view.layerIndex)
                engine->setPosition(voice.sound, {view.position.x, view.position.y, view.position.z});
    });
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [&](Voice& voice) {
        if (!engine->isPlaying(voice.sound)) return true;
        if (voice.ending < 0.0) return false;
        engine->setGain(voice.sound, 0.f); // the engine turns this into a short ramp, no click
        voice.ending -= seconds;
        if (voice.ending >= 0.0) return false;
        engine->stop(voice.sound);
        return true;
    }), voices_.end());
}

} // namespace fuhgame::runtime

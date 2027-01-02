#pragma once

/// @file effect_sounds.hpp
/// @brief Lets the sound layers of running effects be heard. Sits between the
/// effect pool and the picture: every event goes on to `next`. GL-free.

#include <fuhgame/runtime/effect_pool.hpp>
#include <fuhgame/runtime/play_audio.hpp>

namespace fuhgame::runtime {

/// A layer's sound starts with its time window, follows the effect and fades
/// out within a moment when the window ends. A looping sound carries on without
/// a gap when a looping effect starts its next round. Never changes the pool.
class EffectSounds final : public EffectEventSink {
public:
    static constexpr std::size_t maxVoices = 32;      ///< further layers stay silent
    static constexpr double fadeSeconds = 0.06;
    static constexpr double maxLoudness = 4.0;        ///< cap for the layer's intensity

    EffectSounds() = default;
    ~EffectSounds() override;
    EffectSounds(const EffectSounds&) = delete;
    EffectSounds& operator=(const EffectSounds&) = delete;

    /// Receives every event as well, e.g. the particle renderer; null = nobody.
    void setNext(EffectEventSink* next) noexcept { next_ = next; }
    /// Where to play; null = nowhere. Silences what still sounds, so call it with null before the audio goes.
    void setAudio(PlayAudio* audio) noexcept;
    /// True: silence now, and nothing starts until false (a paused or scrubbed preview).
    void setMuted(bool muted) noexcept;
    /// True: the same loudness everywhere, for a preview without a listener.
    void setFlat(bool flat) noexcept { flat_ = flat; }
    void silence() noexcept;

    std::size_t playing() const noexcept { return voices_.size(); }
    std::size_t started() const noexcept { return started_; } ///< since construction

    void onEffectLayer(EffectTransition transition, const EffectLayerView& view) noexcept override;
    void onEffectAdvance(const EffectPool& pool, double seconds) noexcept override;

private:
    struct Voice {
        EffectHandle instance;
        std::size_t layer = 0;
        audio::SoundHandle sound;
        float gain = 1.f;
        bool loop = false;
        double ending = -1.0; ///< seconds left of the fade; negative = not ending
    };
    void begin(const EffectLayerView& view);
    EffectEventSink* next_ = nullptr;
    PlayAudio* audio_ = nullptr;
    std::vector<Voice> voices_;
    std::size_t started_ = 0;
    bool muted_ = false, flat_ = false;
};

} // namespace fuhgame::runtime

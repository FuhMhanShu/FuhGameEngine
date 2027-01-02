#pragma once

/// @file effect_shake.hpp
/// @brief Lets the "shake" layers of running effects nudge the camera. Sits in
/// the chain of effect sinks: every event goes on to `next`. GL-free.

#include <fuhgame/runtime/camera_reaction.hpp>
#include <fuhgame/runtime/effect_pool.hpp>

#include <functional>

namespace fuhgame::runtime {

/// One short nudge when a shake layer begins. Full strength up to the layer's
/// size in metres, nothing from twice that distance on. The picture alone
/// moves: never the world, the camera controller or the pool.
class EffectShake final : public EffectEventSink {
public:
    /// Receives every event as well, e.g. the sounds; null = nobody.
    void setNext(EffectEventSink* next) noexcept { next_ = next; }
    /// What the viewer looks at, asked at the moment of the nudge; null = always near.
    void setViewer(std::function<fuhgl::math::Vec3()> viewer) { viewer_ = std::move(viewer); }
    /// Where the nudges go; null = nowhere. Must outlive this or be taken away.
    void setReaction(CameraReaction* reaction) noexcept { reaction_ = reaction; }

    /// Share of the strength at a distance, 0..1.
    static float reach(double distance, double size) noexcept {
        if (!(distance >= 0.0) || !(size > 0.0)) return 0.f;
        return float(std::clamp(2.0 - distance / size, 0.0, 1.0));
    }

    void onEffectLayer(EffectTransition transition, const EffectLayerView& view) noexcept override {
        if (next_) next_->onEffectLayer(transition, view);
        if (!reaction_ || transition != EffectTransition::Start || !view.layer ||
            view.layer->kind != project::EffectLayerKind::Shake) return;
        float share = 1.f;
        if (viewer_) {
            const auto from = viewer_();
            const double x = view.position.x - from.x, y = view.position.y - from.y, z = view.position.z - from.z;
            share = reach(std::sqrt(x * x + y * y + z * z), view.layer->size);
        }
        if (share > 0.f) reaction_->request(float(view.layer->intensity) * share);
    }
    void onEffectAdvance(const EffectPool& pool, double seconds) noexcept override {
        if (next_) next_->onEffectAdvance(pool, seconds);
    }

private:
    EffectEventSink* next_ = nullptr;
    CameraReaction* reaction_ = nullptr;
    std::function<fuhgl::math::Vec3()> viewer_;
};

} // namespace fuhgame::runtime

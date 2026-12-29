#pragma once

/// @file camera_reaction.hpp
/// @brief Bounded, presentation-only camera feedback without moving the world or the input controller.

#include <fuhgl/cam/camera.hpp>
#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {

/// Collect the strongest request in a fixed tick. Never add impulses together.
/// A refractory period prevents a swarm or rapid spell from shaking continuously.
class CameraReaction {
public:
    static constexpr float duration = .18f;
    static constexpr float minimumInterval = .36f;
    static constexpr float maximumOffset = .012f; ///< fraction of half the viewport height (NDC)

    void request(float strength) noexcept {
        if (std::isfinite(strength)) pending_ = std::max(pending_, std::clamp(strength, 0.f, 1.f));
    }
    void clear() noexcept { pending_ = strength_ = cooldown_ = 0.f; age_ = duration; }
    /// Call once per fixed tick, also when the effect is disabled.
    void step(float seconds, bool enabled) noexcept {
        if (!enabled) { clear(); return; }
        if (std::isfinite(seconds) && seconds > 0.f) {
            age_ = std::min(duration, age_ + seconds);
            cooldown_ = std::max(0.f, cooldown_ - seconds);
        }
        if (pending_ > 0.f && cooldown_ <= 0.f) {
            strength_ = pending_;
            age_ = 0.f;
            cooldown_ = minimumInterval;
        }
        pending_ = 0.f;
    }
    /// Zero at both ends; a quadratic envelope brings the view back to rest.
    /// Horizontal and vertical offsets are in clip coordinates, aspect corrected.
    fuhgl::math::Vec2 offset(float aspect, float elapsed = 0.f) const noexcept {
        if (!(aspect > 0.f) || !std::isfinite(aspect)) return {};
        const float fraction = (age_ + std::clamp(elapsed, 0.f, 1.f / 60.f)) / duration;
        if (!(fraction >= 0.f && fraction < 1.f) || strength_ <= 0.f) return {};
        const float envelope = (1.f - fraction) * (1.f - fraction) * strength_ * maximumOffset;
        const float phase = 12.5663706f * fraction;
        return {std::sin(phase) * envelope / aspect, std::sin(phase * .5f) * envelope * .55f};
    }
private:
    float pending_ = 0.f, strength_ = 0.f, cooldown_ = 0.f, age_ = duration;
};

/// A render-only projection offset. The source view, eye, clipping planes and
/// input controller stay unchanged. World-space overlays use this same camera.
class ReactionCamera final : public fuhgl::Camera {
public:
    ReactionCamera(const fuhgl::Camera& source, const CameraReaction& reaction, bool enabled,
                   float elapsed = 0.f) noexcept
        : source_(source), reaction_(reaction), enabled_(enabled), elapsed_(elapsed) {}
    fuhgl::math::Mat4 view() const override { return source_.view(); }
    fuhgl::math::Mat4 projection(float aspect) const override {
        const auto displacement = enabled_ ? reaction_.offset(aspect, elapsed_) : fuhgl::math::Vec2{};
        const auto original = source_.projection(aspect);
        if (displacement.x == 0.f && displacement.y == 0.f) return original;
        return fuhgl::math::translate({displacement.x, displacement.y, 0.f}) * original;
    }
    fuhgl::math::Vec3 eye() const override { return source_.eye(); }
    float zNear() const override { return source_.zNear(); }
    float zFar() const override { return source_.zFar(); }
    void update(float) override {} ///< never updates the original controller
private:
    const fuhgl::Camera& source_;
    const CameraReaction& reaction_;
    bool enabled_;
    float elapsed_;
};

} // namespace fuhgame::runtime

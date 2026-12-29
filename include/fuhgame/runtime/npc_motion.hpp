#pragma once

/// @file npc_motion.hpp
/// Optional, pre-baked NPC transition clips. The host selects an existing
/// mesh animation; it never blends vertices or changes gameplay time.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace fuhgame::runtime {

/// Shared read-only settings of one model. Each list is ordered by the source
/// clip's phase: walking anchors at i/N (cyclic), striking anchors at i/(N-1)
/// (non-cyclic). One entry means phase zero; empty entries use the old clip.
/// Attack variants span the ENTIRE first attack, aligned to its original
/// gameplay clock. Recovery clips finish at walk frame zero. Death variants
/// span the entire death clip, including its final pose.
struct NpcMotionProfile {
    float walkStride = 0.f; ///< metres per walk cycle, equal to Model::stride
    float recoverySeconds = 0.f; ///< visual-only recovery, 0 disables it
    std::vector<std::string> attacksFromWalk;
    std::vector<std::string> recoveryFromAttack;
    std::vector<std::string> deathsFromWalk, deathsFromAttack;

    bool valid() const noexcept { return std::isfinite(walkStride) && walkStride > 0.f; }
};

enum class NpcMotionClip { Walk, Attack, Recovery };

struct NpcMotionSample {
    NpcMotionClip clip = NpcMotionClip::Walk;
    const std::string* variant = nullptr; ///< borrowed from the shared profile; null = standard model
    float phase = 0.f; ///< normalized to the clip
    bool restartWalk = false; ///< recovery finished; start the visual walk cycle at zero
};

/// Pure visual state. No allocations or per-vertex work on each update.
/// One instance per live figure; reset when its slot is reused.
class NpcMotionState {
public:
    void reset() noexcept { *this = {}; }
    bool attacking() const noexcept { return clip_ == NpcMotionClip::Attack; }

    /// The caller supplies the original, already calculated attack phase.
    /// No time is added to the attack, and interruptions are immediate:
    /// gameplay never waits for a bridge to finish.
    NpcMotionSample advance(const NpcMotionProfile& profile, bool striking, float attackPhase,
                            float walked, float seconds) noexcept {
        const float walkPhase = cycle(walked, profile.walkStride);
        attackPhase = unit(attackPhase);
        if (striking) {
            if (clip_ != NpcMotionClip::Attack) {
                // A new hit may interrupt a recovery. We do not pretend its
                // source pose is a walk pose, so use the ordinary attack then.
                attackVariant_ = clip_ == NpcMotionClip::Walk
                    ? nearest(profile.attacksFromWalk, phase_, true) : none;
            } else if (attackPhase < phase_) {
                // A new round uses the ordinary recurring attack.
                attackVariant_ = none;
            }
            clip_ = NpcMotionClip::Attack;
            phase_ = attackPhase;
            return {clip_, option(profile.attacksFromWalk, attackVariant_), phase_, false};
        }

        if (clip_ == NpcMotionClip::Attack) {
            recoveryVariant_ = nearest(profile.recoveryFromAttack, phase_, false);
            if (option(profile.recoveryFromAttack, recoveryVariant_) &&
                std::isfinite(profile.recoverySeconds) && profile.recoverySeconds > 0.f) {
                clip_ = NpcMotionClip::Recovery;
                recoveryElapsed_ = 0.f; // show the source pose on the first frame
                phase_ = 0.f;
                return {clip_, option(profile.recoveryFromAttack, recoveryVariant_), phase_, false};
            }
        } else if (clip_ == NpcMotionClip::Recovery) {
            recoveryElapsed_ += std::isfinite(seconds) && seconds > 0.f ? seconds : 0.f;
            const auto* variant = option(profile.recoveryFromAttack, recoveryVariant_);
            if (variant && profile.recoverySeconds > 0.f && recoveryElapsed_ < profile.recoverySeconds) {
                phase_ = unit(recoveryElapsed_ / profile.recoverySeconds);
                return {clip_, variant, phase_, false};
            }
            clip_ = NpcMotionClip::Walk;
            phase_ = 0.f;
            return {clip_, nullptr, phase_, true};
        }

        clip_ = NpcMotionClip::Walk;
        phase_ = walkPhase;
        return {clip_, nullptr, phase_, false};
    }

    /// Death immediately takes precedence. Recovery has its own pose space,
    /// so without a matching authored death clip we use the normal death.
    const std::string* deathVariant(const NpcMotionProfile& profile) const noexcept {
        if (clip_ == NpcMotionClip::Walk)
            return option(profile.deathsFromWalk, nearest(profile.deathsFromWalk, phase_, true));
        if (clip_ == NpcMotionClip::Attack)
            return option(profile.deathsFromAttack, nearest(profile.deathsFromAttack, phase_, false));
        return nullptr;
    }

private:
    static constexpr std::size_t none = std::size_t(-1);
    static float unit(float phase) noexcept {
        return std::isfinite(phase) ? std::clamp(phase, 0.f, 1.f) : 0.f;
    }
    static float cycle(float walked, float stride) noexcept {
        if (!std::isfinite(walked) || !std::isfinite(stride) || stride <= 0.f) return 0.f;
        const float phase = walked / stride;
        return std::isfinite(phase) ? phase - std::floor(phase) : 0.f;
    }
    static std::size_t nearest(const std::vector<std::string>& choices, float phase, bool looping) noexcept {
        if (choices.empty()) return none;
        if (choices.size() == 1) return 0;
        const auto count = choices.size();
        const auto anchor = std::size_t(unit(phase) * float(looping ? count : count - 1) + .5f);
        return looping ? anchor % count : std::min(anchor, count - 1);
    }
    static const std::string* option(const std::vector<std::string>& choices, std::size_t anchor) noexcept {
        return anchor < choices.size() && !choices[anchor].empty() ? &choices[anchor] : nullptr;
    }

    NpcMotionClip clip_ = NpcMotionClip::Walk;
    float phase_ = 0.f, recoveryElapsed_ = 0.f;
    std::size_t attackVariant_ = none, recoveryVariant_ = none;
};

} // namespace fuhgame::runtime

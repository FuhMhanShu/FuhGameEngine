#include <fuhgame/runtime/leaving.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {

LeavePose leavePose(Leave::Way way, float share) noexcept {
    constexpr float round = 6.2831853f;
    const float t = std::clamp(share, 0.f, 1.f), eased = t * t * (3.f - 2.f * t);
    LeavePose pose;
    switch (way) {
    case Leave::Way::Vanish: break;
    case Leave::Way::Sink:
        pose.move = {0.05f * std::sin(9.f * round * t) * (1.f - t), -1.1f * eased, 0.f};
        pose.turn = 0.16f * std::sin(5.f * round * t);
        break;
    case Leave::Way::Shrink: {
        const float size = t < 0.25f ? 1.f + 0.35f * std::sin(t * 2.f * round) : 1.f - (t - 0.25f) / 0.75f; // takes a breath first
        pose.scale = {size, size, size};
        pose.turn = 4.f * round * t * t;
        pose.move.y = 0.5f * std::sin(0.5f * round * t);
        break;
    }
    case Leave::Way::Balloon: {
        const float blown = std::min(1.f, t / 0.45f), up = std::max(0.f, (t - 0.3f) / 0.7f);
        const float wobble = 0.07f * std::sin(6.f * round * t) * (1.f - 0.5f * t);
        pose.scale = {1.f + 0.6f * blown + wobble, 1.f + 1.5f * blown - wobble, 1.f + 0.6f * blown + wobble};
        pose.move = {0.35f * std::sin(1.5f * round * up), 3.4f * up * up, 0.f};
        pose.tilt = 0.25f * std::sin(round * up);
        break;
    }
    case Leave::Way::Rocket: {
        const float duck = t < 0.3f ? std::sin(3.1415927f * t / 0.3f) : 0.f, fly = std::max(0.f, (t - 0.3f) / 0.7f);
        pose.scale = {1.f + 0.25f * duck - 0.2f * fly, 1.f - 0.5f * duck + 0.4f * fly, 1.f + 0.25f * duck - 0.2f * fly};
        pose.move = {t < 0.3f ? 0.04f * std::sin(12.f * round * t) : 0.f, 16.f * fly * fly, 0.f};
        pose.turn = 5.f * round * fly * fly;
        break;
    }
    case Leave::Way::Pancake: {
        const float flat = std::min(1.f, t / 0.25f), flip = std::max(0.f, (t - 0.45f) / 0.55f), size = 1.f - flip * flip;
        pose.scale = {(1.f + 0.5f * flat) * size, (1.f - 0.92f * flat) * size, (1.f + 0.5f * flat) * size};
        pose.move.y = 2.2f * std::sin(0.5f * round * flip) + 0.06f;
        pose.tilt = 1.5f * round * flip;
        break;
    }
    }
    return pose;
}

} // namespace fuhgame::runtime

#include <fuhgame/runtime/roaming.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {
using fuhgl::math::Vec3;

namespace {
float random(Roamer& r) { // 0..1, xorshift
    r.seed ^= r.seed << 13;
    r.seed ^= r.seed >> 17;
    r.seed ^= r.seed << 5;
    return float(r.seed & 0xFFFFFFu) / 16777216.f;
}
float flat(const Vec3& a, const Vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }
} // namespace

void startRoaming(Roamer& r, float yaw, const GroundAt& ground) {
    if (r.seed == 0) r.seed = 1;
    r.home.y = ground(r.home.x, r.home.z);
    r.at = r.goal = r.home;
    r.yaw = yaw;
    r.walking = r.away = false;
    r.rest = 1.f + 6.f * random(r); // not all at once
}

void roam(Roamer& r, float seconds, bool day, const WayFree& free, const GroundAt& ground) {
    const bool retire = r.dayOnly && !day;
    if (r.away) {
        if (retire) return;
        r.away = false;
        r.rest = 8.f * random(r); // comes out one after the other
    }
    if (retire) {
        if (flat(r.at, r.home) < 0.4f) { r.away = true; r.walking = false; return; }
        r.goal = r.home; // every stroll starts or ends near home on a free way, so it goes straight back
        r.walking = true;
    } else if (!r.walking) {
        r.rest -= seconds;
        if (!day || r.rest > 0.f) return;
        for (int attempt = 0; attempt < 6 && !r.walking; ++attempt) {
            const float angle = 6.2831853f * random(r), far = r.radius * std::sqrt(random(r));
            const Vec3 goal{r.home.x + far * std::sin(angle), 0.f, r.home.z + far * std::cos(angle)};
            // Free from here and free to home: it always finds back.
            if (flat(goal, r.at) < 1.f || !free(r.at, goal) || !free(goal, r.home)) continue;
            r.goal = goal;
            r.walking = true;
        }
        if (!r.walking) { r.rest = 4.f; return; }
    }
    const float left = flat(r.at, r.goal), step = std::min(left, r.speed * (retire ? 1.8f : 1.f) * seconds);
    if (left > 1e-3f) {
        const float wanted = std::atan2(r.goal.x - r.at.x, r.goal.z - r.at.z);
        const float turn = std::remainder(wanted - r.yaw, 6.2831853f);
        r.yaw = std::remainder(r.yaw + std::clamp(turn, -3.f * seconds, 3.f * seconds), 6.2831853f);
        if (std::fabs(turn) > 0.6f) return; // turns first, then walks
        r.at.x += (r.goal.x - r.at.x) * step / left;
        r.at.z += (r.goal.z - r.at.z) * step / left;
        r.at.y = ground(r.at.x, r.at.z);
        r.walked += step;
    }
    if (left - step < 0.05f && !retire) {
        r.walking = false;
        r.rest = 3.f + 9.f * random(r);
    }
}

} // namespace fuhgame::runtime

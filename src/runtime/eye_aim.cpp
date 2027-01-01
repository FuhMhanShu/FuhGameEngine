#include <fuhgame/runtime/eye_aim.hpp>
#include <fuhglgraphics/scene/picking.hpp>

#include <cmath>

namespace fuhgame::runtime {
using namespace fuhgl::math;
namespace {
bool finite(Vec3 p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); }
}

EyeAimSample probeEyeAim(Vec3 origin, Vec3 direction, float range,
                         const AimWorldQuery& world, const std::vector<AimTarget>& targets) {
    const float magnitude = length(direction);
    if (!finite(origin) || !finite(direction) || !std::isfinite(magnitude) ||
        magnitude < 1e-5f || !std::isfinite(range) || range <= 0.f || range > 200.f || !world)
        return {};
    direction = direction * (1.f / magnitude);
    const Vec3 end = origin + direction * range;
    if (!finite(end)) return {};
    EyeAimSample result{true, false, {}, origin, direction, end, range};
    if (const auto hit = world(origin, end)) {
        if (!std::isfinite(hit->fraction) || hit->fraction < 0.f || hit->fraction > 1.f)
            return {}; // malformed query: do not treat it as unobstructed
        result.world = true;
        result.distance = range * hit->fraction;
        result.point = origin + direction * result.distance;
    }
    const fuhglgraphics::scene::Ray ray{origin, direction};
    for (const auto& target : targets) {
        if (target.id.empty() || !target.bounds.valid()) continue;
        float distance = 0.f;
        if (!fuhglgraphics::scene::rayIntersectAabb(ray, target.bounds.minimum,
                                                   target.bounds.maximum, distance))
            continue;
        if (distance > result.distance || (distance == result.distance &&
            (result.world || (!result.target.empty() && target.id >= result.target)))) continue;
        result.world = false;
        result.target = target.id;
        result.distance = distance;
        result.point = origin + direction * distance;
    }
    return result;
}
} // namespace fuhgame::runtime

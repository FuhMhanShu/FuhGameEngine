#include <fuhgame/runtime/effect_trails.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::runtime {
namespace {
float between(const EffectPosition& a, const EffectPosition& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}
} // namespace

void EffectTrails::advance(const EffectPool& pool, double seconds) {
    if (!std::isfinite(seconds) || seconds < 0.0) return;
    for (auto& trail : trails_) trail.seen = false;
    pool.forEachActiveLayer([&](const EffectLayerView& view) {
        if (view.layer->kind != project::EffectLayerKind::Trail || !view.layer->ribbon || view.layer->ribbon->seconds <= 0.0) return;
        auto trail = std::find_if(trails_.begin(), trails_.end(), [&](const Trail& one) { return one.instance == view.instance && one.layer == view.layerIndex; });
        if (trail == trails_.end()) {
            if (trails_.size() >= maxTrails) return;
            trails_.push_back({view.instance, view.layerIndex, {}, true});
            trail = trails_.end() - 1;
            trail->points.reserve(maxPoints);
        }
        trail->seen = true;
        auto& points = trail->points;
        for (auto& point : points) point.age += seconds;
        if (!points.empty() && !(between(points.front().at, view.position) <= jump)) points.clear();
        // The first point always is where the effect is now. It stays behind as
        // a new one only after a share of the time, so a long trail needs no
        // more of them than a short one.
        const double step = view.layer->ribbon->seconds / double(maxPoints - 3);
        // Held still, as a figure between two of its pictures: no second point there.
        const bool still = !points.empty() && between(points.front().at, view.position) < 0.005f;
        if (still || (points.size() >= 2 && points[1].age < step)) points.front() = {view.position, 0.0};
        else points.insert(points.begin(), {view.position, 0.0});
        const double longest = view.layer->ribbon->seconds;
        while (points.size() > maxPoints || (points.size() > 1 && points.back().age >= longest)) points.pop_back();
    });
    trails_.erase(std::remove_if(trails_.begin(), trails_.end(), [](const Trail& trail) { return !trail.seen; }), trails_.end());
}

const std::vector<EffectTrails::Point>* EffectTrails::find(EffectHandle instance, std::size_t layer) const noexcept {
    for (const auto& trail : trails_) if (trail.instance == instance && trail.layer == layer) return &trail.points;
    return nullptr;
}

} // namespace fuhgame::runtime

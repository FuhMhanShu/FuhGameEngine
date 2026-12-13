#include <fuhgame/physics/trigger_zones.hpp>

namespace fuhgame::physics {

bool overlaps(const Aabb& a, const Aabb& b) noexcept {
    return a.minimum.x < b.maximum.x && b.minimum.x < a.maximum.x && a.minimum.y < b.maximum.y &&
           b.minimum.y < a.maximum.y && a.minimum.z < b.maximum.z && b.minimum.z < a.maximum.z;
}

bool TriggerZones::add(const TriggerZone& zone, std::size_t& index) {
    if (!zone.bounds.valid() || zones_.size() >= 4096) return false;
    index = zones_.size();
    zones_.push_back({zone, false, 0});
    return true;
}

void TriggerZones::update(const Aabb* player, const DynamicBodies* bodies, std::vector<TriggerEvent>& events) {
    for (std::size_t i = 0; i < zones_.size(); ++i) {
        auto& entry = zones_[i];
        const auto filter = entry.zone.filter;
        bool inside = false;
        if (player && filter != TriggerFilter::Bodies) inside = overlaps(*player, entry.zone.bounds);
        if (!inside && bodies && filter != TriggerFilter::Player)
            for (std::size_t b = 0; b < bodies->count() && !inside; ++b)
                inside = !bodies->state(b).lost && overlaps(bodies->bounds(b), entry.zone.bounds);
        if (inside == entry.occupied) continue;
        entry.occupied = inside;
        if (entry.zone.once && entry.fired > 0) continue;
        if (inside) ++entry.fired;
        events.push_back({i, inside});
    }
}

} // namespace fuhgame::physics

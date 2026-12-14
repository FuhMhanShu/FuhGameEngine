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

void TriggerZones::update(const Aabb* player, const DynamicBodies* bodies, std::vector<TriggerEvent>& events, bool reportStay) {
    for (std::size_t i = 0; i < zones_.size(); ++i) {
        auto& entry = zones_[i];
        const auto filter = entry.zone.filter;
        bool inside = false;
        if (player && filter != TriggerFilter::Bodies) inside = overlaps(*player, entry.zone.bounds);
        if (!inside && bodies && filter != TriggerFilter::Player)
            for (std::size_t b = 0; b < bodies->count() && !inside; ++b)
                inside = !bodies->state(b).lost && overlaps(bodies->bounds(b), entry.zone.bounds);
        report(i, inside, events, reportStay);
    }
}


void TriggerZones::updateNative(World& solver, std::vector<TriggerEvent>& events, bool reportStay) {
    for (std::size_t i = 0; i < zones_.size(); ++i) {
        const auto& zone = zones_[i].zone;
        RigidBodyDescription query;
        query.motion = MotionType::Static;
        query.halfExtents = (zone.bounds.maximum - zone.bounds.minimum) * .5f;
        query.pose.position = zone.bounds.minimum + query.halfExtents;
        // Both actual player and gameplay bodies accept this query group;
        // never include terrain, doors or other static objects in the sensor.
        query.layer = dynamicLayer;
        query.mask = zone.filter == TriggerFilter::Player ? characterLayer :
                     zone.filter == TriggerFilter::Bodies ? dynamicLayer : characterLayer | dynamicLayer;
        report(i, !solver.overlap(query).empty(), events, reportStay);
    }
}

void TriggerZones::report(std::size_t index, bool inside, std::vector<TriggerEvent>& events, bool reportStay) {
    auto& entry = zones_[index];
    if (inside == entry.occupied) {
        if (inside && reportStay && !(entry.zone.once && entry.fired > 0))
            events.push_back({index, false, TriggerPhase::Stay});
        return;
    }
    entry.occupied = inside;
    if (entry.zone.once && entry.fired > 0) return;
    if (inside) ++entry.fired;
    events.push_back({index, inside, inside ? TriggerPhase::Enter : TriggerPhase::Exit});
}

} // namespace fuhgame::physics

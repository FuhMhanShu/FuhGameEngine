#include <fuhgame/physics/trigger_zones.hpp>

#include <cmath>

namespace fuhgame::physics {

bool overlaps(const Aabb& a, const Aabb& b) noexcept {
    return a.minimum.x < b.maximum.x && b.minimum.x < a.maximum.x && a.minimum.y < b.maximum.y &&
           b.minimum.y < a.maximum.y && a.minimum.z < b.maximum.z && b.minimum.z < a.maximum.z;
}

bool overlaps(const OrientedBox& a, const Aabb& b) noexcept {
    // Separating axis test: the 3 axes of the AABB, the 3 of the oriented box
    // and their 9 cross products. Degenerate (parallel) cross axes are skipped.
    using fuhgl::math::Vec3;
    const auto rotation = fuhgl::math::toMat3(a.orientation);
    // Mat3 is indexed (column, row); column i is the box's local axis i in world space.
    const Vec3 axesA[3] = {{rotation(0, 0), rotation(0, 1), rotation(0, 2)},
                           {rotation(1, 0), rotation(1, 1), rotation(1, 2)},
                           {rotation(2, 0), rotation(2, 1), rotation(2, 2)}};
    const Vec3 axesB[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const Vec3 halfA = a.halfExtents, halfB = (b.maximum - b.minimum) * .5f;
    const Vec3 delta = (b.minimum + b.maximum) * .5f - a.center;
    const auto separated = [&](Vec3 axis) {
        const float length = std::sqrt(axis.x * axis.x + axis.y * axis.y + axis.z * axis.z);
        if (!(length > 1e-6f)) return false;
        axis = axis * (1.f / length);
        float ra = 0.f, rb = 0.f;
        for (int i = 0; i < 3; ++i) {
            ra += halfA[i] * std::fabs(axesA[i].x * axis.x + axesA[i].y * axis.y + axesA[i].z * axis.z);
            rb += halfB[i] * std::fabs(axesB[i].x * axis.x + axesB[i].y * axis.y + axesB[i].z * axis.z);
        }
        return std::fabs(delta.x * axis.x + delta.y * axis.y + delta.z * axis.z) >= ra + rb;
    };
    for (int i = 0; i < 3; ++i) if (separated(axesA[i]) || separated(axesB[i])) return false;
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) if (separated(fuhgl::math::cross(axesA[i], axesB[j]))) return false;
    return true;
}

bool TriggerZones::add(const TriggerZone& zone, std::size_t& index) {
    if (zones_.size() >= 4096) return false;
    TriggerZone stored = zone;
    if (stored.oriented) {
        if (!stored.oriented->valid()) return false;
        stored.bounds = stored.oriented->enclosing();
    }
    if (!stored.bounds.valid()) return false;
    index = zones_.size();
    zones_.push_back({stored, false, 0});
    return true;
}

void TriggerZones::update(const Aabb* player, const DynamicBodies* bodies, std::vector<TriggerEvent>& events, bool reportStay) {
    for (std::size_t i = 0; i < zones_.size(); ++i) {
        auto& entry = zones_[i];
        const auto filter = entry.zone.filter;
        bool inside = false;
        const auto& oriented = entry.zone.oriented;
        const auto hits = [&](const Aabb& box) {
            return oriented ? overlaps(*oriented, box) : overlaps(box, entry.zone.bounds);
        };
        if (player && filter != TriggerFilter::Bodies) inside = hits(*player);
        if (!inside && bodies && filter != TriggerFilter::Player)
            for (std::size_t b = 0; b < bodies->count() && !inside; ++b)
                inside = !bodies->state(b).lost && hits(bodies->bounds(b));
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
        if (zone.oriented) {
            query.halfExtents = zone.oriented->halfExtents;
            query.pose.position = zone.oriented->center;
            query.pose.orientation = zone.oriented->orientation;
        }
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

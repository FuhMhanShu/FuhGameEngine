#pragma once

#include <fuhgame/physics/collision_types.hpp>
#include <fuhgame/physics/dynamic_bodies.hpp>

#include <cstddef>
#include <vector>

namespace fuhgame::physics {

/// What may set off a trigger zone.
enum class TriggerFilter { Player, Bodies, Any };

struct TriggerZone {
    Aabb bounds;
    TriggerFilter filter = TriggerFilter::Player;
    bool once = true; ///< fires its first enter only, then is spent
};

enum class TriggerPhase { Enter, Stay, Exit };

struct TriggerEvent {
    std::size_t zone = 0;
    bool enter = true; ///< compatibility flag; true only for Enter
    TriggerPhase phase = TriggerPhase::Enter;
};

/// Axis-aligned trigger volumes. update() compares the occupants of each zone
/// with the previous tick and reports enter (first occupant arrived) and exit
/// (last occupant left) events in zone order, plus Stay if requested. A spent "once" zone stays
/// silent. Deterministic and GL-free.
class TriggerZones {
public:
    bool add(const TriggerZone& zone, std::size_t& index);
    std::size_t count() const noexcept { return zones_.size(); }
    const TriggerZone& zone(std::size_t index) const noexcept { return zones_[index].zone; }
    bool occupied(std::size_t index) const noexcept { return zones_[index].occupied; }
    /// Enter events so far.
    unsigned fired(std::size_t index) const noexcept { return zones_[index].fired; }
    bool spent(std::size_t index) const noexcept { return zones_[index].zone.once && zones_[index].fired > 0; }
    /// `player` may be null (no player); `bodies` may be null.
    void update(const Aabb* player, const DynamicBodies* bodies, std::vector<TriggerEvent>& events, bool reportStay = false);
    /// Native query using actual convex objects on the character/dynamic
    /// layers. A trigger remains an axis-aligned authored box; its occupants
    /// must overlap the real capsule, sphere or oriented box.
    void updateNative(World& solver, std::vector<TriggerEvent>& events, bool reportStay = false);

private:
    struct Entry {
        TriggerZone zone;
        bool occupied = false;
        unsigned fired = 0;
    };
    void report(std::size_t index, bool inside, std::vector<TriggerEvent>& events, bool reportStay);
    std::vector<Entry> zones_;
};

/// True when two boxes overlap (touching faces do not count).
bool overlaps(const Aabb& a, const Aabb& b) noexcept;

} // namespace fuhgame::physics

#pragma once

/// @file siting.hpp
/// @brief Places that only exist while playing, and looking for one with the mouse: free building.

#include <fuhgame/entity/registry.hpp>
#include <fuhgame/runtime/module_scene.hpp>
#include <fuhgame/runtime/npc_agents.hpp>

#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace fuhgame::runtime {

/// A module's own entity: a placement made at run time. Everything that names a placement (`Prop`, `Obstacle`,
/// `Attacker`, `Fire`, `PickTarget`, `Lamp` ...) finds it from the same tick on. Destroy the entity to remove it.
/// Placements of the level keep their names: a `Site` of the same name is ignored.
struct Site {
    std::string id;
    fuhgl::math::Vec3 at;
    float turn = 0.f; ///< degrees around the vertical axis, as in a level
};

/// While such an entity exists the player looks for a place: a ghost of `model` follows the mouse, green where it fits.
/// A left click creates `Picked` with `ground`, `at` and `fits`; a click on a `PickTarget` reports that one as always.
struct Siting {
    std::string model;                ///< `Model` shown as a ghost
    float halfX = 1.5f, halfZ = 1.5f; ///< footprint in metres, turned by `turn`; must be walkable everywhere
    float height = 2.f;               ///< metres; no wall, eave or roof may be inside or above the footprint
    float turn = 0.f;                 ///< degrees; the module may change it any time
    float steep = 1.4f;               ///< largest difference in height within the footprint
    float range = 0.f;                ///< > 0: a ring of this radius on the ground, e.g. how far a tower shoots
    float apart = 1.f;                ///< metres kept free to the discs of all `PickTarget`s
    std::vector<std::pair<std::string, float>> away; ///< not this close (metres) to these placements, e.g. where enemies appear
    // Set by the host:
    bool over = false;                ///< the mouse is on the ground
    bool fits = false;
    fuhgl::math::Vec3 at;
};

/// Adds, moves and removes the sites among the placements. `own` remembers which names came from sites; keep it next to them.
void syncSites(entity::Registry& registry, ModuleAnchors& anchors, std::map<std::string, bool>& own);
/// The same for a host with its own list of placements; `turn` in radians.
struct SiteStore {
    std::function<bool(const std::string&)> has;
    std::function<void(const std::string&, fuhgl::math::Vec3 at, float turn)> put;
    std::function<void(const std::string&)> drop;
};
void syncSites(entity::Registry& registry, const SiteStore& store, std::map<std::string, bool>& own);

/// Whether the footprint stands on walkable, fairly even ground. `at.y` becomes its highest point, so that nothing sinks in.
bool siteFits(const NavGrid& grid, fuhgl::math::Vec3& at, const Siting& siting);

/// Collision of the whole body, call it after siteFits(): nothing solid between the ground and `height`, and open sky above.
bool siteClear(const physics::CollisionWorld& collision, fuhgl::math::Vec3 at, const Siting& siting);

} // namespace fuhgame::runtime

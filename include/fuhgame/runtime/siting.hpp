#pragma once

/// @file siting.hpp
/// @brief Places that only exist while playing, and looking for one with the mouse: free building.

#include <fuhgame/entity/registry.hpp>
#include <fuhgame/runtime/module_scene.hpp>
#include <fuhgame/runtime/npc_agents.hpp>
#include <fuhgame/runtime/strategy_view.hpp>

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
    /// Lines, e.g. walls: > 0 is the length of one piece along its X axis. The module sets `started` and `from` after the
    /// first click, then the pieces run from there to the mouse and the next click reports them all. Holding the button and dragging does the same.
    float piece = 0.f;
    int most = 12;                    ///< longest line in pieces
    float slack = 1.1f;               ///< metres at both ends of a piece that may touch other things: corners, house walls
    float snap = 2.f;                 ///< ends stick to the ends of long `Obstacle`s this close
    bool started = false;
    fuhgl::math::Vec3 from;
    // Set by the host:
    std::vector<SitePiece> pieces;    ///< of the line; `at` is its end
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

/// Pieces from `from` towards `to`: the last one ends at `to` (they overlap a little), at least one whole piece, at most `siting.most`.
/// `to` becomes the real end. Heights and `fits` stay for the host.
std::vector<SitePiece> linePieces(fuhgl::math::Vec3 from, fuhgl::math::Vec3& to, const Siting& siting);

/// siteFits() and siteClear() for a piece: without its `slack` ends, at the height of the ground in its middle, so that it can lean on a slope.
bool pieceFits(const NavGrid& grid, const physics::CollisionWorld& collision, SitePiece& piece, const Siting& siting);

/// Metres on the ground from a point to the middle line of a piece.
float pieceDistance(const SitePiece& piece, const Siting& siting, fuhgl::math::Vec3 point);

} // namespace fuhgame::runtime

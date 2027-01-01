#pragma once

/// @file leaving.hpp
/// @brief How a defeated figure vanishes after it has fallen, and effects that last.

#include <fuhgl/math/vec.hpp>

#include <string>

namespace fuhgame::runtime {

/// After `deathModel` has played the body lies for `rest` seconds, then leaves in `seconds`. Part of a `SpawnRequest`.
struct Leave {
    enum class Way {
        Vanish,  ///< simply gone
        Sink,    ///< wriggles into the ground
        Shrink,  ///< spins like a top and gets smaller
        Balloon, ///< swells, floats up and bursts
        Rocket,  ///< ducks and shoots into the sky
        Pancake  ///< goes flat like a pancake and flips away
    };
    Way way = Way::Vanish;
    float rest = 2.2f, seconds = 1.f;
    std::string impact; ///< effect or `Model` played where it vanishes, like Attacker::impact; heard as "hit.<impact>"
};

/// Change of a lying body at `share` 0..1 of its way out: added to its place, turned around the vertical and its long axis, scaled.
struct LeavePose {
    fuhgl::math::Vec3 move{}, scale{1.f, 1.f, 1.f};
    float turn = 0.f, tilt = 0.f; ///< radians
};
LeavePose leavePose(Leave::Way way, float share) noexcept;

/// A module's own entity: an effect asset (.vfx.json) at a placement for as long as the entity exists, e.g. a portal, a chimney, a fountain.
/// `offset` turns with the placement and may change any time; the particles already there stay behind, so a moving one draws a trail.
/// Starts again when its time is over, unless `once`. Nothing appears while particles are switched off.
struct LastingEffect {
    std::string at;     ///< placement; with a `socket` the name of a spawned NPC or "hero"
    std::string effect; ///< manifest ID
    fuhgl::math::Vec3 offset{};
    bool once = false;
    std::string socket{}; ///< body part of that figure (`ModelSocket::name`), e.g. a torch in a hand; gone with the figure
};

} // namespace fuhgame::runtime

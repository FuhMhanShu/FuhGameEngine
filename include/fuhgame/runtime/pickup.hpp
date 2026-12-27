#pragma once

/// @file pickup.hpp
/// @brief Things that lie on the ground until the `Hero` walks over them, e.g. what a beaten foe drops. GL-free.

#include <fuhgame/entity/registry.hpp>
#include <fuhgame/runtime/combat.hpp>

#include <string>
#include <vector>

namespace fuhgame::runtime {

/// A module's own entity. It floats and turns above `point`; the host destroys it once it is taken or its time is up.
struct Pickup {
    std::string id;           ///< the module's name for it, returned in `Taken`
    std::string model;        ///< name of a `Model`; its frames loop
    fuhgl::math::Vec3 point;  ///< on the ground
    float reach = 1.4f;       ///< metres on the ground at which a standing `Hero` takes it
    float seconds = 0.f;      ///< how long it lies, 0 = for good; it blinks in the last three
    float height = 0.9f;      ///< metres above the ground
    std::string effect;       ///< `Model` or effect asset played once where it is taken
    float age = 0.f;          ///< set by the host

    fuhgl::math::Vec3 position() const noexcept; ///< floats up and down
    float yaw() const noexcept;
    bool visible() const noexcept;               ///< false while it blinks away
};

/// The `Hero` took a `Pickup`. The module destroys it.
struct Taken {
    std::string id;
    fuhgl::math::Vec3 at;
};

/// One fixed tick for every Pickup. Call after runHeroes(). `impacts` gets the effects.
void runPickups(entity::Registry& registry, float seconds, std::vector<Impact>* impacts = nullptr);

} // namespace fuhgame::runtime

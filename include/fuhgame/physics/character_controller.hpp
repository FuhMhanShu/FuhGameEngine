#pragma once

#include <fuhgame/physics/collision_world.hpp>

namespace fuhgame::physics {

struct CharacterSettings {
    float radius = 0.35f;
    float height = 1.8f;       ///< complete standing height, feet to top
    float walkSpeed = 5.f;
    float gravity = 9.81f;
    float jumpSpeed = 5.f;
    float stepHeight = 0.35f;
    float maxSlopeDegrees = 45.f;
    LayerMask collisionMask = allLayers;
};

struct CharacterState {
    fuhgl::math::Vec3 feet{};
    float verticalVelocity = 0.f;
    bool grounded = false;
};

/// First kinematic character controller: exact generator height under the feet
/// and conservative upright capsule envelope against static boxes/mesh triangles. Axis sweeps
/// use bounded substeps and slide along blocked axes. No GL, dynamic bodies,
/// exact capsule sweeps, swimming or moving-platform support yet.
class CharacterController {
public:
    explicit CharacterController(CharacterSettings settings = {}) noexcept : settings_(settings) {}
    const CharacterSettings& settings() const noexcept { return settings_; }
    /// Place on terrain (reject invalid/occupied positions). No arbitrary
    /// spawn penetration recovery; caller must choose a free standing position.
    bool spawn(const CollisionWorld& world, float x, float z, CharacterState& state) const noexcept;
    /// Fixed tick; movement is world X/Z in [-1,1] (clamped to unit length).
    /// Jump is a press edge. Invalid input or excessive tick leaves state intact.
    bool step(const CollisionWorld& world, CharacterState& state, fuhgl::math::Vec2 movement,
              bool jump, float seconds) const noexcept;
private:
    bool validSettings() const noexcept;
    CharacterSettings settings_;
};

} // namespace fuhgame::physics

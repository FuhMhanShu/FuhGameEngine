#pragma once

#include <fuhgame/physics/collision_world.hpp>
#include <fuhgame/physics/world.hpp>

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
    float sprintMultiplier = 1.5f; ///< fixed-tick horizontal speed factor, finite in [1, 3]
    float crouchHeightFactor = .65f; ///< fraction of standing height, clamped to capsule diameter
    float crouchSpeedFactor = .55f; ///< fraction of walking speed, finite in [.1, 1]
};

struct CharacterState {
    fuhgl::math::Vec3 feet{};
    float verticalVelocity = 0.f;
    bool grounded = false;
};

/// Kinematic character controller. The legacy SDK path uses the generator
/// height and conservative CPU envelope; the native runtime uses convex
/// capsule sweeps against actual Bullet shapes. Both stay GL-free and keep
/// fixed-step input, step height, jump and resident-chunk safety gating.
class CharacterController {
public:
    explicit CharacterController(CharacterSettings settings = {}) noexcept : settings_(settings) {}
    const CharacterSettings& settings() const noexcept { return settings_; }
    /// A tick-local copy with changed horizontal speed only. Always derive from the base controller.
    CharacterController forSprint(bool sprint) const noexcept;
    /// A tick-local lower and slower copy. Always derive from the standing base controller.
    CharacterController forCrouch(bool crouch) const noexcept;
    /// Place on terrain (reject invalid/occupied positions). No arbitrary
    /// spawn penetration recovery; caller must choose a free standing position.
    bool spawn(const CollisionWorld& world, float x, float z, CharacterState& state) const noexcept;
    /// The character has room at its place and is not below the ground, for example after the level changed.
    bool stands(const CollisionWorld& world, const CharacterState& state) const noexcept;
    /// Fixed tick; movement is world X/Z in [-1,1] (clamped to unit length).
    /// Jump is a press edge. Invalid input or excessive tick leaves state intact.
    bool step(const CollisionWorld& world, CharacterState& state, fuhgl::math::Vec2 movement,
              bool jump, float seconds) const noexcept;
    /// Build the same capsule for movement, native player proxy and push probes.
    RigidBodyDescription capsuleAt(fuhgl::math::Vec3 feet) const noexcept;
    /// Refine the existing spawn candidate onto actual native support, without
    /// mutating the world. The legacy placement search and level bounds remain.
    bool alignNative(const CollisionWorld& source, World& solver, CharacterState& state) const;
    /// Read-only clearance of this capsule at the unchanged feet position.
    /// A missing resident chunk or an invalid capsule is never accepted.
    bool canOccupyNative(const CollisionWorld& source, World& solver, const CharacterState& state) const;
    /// Native fixed tick. The borrowed solver must already mirror the source.
    /// The native player layer is excluded so the player never hits itself.
    bool stepNative(const CollisionWorld& source, World& solver, CharacterState& state,
                    fuhgl::math::Vec2 movement, bool jump, float seconds) const;
    /// Actual current walkable native support, not a follower box or proximity.
    std::optional<WorldRayHit> nativeSupport(World& solver, const CharacterState& state) const;
    /// Follow the measured rigid motion of a supporting body (including rotation).
    /// The upright capsule is swept against every other collider, then support
    /// is rechecked. Lost or unwalkable supports detach. Returns false if the
    /// support traps the rider with no collision-free result (e.g. crushing).
    bool carryNative(const CollisionWorld& source, World& solver, CharacterState& state,
                     BodyHandle support, const BodyPose& previousPose) const;
private:
    bool validSettings() const noexcept;
    CharacterSettings settings_;
};

} // namespace fuhgame::physics

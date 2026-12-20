#pragma once

#include <fuhgame/physics/collision_world.hpp>

#include <fuhgame/physics/static_world_bridge.hpp>

#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

namespace fuhgame::physics {

enum class BodyShape { Box, Ball, Capsule, Cylinder };
const char* bodyShapeName(BodyShape shape) noexcept;

/// A dynamic primitive that falls, bounces, slides and is pushed.
/// Capsule/cylinder are native Bullet shapes; the lightweight solver uses their AABB.
/// Rotation is supported by the optional Bullet runtime.
struct BodySettings {
    BodyShape shape = BodyShape::Box;
    fuhgl::math::Vec3 halfExtents{0.5f, 0.5f, 0.5f}; ///< round: x=z radius, y=half total height
    float mass = 1.f;     ///< kilograms, 0.05 .. 1000
    float bounce = 0.3f;  ///< restitution 0..1 (0 = no bounce)
    float friction = 0.5f; ///< 0..1 (balls roll: they lose much less speed)
    /// Native translational CCD, on by default for gameplay. The lightweight
    /// solver keeps its existing adaptive substeps instead.
    bool continuousCollision = true;
    bool valid() const noexcept;
};

struct BodyState {
    fuhgl::math::Vec3 center{}, velocity{};
    bool grounded = false; ///< resting on ground, a box or another body
    bool lost = false;     ///< fell out of the world; no longer simulated
    fuhgl::math::Quat orientation{}; ///< centre-of-mass rotation; identity in the lightweight solver
    fuhgl::math::Vec3 angularVelocity{};
};

/// A collision faster than 1 m/s in the last step (for sounds and effects).
struct BodyImpact {
    std::size_t body = 0;
    float speed = 0.f;
};

/// Dynamic-body collection with the lightweight CPU solver by default,
/// or explicitly selected Bullet. Both use a CollisionWorld:
/// terrain heightfield, static boxes and resident mesh chunks (floor rays
/// down, wall rays sideways), one optional kinematic obstacle (the player)
/// and each other (legacy non-ball shapes as AABBs, Bullet as rotated shapes). Every body
/// owns a box on dynamicLayer in the world, kept at its bounds, so the
/// character controller collides with it. GL-free; call on one thread.
class DynamicBodies {
public:
    static constexpr std::size_t maxBodies = 512;
    static constexpr float gravity = 9.81f;

    /// Select Bullet for an empty collection. No implicit fallback if its
    /// creation fails. The world must outlive the collection. Direct users
    /// retain the lightweight solver unless they explicitly opt in.
    bool enableBullet(CollisionWorld& world);
    bool usingBullet() const noexcept { return bool(bullet_); }
    /// Synchronize native static geometry for queries before moving the
    /// character. Do not register bodies through this borrowed pointer.
    World* queryWorld(CollisionWorld& source);
    /// Resolve a live solver handle to a gameplay body, if owned here.
    std::optional<std::size_t> bodyIndex(BodyHandle handle) const noexcept;

    /// Connect two live gameplay bodies without exposing mutable solver handles.
    /// The caller specifies a world frame; Bullet owns the actual constraint.
    std::optional<JointHandle> connect(std::size_t a, std::size_t b, JointType type,
                                       const BodyPose& frame, std::optional<HingeLimits> limits = {}, std::optional<HingeMotor> motor = {},
                                       std::optional<SliderLimits> sliderLimits = {}, std::optional<SliderMotor> sliderMotor = {},
                                       std::optional<SpringSettings> spring = {},
                                       std::optional<JointBreakLimits> breakLimits = {});
    /// Connect a live dynamic body to the actual mirrored static box.
    /// staticFirst preserves the authored A/B order and hinge angle sign.
    std::optional<JointHandle> connectToStatic(std::size_t dynamic, std::size_t staticBox, bool staticFirst,
        JointType type, const BodyPose& frame, std::optional<HingeLimits> limits = {}, std::optional<HingeMotor> motor = {},
                                       std::optional<SliderLimits> sliderLimits = {}, std::optional<SliderMotor> sliderMotor = {},
                                       std::optional<SpringSettings> spring = {},
                                       std::optional<JointBreakLimits> breakLimits = {});
    bool setHingeMotor(JointHandle handle, std::optional<HingeMotor> motor);
    bool setSliderMotor(JointHandle handle, std::optional<SliderMotor> motor);
    std::optional<JointState> jointState(JointHandle handle) const noexcept;

    /// Adds the body and its follower box to `world` (which must outlive this).
    bool add(const BodySettings& settings, fuhgl::math::Vec3 center, CollisionWorld& world, std::size_t& index);
    /// As above with an initial rotation (e.g. the editor placement). The
    /// native solver starts rotated; the axis-aligned lightweight solver
    /// ignores it and keeps the identity, as documented.
    bool add(const BodySettings& settings, fuhgl::math::Vec3 center, fuhgl::math::Quat orientation,
             CollisionWorld& world, std::size_t& index);
    std::size_t count() const noexcept { return bodies_.size(); }
    const BodySettings& settings(std::size_t index) const noexcept { return bodies_[index].settings; }
    const BodyState& state(std::size_t index) const noexcept { return bodies_[index].state; }
    Aabb bounds(std::size_t index) const noexcept;
    /// Number of bodies moving faster than 5 cm/s.
    std::size_t movingCount() const noexcept;
    /// Put a body back into a saved state (save games): pose, velocities and
    /// the lost flag. A body that is lost already cannot come back.
    bool restore(std::size_t index, const BodyState& state, CollisionWorld& world);
    /// Add to a body's velocity (a kick or a push).
    bool push(std::size_t index, fuhgl::math::Vec3 deltaVelocity) noexcept;

    /// One fixed tick (up to 0.1 s; legacy uses adaptive substeps).
    /// `obstacle` (may be null) is a kinematic box the bodies cannot enter.
    /// Native play mode requests the upright capsule fitted into these bounds;
    /// the lightweight solver intentionally retains its original box envelope.
    /// Optional support identifies a dynamic body whose contact with the
    /// native player proxy is suppressed only for this tick; the caller must
    /// carry the capsule using the resulting pose and update the proxy.
    bool step(CollisionWorld& world, float seconds, const Aabb* obstacle = nullptr, bool capsule = false, BodyHandle support = {});
    /// Update the native proxy after a collision-swept carry so sensors see
    /// the final pose in the same fixed tick. No-op in the lightweight solver.
    bool synchronizePlayerProxy(fuhgl::math::Vec3 feet);
    /// Bounded read-only diagnostic sample of the most recent successful
    /// Bullet solver tick. The lightweight integrator does not measure
    /// persistent normal impulses; an empty sample does not imply no contact.
    static constexpr std::size_t debugContactLimit = 256;
    const std::vector<WorldContact>& debugContacts() const noexcept { return debugContacts_; }
    std::size_t debugContactCount() const noexcept { return debugContactCount_; }
    float debugContactSeconds() const noexcept { return debugContactSeconds_; }
    struct DebugRayHit {
        RayHit hit;
        std::optional<std::size_t> bodyIndex; ///< only if an exact native gameplay body maps to this hit
    };
    /// Read-only raycast of the existing synchronized solver world; deliberately
    /// does not synchronize/mutate the native mirror or advance a paused game.
    /// Lightweight uses the conservative CollisionWorld ray (box followers).
    std::optional<DebugRayHit> debugRaycast(const CollisionWorld& source, fuhgl::math::Vec3 start,
        fuhgl::math::Vec3 end, LayerMask mask) const;
    /// True when a body of `mask` (dynamic and/or the native player capsule)
    /// strictly overlaps `box`. Native: exact solver shapes of the synchronized
    /// mirror; lightweight: the conservative body boxes (no character proxy).
    bool occupied(const CollisionWorld& source, const Aabb& box, LayerMask mask) const;
    /// Impacts of the last step().
    const std::vector<BodyImpact>& impacts() const noexcept { return impacts_; }

private:
    struct Body {
        BodySettings settings;
        BodyState state;
        std::size_t box = 0;
        BodyHandle handle;
        float groundFrictionScale = 1.f;
        bool contactedGround = false;
    };
    struct BulletRuntime {
        explicit BulletRuntime(CollisionWorld& source, std::unique_ptr<World> solver)
            : source(source), world(std::move(solver)), bridge(*world, source, 1.f) {}
        CollisionWorld& source;
        std::unique_ptr<World> world;
        StaticWorldBridge bridge;
        BodyHandle player;
        fuhgl::math::Vec3 playerHalf{};
        bool playerCapsule = false;
    };
    bool stepBullet(CollisionWorld& world, float seconds, const Aabb* obstacle, bool capsule, BodyHandle support);
    std::unique_ptr<BulletRuntime> bullet_;
    void collideWorld(Body& body, const CollisionWorld& world, const Aabb* obstacle, std::size_t index);
    void collidePairs();
    void contact(Body& body, fuhgl::math::Vec3 normal, std::size_t index, const SurfaceMaterial* surface = nullptr);
    std::vector<Body> bodies_;
    std::vector<BodyImpact> impacts_;
    std::vector<WorldContact> debugContacts_;
    std::size_t debugContactCount_ = 0;
    float debugContactSeconds_ = 0.f;
};

} // namespace fuhgame::physics

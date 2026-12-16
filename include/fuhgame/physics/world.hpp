#pragma once

// Backend-independent, GL-free rigid-body world. Solver types never cross
// this boundary; positions are in metres, velocities in m/s and rad/s.
#include <fuhgame/physics/collision_types.hpp>

#include <cstddef>
#include <cstdint>
#include <array>
#include <memory>
#include <optional>
#include <vector>

namespace fuhgame::physics {

enum class WorldBackend { Bullet };
enum class MotionType { Static, Dynamic, Kinematic };
enum class ColliderType { Box, Sphere, Capsule, Cylinder };

/// Opaque body identity. IDs are not reused, including across world lifetimes.
/// A default, removed or foreign handle is rejected by every operation.
struct BodyHandle {
    std::uint64_t value = 0;
    explicit operator bool() const noexcept { return value != 0; }
    friend bool operator==(BodyHandle a, BodyHandle b) noexcept { return a.value == b.value; }
    friend bool operator!=(BodyHandle a, BodyHandle b) noexcept { return !(a == b); }
};

struct WorldSettings {
    fuhgl::math::Vec3 gravity{0.f, -9.81f, 0.f};
    bool valid() const noexcept;
};

/// The body pose describes its centre of mass, not its authored floor pivot.
/// Quaternions are normalized on input; a zero/invalid quaternion is rejected.
struct BodyPose {
    fuhgl::math::Vec3 position{};
    fuhgl::math::Quat orientation{};
    bool valid() const noexcept;
};

struct RigidBodyDescription {
    MotionType motion = MotionType::Dynamic;
    ColliderType collider = ColliderType::Box;
    BodyPose pose;
    // Box/cylinder: half sizes, cylinder along Y; cylinder X equals Z.
    fuhgl::math::Vec3 halfExtents{.5f, .5f, .5f};
    // Sphere/capsule radius; capsule's straight section length is height.
    float radius = .5f;
    float height = 1.f;
    float mass = 1.f; ///< kg; used only by dynamic bodies
    float friction = .5f, restitution = .0f;
    float linearDamping = .0f, angularDamping = .0f;
    LayerMask layer = dynamicLayer;
    LayerMask mask = allLayers;
    /// Enable native translational continuous collision detection (CCD).
    /// Dynamic convex bodies only; the solver derives an inscribed swept
    /// sphere and a size-dependent motion threshold. Not full rotational CCD.
    bool continuousCollision = false;
    bool valid() const noexcept;
};

struct RigidBodyState {
    BodyPose pose;
    fuhgl::math::Vec3 linearVelocity{}, angularVelocity{};
    bool sleeping = false;
};

/// Static concave collider. Vertices are initially in world space, in metres;
/// the body starts at the identity pose. The solver owns a copy of the mesh.
/// Each mesh has one layer/mask; separate meshes may use different filters.
struct StaticMeshDescription {
    std::vector<std::array<fuhgl::math::Vec3, 3>> triangles;
    float friction = .5f, restitution = .0f;
    LayerMask layer = staticLayer, mask = allLayers;
    bool valid() const noexcept;
};

/// Y-up heightfield centred at (centerX, centerZ), in metres. Heights are
/// absolute world Y values, row-major x + width*z. Each grid cell is split
/// along its 00-to-11 diagonal, matching the streamed terrain renderer.
/// The returned body's pose is the centre of its height range.
struct HeightfieldDescription {
    std::size_t width = 0, depth = 0;
    float sizeX = 0, sizeZ = 0, centerX = 0, centerZ = 0;
    std::vector<float> heights;
    float friction = .5f, restitution = .0f;
    LayerMask layer = terrainLayer, mask = allLayers;
    bool valid() const noexcept;
};

struct WorldRayHit {
    BodyHandle body;
    float fraction = 1.f;
    fuhgl::math::Vec3 position{}, normal{};
    LayerMask layer = 0;
};

/// A persistent solver contact after a tick. The normal points from B to A;
/// impulse is the normal impulse in N*s (zero for a sleeping contact).
struct WorldContact {
    BodyHandle a, b;
    fuhgl::math::Vec3 normalOnB{};
    float normalImpulse = 0.f;
    fuhgl::math::Vec3 pointOnB{}; ///< world-space position on B, metres
};

/// Stable identity of a solver-owned connection. Like bodies, joints are
/// process-unique, and removed or foreign handles are invalid.
struct JointHandle {
    std::uint64_t value = 0;
    explicit operator bool() const noexcept { return value != 0; }
    friend bool operator==(JointHandle a, JointHandle b) noexcept { return a.value == b.value; }
    friend bool operator!=(JointHandle a, JointHandle b) noexcept { return !(a == b); }
};

enum class JointType { Fixed, Hinge, Slider, Ball, Spring };

struct HingeLimits {
    float lowerRadians = 0.f;
    float upperRadians = 0.f;
};

/// Velocity drive, not a teleport or position servo. A target of zero brakes
/// rotation, whereas an absent motor leaves the hinge passive. The maximum
/// torque is in N*m, independent of the caller's fixed tick duration.
struct HingeMotor {
    float radiansPerSecond = 0.f; ///< -2*pi .. +2*pi (one revolution per second)
    float maxTorque = 100.f;      ///< .01 .. 100000 N*m
    bool valid() const noexcept;
};

/// Linear travel relative to the creation position, in metres. Limits must
/// include zero; an absent limit permits unrestricted travel along the axis.
struct SliderLimits {
    float lowerMeters = 0.f;
    float upperMeters = 0.f;
    bool valid() const noexcept;
};

/// A force-limited velocity drive (N, not N*s). Zero speed brakes; absence
/// leaves the slider passive. The target moves B relative to A along +Z.
struct SliderMotor {
    float metersPerSecond = 0.f; ///< -20 .. +20 m/s
    float maxForce = 100.f;       ///< .01 .. 100000 N
    bool valid() const noexcept;
};

/// Passive axial spring/damper. Values are SI, not normalized ratios.
/// Bullet caps effective stiffness/damping for the timestep and masses.
struct SpringSettings {
    float stiffnessNewtonsPerMeter = 100.f;
    float dampingNewtonSecondsPerMeter = 10.f;
    float equilibriumMeters = 0.f; ///< signed displacement from assembled pose
    bool valid() const noexcept;
};

/// Optional independent limits on the per-tick native solver reaction,
/// not external applied force and not an impulse. Torque is the larger
/// magnitude about either body's centre of mass, not material stress.
/// A missing limit does not participate. At least one threshold is required.
struct JointBreakLimits {
    std::optional<float> forceNewtons, torqueNewtonMeters;
    bool valid() const noexcept;
};
struct JointLoad {
    float forceNewtons = 0.f, torqueNewtonMeters = 0.f;
};
struct JointBreakEvent {
    JointHandle joint;
    BodyHandle a, b;
    JointLoad load;
    bool forceExceeded = false, torqueExceeded = false;
};

/// The frame is specified in world metres at creation and converted to both
/// bodies' local centre-of-mass frames. Fixed connections lock all relative
/// motion; hinges rotate and sliders translate about/along the frame's +Z axis.
/// Sliders and axial springs lock all relative rotation; springs also apply
/// restoring and/or damping force along +Z. Ball joints coincide at the pivot
/// and permit all three relative rotations; frame orientation is irrelevant. Zero angle/displacement is the initial
/// relative pose. Positive motion is B relative to A (right hand for hinges).
/// At least one body must be dynamic. Limits are optional and must include
/// zero: hinge limits within (-pi, pi), slider/spring limits within +/-1000 m.
/// Fixed and ball joints cannot specify limits or motors.
/// By default the connected bodies do not collide with each other.
struct JointDescription {
    JointType type = JointType::Fixed;
    BodyHandle a, b;
    BodyPose worldFrame;
    std::optional<HingeLimits> hingeLimits;
    bool collideConnected = false;
    std::optional<HingeMotor> motor; ///< hinge only; absent = passive
    std::optional<SliderLimits> sliderLimits; ///< slider or spring
    std::optional<SliderMotor> sliderMotor; ///< slider only; absent = passive
    std::optional<SpringSettings> spring; ///< required for Spring; no velocity drive
    std::optional<JointBreakLimits> breakLimits; ///< all joint kinds; absent = unbreakable
    bool valid() const noexcept;
};

/// Measured world-space endpoints of a ball joint. Their separation
/// expresses solver error, not a configurable translational freedom.
struct BallJointPivots {
    fuhgl::math::Vec3 a{}, b{};
};
struct JointState {
    JointType type = JointType::Fixed;
    BodyHandle a, b;
    float angleRadians = 0.f; ///< current hinge angle in [-pi, pi]; fixed = 0
    float radiansPerSecond = 0.f; ///< actual relative angular speed around the hinge axis
    std::optional<HingeMotor> motor; ///< currently configured native drive
    float displacementMeters = 0.f; ///< B relative to A along the slide axis
    float metersPerSecond = 0.f; ///< measured relative velocity of the joint frames
    std::optional<SliderMotor> sliderMotor;
    std::optional<BallJointPivots> ballPivots; ///< ball only, world metres
    std::optional<SpringSettings> spring; ///< requested SI settings, before timestep limiting
    std::optional<JointBreakLimits> breakLimits;
    std::optional<JointLoad> load; ///< monitored joint only; most recent tick, zero before solve
};

/// One authoritative solver instance. Call from one thread using a fixed
/// timestep. Both a headless game and a render loop can own the same API.
class World {
public:
    virtual ~World() = default;
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    /// Bullet is the default backend. A build without it returns nullptr
    /// rather than silently selecting a solver with different semantics.
    static std::unique_ptr<World> create(const WorldSettings& settings = {},
                                         WorldBackend backend = WorldBackend::Bullet);
    static bool backendAvailable(WorldBackend backend = WorldBackend::Bullet) noexcept;
    virtual WorldBackend backend() const noexcept = 0;

    virtual std::optional<BodyHandle> add(const RigidBodyDescription& description) = 0;
    /// Complex concave shapes are static only. Input storage may be released
    /// immediately after creation; handles work with state/raycast/remove.
    virtual std::optional<BodyHandle> addStaticMesh(const StaticMeshDescription& description) = 0;
    virtual std::optional<BodyHandle> addHeightfield(const HeightfieldDescription& description) = 0;
    virtual bool remove(BodyHandle body) = 0;
    virtual std::size_t count() const noexcept = 0;

    /// Joints belong to this world. Removing either connected body removes
    /// its joints before destroying solver bodies; joint handles then expire.
    virtual std::optional<JointHandle> addJoint(const JointDescription& description) = 0;
    /// Change/disable a live hinge motor without replacing the joint, losing
    /// its reference angle or touching the authored level. Invalid or expired
    /// handles and fixed joints return false without changing anything.
    virtual bool setHingeMotor(JointHandle joint, std::optional<HingeMotor> motor) = 0;
    /// Change a slider drive without resetting its zero position or limits.
    virtual bool setSliderMotor(JointHandle joint, std::optional<SliderMotor> motor) = 0;
    virtual bool removeJoint(JointHandle joint) = 0;
    virtual std::size_t jointCount() const noexcept = 0;
    virtual std::optional<JointState> jointState(JointHandle joint) const noexcept = 0;
    /// Breaks in the latest successful solver tick, in stable handle order.
    /// Broken handles already expired; manual/body removal is not a break.
    /// The caller can copy events before the next tick.
    virtual const std::vector<JointBreakEvent>& jointBreakEvents() const noexcept = 0;

    virtual std::optional<RigidBodyState> state(BodyHandle body) const noexcept = 0;
    /// Teleport to a new pose. Current velocities are preserved.
    virtual bool setPose(BodyHandle body, const BodyPose& pose) = 0;
    /// Set next kinematic pose, allowing the solver to compute its velocity.
    virtual bool setKinematicTarget(BodyHandle body, const BodyPose& pose) = 0;
    virtual bool setVelocity(BodyHandle body, fuhgl::math::Vec3 linear,
                             fuhgl::math::Vec3 angular) = 0;
    virtual bool applyForce(BodyHandle body, fuhgl::math::Vec3 force) = 0;
    virtual bool applyImpulse(BodyHandle body, fuhgl::math::Vec3 impulse) = 0;
    virtual bool applyTorque(BodyHandle body, fuhgl::math::Vec3 torque) = 0;
    virtual bool applyTorqueImpulse(BodyHandle body, fuhgl::math::Vec3 impulse) = 0;

    /// Perform one explicit solver tick (1e-5 <= seconds <= .1); no accumulated
    /// time or implicit substeps. Forces apply to that tick and are cleared.
    virtual bool step(float seconds) = 0;
    /// A kinematic character standing on a dynamic body is carried separately
    /// by capsule sweeps. Suppress only their mutual contact for this tick, so
    /// an upward-moving support is not blocked by the old character pose.
    /// Both handles must be live, or both empty. Other collisions remain active.
    /// Backends without this capability reject a non-empty pair.
    virtual bool stepWithSupport(float seconds, BodyHandle rider, BodyHandle support) {
        return !rider && !support && step(seconds);
    }
    /// Touching contacts from the latest tick, including resting contacts.
    virtual std::vector<WorldContact> contacts() const = 0;
    /// Translate a transient convex shape without rotating it. Its pose is
    /// the start centre, its collider/size and layer/mask specify the query;
    /// material and motion are not used. Returns the earliest blocking hit
    /// (contact normal points out of the hit surface). Separating/tangential
    /// contacts are ignored. Invalid queries and misses both return nullopt.
    virtual std::optional<WorldRayHit> sweep(const RigidBodyDescription& shape,
        fuhgl::math::Vec3 target, BodyHandle ignore = {}) const = 0;
    /// Strict shape overlap at the given pose, not bounding-box overlap.
    /// Results are unique, sorted by handle. Touching and invalid queries
    /// return no overlaps; queries never register or move a solver body.
    virtual std::vector<BodyHandle> overlap(const RigidBodyDescription& shape,
        BodyHandle ignore = {}) = 0;
    /// Closest segment hit, filtered by collision layer/mask, including static
    /// and dynamic objects. Nullopt also represents an invalid segment.
    virtual std::optional<WorldRayHit> raycast(fuhgl::math::Vec3 start,
        fuhgl::math::Vec3 end, LayerMask mask = allLayers,
        LayerMask queryLayer = allLayers) const = 0;

protected:
    World() = default;
};

} // namespace fuhgame::physics

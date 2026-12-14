#pragma once

// Backend-independent, GL-free rigid-body world. Solver types never cross
// this boundary; positions are in metres, velocities in m/s and rad/s.
#include <fuhgame/physics/collision_types.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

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
    bool valid() const noexcept;
};

struct RigidBodyState {
    BodyPose pose;
    fuhgl::math::Vec3 linearVelocity{}, angularVelocity{};
    bool sleeping = false;
};

struct WorldRayHit {
    BodyHandle body;
    float fraction = 1.f;
    fuhgl::math::Vec3 position{}, normal{};
    LayerMask layer = 0;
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
    virtual bool remove(BodyHandle body) = 0;
    virtual std::size_t count() const noexcept = 0;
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
    /// Closest segment hit, filtered by collision layer/mask, including static
    /// and dynamic objects. Nullopt also represents an invalid segment.
    virtual std::optional<WorldRayHit> raycast(fuhgl::math::Vec3 start,
        fuhgl::math::Vec3 end, LayerMask mask = allLayers,
        LayerMask queryLayer = allLayers) const = 0;

protected:
    World() = default;
};

} // namespace fuhgame::physics

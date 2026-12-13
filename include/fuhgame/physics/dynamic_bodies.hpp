#pragma once

#include <fuhgame/physics/collision_world.hpp>

#include <cstddef>
#include <vector>

namespace fuhgame::physics {

enum class BodyShape { Box, Ball };

/// A simple dynamic body: an axis-aligned box or a ball that falls, bounces,
/// slides and is pushed. No rotation (the shape keeps its orientation).
struct BodySettings {
    BodyShape shape = BodyShape::Box;
    fuhgl::math::Vec3 halfExtents{0.5f, 0.5f, 0.5f}; ///< ball: x is the radius
    float mass = 1.f;     ///< kilograms, 0.05 .. 1000
    float bounce = 0.3f;  ///< restitution 0..1 (0 = no bounce)
    float friction = 0.5f; ///< 0..1 (balls roll: they lose much less speed)
    bool valid() const noexcept;
};

struct BodyState {
    fuhgl::math::Vec3 center{}, velocity{};
    bool grounded = false; ///< resting on ground, a box or another body
    bool lost = false;     ///< fell out of the world; no longer simulated
};

/// A collision faster than 1 m/s in the last step (for sounds and effects).
struct BodyImpact {
    std::size_t body = 0;
    float speed = 0.f;
};

/// Deterministic CPU simulation of dynamic bodies against a CollisionWorld:
/// terrain heightfield, static boxes and resident mesh chunks (floor rays
/// down, wall rays sideways), one optional kinematic obstacle (the player)
/// and each other (boxes as AABBs, balls as spheres among balls). Every body
/// owns a box on dynamicLayer in the world, kept at its bounds, so the
/// character controller collides with it. GL-free; call on one thread.
class DynamicBodies {
public:
    static constexpr std::size_t maxBodies = 512;
    static constexpr float gravity = 9.81f;

    /// Adds the body and its follower box to `world` (which must outlive this).
    bool add(const BodySettings& settings, fuhgl::math::Vec3 center, CollisionWorld& world, std::size_t& index);
    std::size_t count() const noexcept { return bodies_.size(); }
    const BodySettings& settings(std::size_t index) const noexcept { return bodies_[index].settings; }
    const BodyState& state(std::size_t index) const noexcept { return bodies_[index].state; }
    Aabb bounds(std::size_t index) const noexcept;
    /// Number of bodies moving faster than 5 cm/s.
    std::size_t movingCount() const noexcept;
    /// Add to a body's velocity (a kick or a push).
    bool push(std::size_t index, fuhgl::math::Vec3 deltaVelocity) noexcept;

    /// One fixed tick (up to 0.1 s; split into substeps so nothing tunnels).
    /// `obstacle` (may be null) is a kinematic box the bodies cannot enter.
    bool step(CollisionWorld& world, float seconds, const Aabb* obstacle = nullptr);
    /// Impacts of the last step().
    const std::vector<BodyImpact>& impacts() const noexcept { return impacts_; }

private:
    struct Body {
        BodySettings settings;
        BodyState state;
        std::size_t box = 0;
    };
    void collideWorld(Body& body, const CollisionWorld& world, const Aabb* obstacle, std::size_t index);
    void collidePairs();
    void contact(Body& body, fuhgl::math::Vec3 normal, std::size_t index);
    std::vector<Body> bodies_;
    std::vector<BodyImpact> impacts_;
};

} // namespace fuhgame::physics

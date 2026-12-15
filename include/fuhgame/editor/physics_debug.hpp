#pragma once

#include <fuhgame/runtime/play_objects.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace fuhgame::editor {
class Session;

/// Presentation-neutral snapshot; owns values, never solver pointers or
/// entities. An authored collider is the start shape; during play, pose
/// and effective shape come from that isolated runtime instead.
struct DebugCollider {
    std::string placement, entity;
    physics::BodyShape shape = physics::BodyShape::Box;
    fuhgl::math::Vec3 center{}, halfExtents{};
    fuhgl::math::Quat orientation{};
    bool stationary = false, approximate = false, character = false;
    float gravityNewtons = 0.f; ///< nominal mass * gravity (not resultant force)
};
struct PhysicsDebugSnapshot {
    static constexpr std::size_t colliderLimit = 512;
    std::string backend = "authored";
    bool running = false, contactsAvailable = false;
    std::uint64_t tick = 0;
    float contactSeconds = 0.f;
    std::size_t colliderCount = 0, contactCount = 0;
    std::vector<DebugCollider> colliders;
    // Sample is captured at the solver tick, even when later paused.
    struct Contact {
        std::string bodyA, bodyB; ///< empty for unmapped solver objects
        fuhgl::math::Vec3 position{}, normalOnB{};
        float normalImpulse = 0.f, meanNormalForce = 0.f;
    };
    std::vector<Contact> contacts;
};

/// Shared by editor view and MCP. No history entry, changes to the game,
/// or implicit project writes. Limited samples report their full counts.
PhysicsDebugSnapshot capturePhysicsDebug(const Session& session);

struct PhysicsDebugRay {
    fuhgl::math::Vec3 start{}, end{};
    physics::LayerMask mask = physics::allLayers;
    std::string backend, placement, entity;
    std::uint64_t tick = 0;
    std::optional<physics::RayHit> hit;
};
/// Validated, explicit test segment in the running/paused game only.
/// Misses are successful queries with no hit; invalid input is an error.
bool tracePhysicsDebugRay(const Session& session, fuhgl::math::Vec3 start, fuhgl::math::Vec3 end,
                          physics::LayerMask mask, PhysicsDebugRay& output, std::string& error);
} // namespace fuhgame::editor

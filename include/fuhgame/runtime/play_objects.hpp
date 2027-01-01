#pragma once

#include <fuhgame/physics/character_controller.hpp>
#include <fuhgame/physics/dynamic_bodies.hpp>
#include <fuhgame/physics/trigger_zones.hpp>
#include <fuhgame/project/game_components.hpp>
#include <fuhgame/runtime/game_logic.hpp>
#include <fuhgl/render/mesh.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace fuhgame::runtime {

/// A trigger zone that fired (entered) during play.
struct PlayMessage {
    std::uint64_t tick = 0;
    std::string placement;
    std::string text; ///< the zone's message ("" when it has none)
};

/// Persistent per-play-session record, with stable authored IDs. A multi-
/// tick game_step can therefore report earlier fractures exactly once each.
struct PlayJointBreak {
    std::uint64_t tick = 0;
    std::string id, a, b;
    physics::JointBreakEvent event;
};

/// A likely authoring mistake found by PlayObjects::check (no play needed).
struct PhysicsIssue {
    std::string code;                    ///< start_overlap, mass_ratio, tunneling_risk
    std::vector<std::string> placements; ///< affected stable placement IDs
    std::string joint;                   ///< joint ID for mass_ratio, else empty
    std::string message;                 ///< short English explanation with a fix
};

/// The bodies and trigger zones of a level at play time, built from its
/// "physics.body" and "trigger.zone" components. Shared by the editor's play
/// session and the player so both behave the same. GL-free.
class PlayObjects {
public:
    /// Adds every body (with its follower box) to `world`, which must outlive this.
    bool build(const std::vector<project::PlacedGameObject>& objects, physics::CollisionWorld& world, std::string& error);
    /// Build with authored connections. Endpoint validation precedes native
    /// allocation; an unavailable backend is reported rather than dropping joints.
    bool build(const std::vector<project::PlacedGameObject>& objects, physics::CollisionWorld& world,
               std::string& error, const std::vector<project::LevelJoint>& joints);
    /// Authoring diagnosis: bodies that start inside each other (conservative,
    /// rotated boxes are enclosed; connected pairs are skipped), connected
    /// dynamic bodies with a mass ratio above 100 (unstable solver), and bodies
    /// under 20 cm with CCD off. At most `limit` issues; pure, GL-free.
    static std::vector<PhysicsIssue> check(const std::vector<project::PlacedGameObject>& objects,
                                           const std::vector<project::LevelJoint>& joints, std::size_t limit = 64);
    /// Validate exactly one body per endpoint, at least one dynamic.
    static bool validateJoints(const std::vector<project::PlacedGameObject>& objects,
                               const std::vector<project::LevelJoint>& joints, std::string& error);
    struct Connection {
        project::LevelJoint spec;
        std::optional<std::size_t> a, b; ///< dynamic indices; absent for stationary endpoints
        physics::JointHandle handle;
        std::optional<project::LevelServo> servo; ///< isolated runtime target and event rules
        std::optional<physics::JointBreakEvent> broken; ///< runtime-only; no authored deletion
    };
    const std::vector<Connection>& connections() const noexcept { return connections_; }
    const std::vector<PlayJointBreak>& jointBreakEvents() const noexcept { return jointBreakEvents_; }
    /// Change a live hinge by stable level ID, without altering its authored spec.
    bool setJointServo(const std::string& id, const std::optional<project::LevelServo>& servo, std::string& error);
    bool setJointSliderMotor(const std::string& id, const std::optional<project::LevelSliderMotor>& motor, std::string& error);
    bool setJointMotor(const std::string& id, const std::optional<project::LevelMotor>& motor, std::string& error);
    /// Logic "servo" action: move a hinge (degrees) or slider (metres) to `target`,
    /// keeping its speed/effort if it already has a servo (else 90 deg/s or 1 m/s, effort 100).
    bool setJointServoTarget(const std::string& id, double target, std::string& error);
    /// Enter/exit events of the latest tick as logic events (Stay is left out).
    std::vector<LogicZoneEvent> logicZoneEvents() const;
    /// Placements of the trigger zones the player is in after the latest tick,
    /// in trigger order and each once (logic "zone_stay", "zone_use"). A player
    /// zone counts while it is occupied (the test of its enter event); an "any"
    /// zone only while the player's box (feet, radius, height) is also in it.
    std::vector<std::string> playerZones(fuhgl::math::Vec3 feet, const physics::CharacterSettings& player) const;
    /// Refine the chosen spawn onto the native capsule support if available.
    /// With a lightweight build the already validated spawn stays unchanged.
    bool alignPlayer(physics::CollisionWorld& world, const physics::CharacterController& controller,
                     physics::CharacterState& character);
    /// Test a desired character shape at unchanged feet in the current authoritative backend.
    /// Synchronizes the native collision mirror if present; never moves the character.
    bool canOccupyPlayer(physics::CollisionWorld& world, const physics::CharacterController& desired,
                         const physics::CharacterState& character);
    /// Move the player through the same authoritative backend as its bodies.
    /// This is shared by player and editor; no native failure is hidden.
    bool movePlayer(physics::CollisionWorld& world, const physics::CharacterController& controller,
                    physics::CharacterState& character, fuhgl::math::Vec2 movement, bool jump, float seconds);
    /// One fixed tick after the player moved: the player pushes bodies it
    /// walks into (`move` is the X/Z input), bodies fall and collide, then
    /// the zones fire. Enter events are appended to messages().
    bool step(physics::CollisionWorld& world, float seconds, fuhgl::math::Vec3 playerFeet,
              const physics::CharacterSettings& player, fuhgl::math::Vec2 move, std::uint64_t tick);

    /// Complete one player tick in the shared runtime: input,
    /// body simulation, swept support carry, then sensors at the final pose.
    bool tickPlayer(physics::CollisionWorld& world, const physics::CharacterController& controller,
                    physics::CharacterState& character, fuhgl::math::Vec2 movement, bool jump,
                    float seconds, std::uint64_t tick);

    /// Save games: put body `index` / trigger zone `index` back into a saved state.
    bool restoreBody(std::size_t index, const physics::BodyState& state, physics::CollisionWorld& world) {
        return bodies_.restore(index, state, world);
    }
    bool restoreTrigger(std::size_t index, bool occupied, unsigned fired) noexcept {
        return triggers_.restore(index, occupied, fired);
    }
    /// Add a velocity change (m/s) to the first live dynamic body of a
    /// placement, e.g. an AI or test kicking a ball. Runtime only; the
    /// level document is never changed. |delta| must be finite and <= 50 m/s.
    bool pushPlacement(const std::string& placement, fuhgl::math::Vec3 delta, std::string& error);
    /// Closest hit through the authoritative backend: the native solver mirror
    /// (exact, rotated body shapes) in Bullet builds, else the CollisionWorld
    /// with its conservative body boxes. Read-only; never ticks or synchronizes.
    std::optional<physics::RayHit> raycast(const physics::CollisionWorld& world, fuhgl::math::Vec3 start,
                                           fuhgl::math::Vec3 end, physics::LayerMask mask = physics::allLayers) const;
    /// True when a dynamic body or (native) the player capsule overlaps `box`;
    /// used e.g. so a door never closes on a ball lying in the doorway.
    bool occupied(const physics::CollisionWorld& world, const physics::Aabb& box,
                  physics::LayerMask mask = physics::dynamicLayer | physics::characterLayer) const;
    const std::vector<project::PlacedGameObject>& objects() const noexcept { return objects_; }
    const physics::DynamicBodies& bodies() const noexcept { return bodies_; }
    /// Indices into objects() of the fixed, collidable anchor blocks.
    const std::vector<std::size_t>& stationaryObjects() const noexcept { return stationaryObjects_; }
    const physics::TriggerZones& triggers() const noexcept { return triggers_; }
    /// Index into objects() of body / zone `index`.
    std::size_t bodyObject(std::size_t index) const noexcept { return bodyObjects_[index]; }
    std::size_t triggerObject(std::size_t index) const noexcept { return triggerObjects_[index]; }
    /// Dynamic support at the end of the last shared tick, empty on ground,
    /// in the air or in a build without Bullet.
    const std::string& playerSupportPlacement() const noexcept { return playerSupportPlacement_; }
    /// How far a placement's first body has moved from where it was placed.
    fuhgl::math::Vec3 placementOffset(const std::string& placement) const noexcept;
    /// Sensor phases for the latest fixed tick (including Stay for repeatable zones).
    const std::vector<physics::TriggerEvent>& triggerEvents() const noexcept { return events_; }
    /// Every zone enter so far, oldest first.
    const std::vector<PlayMessage>& messages() const noexcept { return messages_; }
    /// Number of collisions faster than 1 m/s so far (for sounds).
    std::uint64_t impacts() const noexcept { return impacts_; }

    /// Body half extents and center offset above the node origin for a component.
    static physics::BodySettings bodySettings(const project::PlacedGameObject& object) noexcept;
    /// Authoritative rest centre, shared by construction and the editor preview.
    /// The collider rotates with the placement about its bottom-centre origin.
    static fuhgl::math::Vec3 bodyCenter(const project::PlacedGameObject& object) noexcept;
    /// Rotation of the placement's node (scale removed); identity if degenerate.
    /// Native bodies and stationary anchors start with it.
    static fuhgl::math::Quat bodyOrientation(const project::PlacedGameObject& object) noexcept;
    /// A joint's rest midpoint plus its optional authored world-axis offset.
    static fuhgl::math::Vec3 jointPivot(const project::LevelJoint& joint, fuhgl::math::Vec3 a, fuhgl::math::Vec3 b) noexcept;
    /// Mesh of a body centered on its center: a box, or a ball (UV sphere).
    static fuhgl::render::MeshData bodyMesh(const physics::BodySettings& settings, fuhgl::math::Vec3 color);
    /// Centered visual of the exact native capsule (or legacy box envelope).
    static fuhgl::render::MeshData characterMesh(const physics::CharacterSettings& settings, bool capsule);
    /// World box of a trigger component (bottom center at the node origin).
    static physics::Aabb triggerBounds(const project::PlacedGameObject& object) noexcept;
    /// The exact oriented box of a rotated trigger zone (turning about the
    /// bottom-centre origin); empty for an unrotated zone, whose box is `triggerBounds`.
    static std::optional<physics::OrientedBox> triggerShape(const project::PlacedGameObject& object) noexcept;

private:
    bool stepImpl(physics::CollisionWorld& world, float seconds, fuhgl::math::Vec3 feet,
                  const physics::CharacterSettings& player, fuhgl::math::Vec2 move, std::uint64_t tick,
                  physics::CharacterState* character, const physics::CharacterController* controller);
    /// Compute a bounded velocity from measured solver position each fixed tick.
    bool driveServo(Connection& connection);
    std::vector<project::PlacedGameObject> objects_;
    physics::DynamicBodies bodies_;
    physics::TriggerZones triggers_;
    std::vector<std::size_t> bodyObjects_, stationaryObjects_, triggerObjects_;
    std::vector<fuhgl::math::Vec3> restCenters_;
    std::vector<Connection> connections_;
    std::vector<PlayJointBreak> jointBreakEvents_;
    std::vector<PlayMessage> messages_;
    std::vector<physics::TriggerEvent> events_;
    std::string playerSupportPlacement_;
    std::uint64_t impacts_ = 0;
};

} // namespace fuhgame::runtime

#include <fuhgame/physics/character_controller.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace fuhgame::physics {
namespace {
using namespace fuhgl::math;
constexpr float epsilon = 0.0001f;

bool finite(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

bool overlapsFootprint(const StaticBox& box, Vec3 feet, float radius) {
    // Conservative square envelope of the capsule; avoids clipping corners.
    return feet.x + radius > box.bounds.minimum.x + epsilon && feet.x - radius < box.bounds.maximum.x - epsilon &&
           feet.z + radius > box.bounds.minimum.z + epsilon && feet.z - radius < box.bounds.maximum.z - epsilon;
}

bool occupied(const CollisionWorld& world, Vec3 feet, const CharacterSettings& settings) {
    for (const auto& box : world.boxes()) {
        if ((box.layer & settings.collisionMask) && overlapsFootprint(box, feet, settings.radius) &&
            feet.y < box.bounds.maximum.y - epsilon && feet.y + settings.height > box.bounds.minimum.y + epsilon) return true;
    }
    const float radius = std::max(settings.radius - epsilon, settings.radius * 0.5f);
    const Aabb body{{feet.x-radius, feet.y+epsilon, feet.z-radius},
                    {feet.x+radius, feet.y+settings.height-epsilon, feet.z+radius}};
    return world.meshBlocks(body, std::cos(settings.maxSlopeDegrees*kPi/180.f), settings.collisionMask);
}

// The conservative body envelope needs support/ceiling probes at its edges,
// not only its center: otherwise transition across a ramp/deck seam can clip.
// A single ray is still used for the camera, but body probes share the same BVH.
bool meshSurface(const CollisionWorld& world, Vec3 feet, float radius, float fromY, float toY,
                 LayerMask mask, RayHit& hit) {
    const float probeRadius = std::max(radius-epsilon, radius*0.5f);
    const std::array<Vec2,5> offsets{{{0,0},{-probeRadius,-probeRadius},{-probeRadius,probeRadius},
                                      {probeRadius,-probeRadius},{probeRadius,probeRadius}}};
    bool found = false;
    for (Vec2 offset : offsets) {
        RayHit candidate;
        if (world.raycastMeshes({feet.x+offset.x,fromY,feet.z+offset.y},
                               {feet.x+offset.x,toY,feet.z+offset.y},candidate,mask,0.01f) &&
            (!found || candidate.fraction < hit.fraction)) {
            hit = candidate;
            found = true;
        }
    }
    return found;
}

// Move one horizontal axis, keeping the other free to slide along an obstacle.
// A low box top may be stepped onto only from grounded state and with headroom.
void moveAxis(const CollisionWorld& world, const CharacterSettings& settings, CharacterState& state,
              Vec3 offset, float minNormalY) {
    if (offset.x == 0.f && offset.z == 0.f) return;
    Vec3 candidate = state.feet + offset;
    TerrainSample sample;
    if (!world.sampleTerrain(candidate.x, candidate.z, sample) ||
        !world.chunksReady(candidate.x, candidate.z, settings.radius)) return; // finite world boundary
    const float climb = state.grounded ? settings.stepHeight : 0.f;
    const float limit = state.feet.y + climb + epsilon;
    if (sample.height > limit || (sample.height > state.feet.y + epsilon && sample.normal.y < minNormalY)) return;
    candidate.y = std::max(candidate.y, sample.height);
    RayHit surface;
    if (meshSurface(world,candidate,settings.radius,limit,sample.height-epsilon,settings.collisionMask,surface) && surface.position.y > candidate.y) {
        if (surface.normal.y < minNormalY) return;
        candidate.y = surface.position.y;
    }
    for (const auto& box : world.boxes()) {
        if (!(box.layer & settings.collisionMask) || !overlapsFootprint(box, candidate, settings.radius)) continue;
        if (box.bounds.maximum.y <= limit && box.bounds.maximum.y > candidate.y && state.grounded)
            candidate.y = box.bounds.maximum.y;
    }
    if (!occupied(world, candidate, settings)) state.feet = candidate;
}

// Swept vertical crossing, with a foot snap on short downward steps while
// grounded. The box-top floor and box-bottom ceiling are evaluated separately.
void moveVertical(const CollisionWorld& world, const CharacterSettings& settings, CharacterState& state, float dt) {
    TerrainSample sample;
    if (!world.sampleTerrain(state.feet.x, state.feet.z, sample)) return;
    state.verticalVelocity -= settings.gravity * dt;
    float target = state.feet.y + state.verticalVelocity * dt;
    const float old = state.feet.y;
    if (state.verticalVelocity <= 0.f) {
        float floor = sample.height;
        for (const auto& box : world.boxes()) {
            if ((box.layer & settings.collisionMask) && overlapsFootprint(box, state.feet, settings.radius) &&
                box.bounds.maximum.y <= old + epsilon) floor = std::max(floor, box.bounds.maximum.y);
        }
        const float snap = state.grounded ? settings.stepHeight : 0.f;
        RayHit surface;
        const float lowest = std::max(sample.height-epsilon, std::min(target,old-snap)-epsilon);
        if (meshSurface(world,state.feet,settings.radius,old+epsilon,lowest,settings.collisionMask,surface)) floor = std::max(floor,surface.position.y);
        if (target <= floor || old - floor <= snap + epsilon) {
            target = floor;
            state.verticalVelocity = 0.f;
            state.grounded = true;
        } else state.grounded = false;
    } else {
        const float oldHead = old + settings.height;
        float ceiling = target + settings.height;
        for (const auto& box : world.boxes()) {
            if ((box.layer & settings.collisionMask) && overlapsFootprint(box, state.feet, settings.radius) &&
                box.bounds.minimum.y >= oldHead - epsilon) ceiling = std::min(ceiling, box.bounds.minimum.y);
        }
        RayHit surface;
        if (meshSurface(world,state.feet,settings.radius,oldHead,target+settings.height,settings.collisionMask,surface)) ceiling = std::min(ceiling,surface.position.y);
        if (ceiling < target + settings.height) {
            target = std::max(old, ceiling - settings.height);
            state.verticalVelocity = 0.f;
        }
        state.grounded = false;
    }
    // If an oblique triangle or thin overhang is met only by the hull, keep
    // the last clear position. Bounded vertical substeps prevent skipping a
    // thin surface between two non-overlapping body poses.
    Vec3 candidate = state.feet;
    candidate.y = target;
    if (occupied(world,candidate,settings)) {
        float safe = old, blocked = target;
        for (int i=0;i<16;++i) {
            candidate.y=(safe+blocked)*0.5f;
            if (occupied(world,candidate,settings)) blocked=candidate.y;
            else safe=candidate.y;
        }
        state.grounded = target < old;
        state.verticalVelocity = 0.f;
        target=safe;
    }
    state.feet.y = target;
}
}

CharacterController CharacterController::forSprint(bool sprint) const noexcept {
    auto settings = settings_;
    if (sprint) settings.walkSpeed *= settings.sprintMultiplier;
    return CharacterController(settings);
}

CharacterController CharacterController::forCrouch(bool crouch) const noexcept {
    auto settings = settings_;
    if (crouch) {
        settings.height = std::max(2.f * settings.radius, settings.height * settings.crouchHeightFactor);
        settings.walkSpeed *= settings.crouchSpeedFactor;
        settings.stepHeight = std::min(settings.stepHeight, settings.height * .5f);
    }
    return CharacterController(settings);
}

bool CharacterController::validSettings() const noexcept {
    const auto& s = settings_;
    return std::isfinite(s.radius) && s.radius > 0.f && std::isfinite(s.height) && s.height >= 2.f * s.radius &&
           std::isfinite(s.walkSpeed) && s.walkSpeed >= 0.f && std::isfinite(s.gravity) && s.gravity > 0.f &&
           std::isfinite(s.jumpSpeed) && s.jumpSpeed >= 0.f && std::isfinite(s.stepHeight) && s.stepHeight >= 0.f &&
           s.stepHeight < s.height && std::isfinite(s.maxSlopeDegrees) && s.maxSlopeDegrees > 0.f && s.maxSlopeDegrees < 90.f &&
           std::isfinite(s.sprintMultiplier) && s.sprintMultiplier >= 1.f && s.sprintMultiplier <= 3.f &&
           std::isfinite(s.crouchHeightFactor) && s.crouchHeightFactor >= .5f && s.crouchHeightFactor <= 1.f &&
           std::isfinite(s.crouchSpeedFactor) && s.crouchSpeedFactor >= .1f && s.crouchSpeedFactor <= 1.f &&
           (s.collisionMask & terrainLayer);
}

bool CharacterController::spawn(const CollisionWorld& world, float x, float z, CharacterState& state) const noexcept {
    TerrainSample sample;
    if (!validSettings() || !world.sampleTerrain(x, z, sample)) return false;
    CharacterState next{{x, sample.height, z}, 0.f, true};
    RayHit surface;
    if (meshSurface(world,next.feet,settings_.radius,sample.height+settings_.stepHeight,
                    sample.height-epsilon,settings_.collisionMask,surface) &&
        surface.normal.y >= std::cos(settings_.maxSlopeDegrees*kPi/180.f)) next.feet.y=std::max(next.feet.y,surface.position.y);
    if (occupied(world, next.feet, settings_)) return false;
    state = next;
    return true;
}

bool CharacterController::stands(const CollisionWorld& world, const CharacterState& state) const noexcept {
    TerrainSample sample;
    return validSettings() && finite(state.feet) && world.sampleTerrain(state.feet.x, state.feet.z, sample) &&
           state.feet.y >= sample.height - epsilon && !occupied(world, state.feet, settings_);
}

bool CharacterController::step(const CollisionWorld& world, CharacterState& state, Vec2 movement,
                               bool jump, float seconds) const noexcept {
    TerrainSample sample;
    if (!validSettings() || !finite(state.feet) || !std::isfinite(state.verticalVelocity) ||
        !std::isfinite(movement.x) || !std::isfinite(movement.y) || !std::isfinite(seconds) || seconds <= 0.f || seconds > 0.1f ||
        !world.sampleTerrain(state.feet.x, state.feet.z, sample) || state.feet.y < sample.height - epsilon ||
        occupied(world, state.feet, settings_)) return false;
    // Clamp before normalizing so huge finite input cannot overflow lengthSq.
    movement.x = std::clamp(movement.x, -1.f, 1.f);
    movement.y = std::clamp(movement.y, -1.f, 1.f);
    if (lengthSq(movement) > 1.f) movement = normalize(movement);
    const float horizontalDistance = settings_.walkSpeed * seconds * length(movement);
    const float speedY = jump && state.grounded ? settings_.jumpSpeed : std::abs(state.verticalVelocity);
    const float distance = std::max(horizontalDistance, (speedY+settings_.gravity*seconds)*seconds);
    const float substepLimit = std::min(settings_.radius * 0.5f, world.terrainSpacing() * 0.5f);
    if (!std::isfinite(distance) || substepLimit <= 0.f || distance / substepLimit > 128.f) return false;
    const int steps = std::max(1, static_cast<int>(std::ceil(distance / substepLimit)));
    const float dt = seconds / static_cast<float>(steps);
    const float minNormalY = std::cos(settings_.maxSlopeDegrees * kPi / 180.f);
    const Vec2 displacement = movement * (settings_.walkSpeed * dt);
    CharacterState next = state;
    if (jump && next.grounded) { next.verticalVelocity = settings_.jumpSpeed; next.grounded = false; }
    for (int i = 0; i < steps; ++i) {
        moveAxis(world, settings_, next, {displacement.x, 0.f, 0.f}, minNormalY);
        moveAxis(world, settings_, next, {0.f, 0.f, displacement.y}, minNormalY);
        moveVertical(world, settings_, next, dt);
        if (!finite(next.feet) || !std::isfinite(next.verticalVelocity)) return false;
    }
    state = next;
    return true;
}


namespace {
// Keep a small gap from solved contacts; otherwise finite-precision convex
// casts can immediately collide with the same surface on the next tick.
constexpr float nativeSkin = .002f;

struct NativeMove {
    Vec3 feet;
    std::optional<WorldRayHit> hit;
};

NativeMove sweepCapsule(const CharacterController& controller, World& solver, Vec3 start, Vec3 offset, BodyHandle ignore = {}) {
    const float distance = length(offset);
    if (distance < 1e-6f) return {start, {}};
    const auto shape = controller.capsuleAt(start);
    const auto hit = solver.sweep(shape, shape.pose.position + offset, ignore);
    if (!hit) return {start + offset, {}};
    // Retreat along the cast direction by at most skin, never backtrack.
    const float fraction = std::clamp(hit->fraction - nativeSkin / distance, 0.f, 1.f);
    return {start + offset * fraction, hit};
}

bool residentPosition(const CollisionWorld& source, Vec3 feet, float radius) {
    TerrainSample sample;
    return source.sampleTerrain(feet.x, feet.z, sample) && source.chunksReady(feet.x, feet.z, radius);
}

// A rounded capsule touching the edge of a horizontal stair receives an
// oblique shape normal. Confirm the top on that same collider with a short
// inward face ray so a real ledge is walkable but a steep ramp is not.
bool walkableSupport(const CharacterController& controller, World& solver, const WorldRayHit& contact,
                     float minNormalY) {
    if (contact.normal.y >= minNormalY) return true;
    if (contact.normal.y <= .01f) return false;
    const Vec3 lateral{contact.normal.x, 0, contact.normal.z};
    if (lengthSq(lateral) < 1e-6f) return false;
    const Vec3 inset = contact.position - normalize(lateral) * .025f;
    const auto face = solver.raycast(inset + Vec3{0,.10f,0}, inset - Vec3{0,.15f,0},
        controller.settings().collisionMask & ~characterLayer, characterLayer);
    return face && face->body == contact.body && face->normal.y >= minNormalY;
}

// Move on one axis. A grounded obstruction can be negotiated by a bounded
// up/across/down sequence; the capsule must fit under ceilings and the final
// support must be walkable. Tall walls cannot be stepped onto.
void moveNativeAxis(const CharacterController& controller, const CollisionWorld& source, World& solver,
                    CharacterState& state, Vec3 offset, float minNormalY) {
    if (lengthSq(offset) < 1e-12f) return;
    const auto& settings = controller.settings();
    const Vec3 start = state.feet;
    if (!residentPosition(source, start + offset, settings.radius)) return;
    const auto direct = sweepCapsule(controller, solver, start, offset);
    if (!direct.hit || !state.grounded || settings.stepHeight < nativeSkin) {
        state.feet = direct.feet;
        return;
    }
    const auto raised = sweepCapsule(controller, solver, start, {0, settings.stepHeight + nativeSkin, 0});
    const auto across = sweepCapsule(controller, solver, raised.feet, offset);
    if (!across.hit) {
        const auto support = sweepCapsule(controller, solver, across.feet,
            {0, -(raised.feet.y - start.y + settings.stepHeight + 2.f * nativeSkin), 0});
        if (support.hit && walkableSupport(controller, solver, *support.hit, minNormalY) &&
            // At a rounded edge the capsule feet can be well below the
            // actual obstacle top. Check the contact height too, otherwise
            // repeated ticks would scale a ledge taller than stepHeight.
            support.hit->position.y <= start.y + settings.stepHeight + 2.f * nativeSkin &&
            support.feet.y <= start.y + settings.stepHeight + 2.f * nativeSkin) {
            state.feet = support.feet;
            return;
        }
    }
    state.feet = direct.feet;
}

void moveNativeVertical(const CharacterController& controller, World& solver,
                        CharacterState& state, float dt, float minNormalY) {
    const auto& settings = controller.settings();
    state.verticalVelocity -= settings.gravity * dt;
    const float displacement = state.verticalVelocity * dt;
    if (displacement > 0.f) {
        const auto raised = sweepCapsule(controller, solver, state.feet, {0, displacement, 0});
        state.feet = raised.feet;
        if (raised.hit) state.verticalVelocity = 0.f;
        state.grounded = false;
        return;
    }
    // Snap only to actual walkable support. A drop-off greater than the step
    // height falls under gravity rather than teleporting down the cliff.
    const float snap = state.grounded ? settings.stepHeight + nativeSkin : -displacement;
    const float probeDistance = std::max(-displacement, snap);
    const auto support = sweepCapsule(controller, solver, state.feet, {0, -probeDistance, 0});
    if (support.hit && walkableSupport(controller, solver, *support.hit, minNormalY)) {
        state.feet = support.feet;
        state.verticalVelocity = 0.f;
        state.grounded = true;
        return;
    }
    // On steep surfaces the gravity cast may still block penetration, but
    // they are not counted as grounded and cannot grant another jump.
    const auto falling = sweepCapsule(controller, solver, state.feet, {0, displacement, 0});
    state.feet = falling.feet;
    if (falling.hit) state.verticalVelocity = 0.f;
    state.grounded = false;
}
} // namespace

RigidBodyDescription CharacterController::capsuleAt(Vec3 feet) const noexcept {
    RigidBodyDescription description;
    description.motion = MotionType::Kinematic;
    description.collider = ColliderType::Capsule;
    description.radius = settings_.radius;
    description.height = settings_.height - 2.f * settings_.radius;
    description.pose.position = feet + Vec3{0, settings_.height * .5f, 0};
    description.layer = characterLayer;
    description.mask = settings_.collisionMask & ~characterLayer;
    return description;
}

bool CharacterController::canOccupyNative(const CollisionWorld& source, World& solver, const CharacterState& state) const {
    if (!validSettings() || !finite(state.feet) || !residentPosition(source, state.feet, settings_.radius)) return false;
    const auto capsule = capsuleAt(state.feet);
    // The existing capsule description omits characterLayer from its mask,
    // so the native player proxy is not mistaken for an obstruction.
    return capsule.valid() && solver.overlap(capsule).empty();
}

bool CharacterController::alignNative(const CollisionWorld& source, World& solver, CharacterState& state) const {
    if (!validSettings() || !finite(state.feet) || !residentPosition(source, state.feet, settings_.radius)) return false;
    const float minNormalY = std::cos(settings_.maxSlopeDegrees * kPi / 180.f);
    // The generator candidate uses bilinear terrain. A capsule can need a
    // slightly higher start on a slope; try smaller lifts under low ceilings.
    const float lift = settings_.stepHeight + settings_.radius + nativeSkin;
    for (float scale : {1.f, .75f, .5f, .25f, 0.f}) {
        const Vec3 start = state.feet + Vec3{0, lift * scale, 0};
        if (!solver.overlap(capsuleAt(start)).empty()) continue;
        const auto support = sweepCapsule(*this, solver, start, {0, -(lift * scale + lift), 0});
        if (!support.hit || !walkableSupport(*this, solver, *support.hit, minNormalY) ||
            !solver.overlap(capsuleAt(support.feet)).empty()) continue;
        state = {support.feet, 0.f, true};
        return true;
    }
    return false;
}

std::optional<WorldRayHit> CharacterController::nativeSupport(World& solver, const CharacterState& state) const {
    if (!state.grounded || !validSettings() || !capsuleAt(state.feet).valid()) return {};
    const auto contact = sweepCapsule(*this, solver, state.feet, {0, -.025f, 0});
    const float minNormalY = std::cos(settings_.maxSlopeDegrees * kPi / 180.f);
    if (!contact.hit || !walkableSupport(*this, solver, *contact.hit, minNormalY)) return {};
    return contact.hit;
}

bool CharacterController::carryNative(const CollisionWorld& source, World& solver, CharacterState& state,
                                      BodyHandle support, const BodyPose& previousPose) const {
    if (!state.grounded) return true;
    if (!validSettings() || !capsuleAt(state.feet).valid() || !previousPose.valid()) return false;
    const auto current = solver.state(support);
    if (!current) { state.grounded = false; return true; }
    // The lower hemisphere centre stays at the same local point of the
    // support, while the rest of the player capsule remains world-up.
    const Vec3 capOffset{0, settings_.radius, 0};
    const Vec3 oldCenter = state.feet + capOffset;
    const Vec3 localCenter = toMat3(inverse(previousPose.orientation)) * (oldCenter - previousPose.position);
    const Vec3 desired = current->pose.position + toMat3(current->pose.orientation) * localCenter - capOffset;
    CharacterState next = state;
    if (residentPosition(source, desired, settings_.radius)) {
        // The support is already at its new pose. Exclude it from this cast
        // only, otherwise an ascending lift blocks the rider from below.
        next.feet = sweepCapsule(*this, solver, state.feet, desired - state.feet, support).feet;
    }
    // Never force the rider through the support or another obstacle. A
    // blocked horizontal ride can simply slide off; an actual crush is
    // reported rather than silently teleporting across the obstruction.
    if (!solver.overlap(capsuleAt(next.feet)).empty()) return false;
    next.grounded = bool(nativeSupport(solver, next));
    if (next.grounded) next.verticalVelocity = 0.f;
    state = next;
    return true;
}

bool CharacterController::stepNative(const CollisionWorld& source, World& solver, CharacterState& state,
                                     Vec2 movement, bool jump, float seconds) const {
    TerrainSample sample;
    if (!validSettings() || !capsuleAt(state.feet).valid() || !std::isfinite(state.verticalVelocity) ||
        !std::isfinite(movement.x) || !std::isfinite(movement.y) || !(seconds > 0.f && seconds <= .1f) ||
        !source.sampleTerrain(state.feet.x, state.feet.z, sample)) return false;
    movement.x = std::clamp(movement.x, -1.f, 1.f);
    movement.y = std::clamp(movement.y, -1.f, 1.f);
    if (lengthSq(movement) > 1.f) movement = normalize(movement);
    const float horizontalDistance = settings_.walkSpeed * seconds * length(movement);
    const float verticalSpeed = jump && state.grounded ? settings_.jumpSpeed : std::abs(state.verticalVelocity);
    const float distance = std::max(horizontalDistance, (verticalSpeed + settings_.gravity * seconds) * seconds);
    const float limit = settings_.radius * .5f;
    if (!std::isfinite(distance) || distance / limit > 128.f) return false;
    const int substeps = std::max(1, int(std::ceil(distance / limit)));
    const float dt = seconds / float(substeps);
    const auto displacement = movement * (settings_.walkSpeed * dt);
    const float minNormalY = std::cos(settings_.maxSlopeDegrees * kPi / 180.f);
    CharacterState next = state;
    if (jump && next.grounded) { next.grounded = false; next.verticalVelocity = settings_.jumpSpeed; }
    for (int step = 0; step < substeps; ++step) {
        moveNativeAxis(*this, source, solver, next, {displacement.x, 0, 0}, minNormalY);
        moveNativeAxis(*this, source, solver, next, {0, 0, displacement.y}, minNormalY);
        moveNativeVertical(*this, solver, next, dt, minNormalY);
        if (!capsuleAt(next.feet).valid() || !std::isfinite(next.verticalVelocity)) return false;
    }
    state = next;
    return true;
}

} // namespace fuhgame::physics

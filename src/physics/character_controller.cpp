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

bool CharacterController::validSettings() const noexcept {
    const auto& s = settings_;
    return std::isfinite(s.radius) && s.radius > 0.f && std::isfinite(s.height) && s.height >= 2.f * s.radius &&
           std::isfinite(s.walkSpeed) && s.walkSpeed >= 0.f && std::isfinite(s.gravity) && s.gravity > 0.f &&
           std::isfinite(s.jumpSpeed) && s.jumpSpeed >= 0.f && std::isfinite(s.stepHeight) && s.stepHeight >= 0.f &&
           s.stepHeight < s.height && std::isfinite(s.maxSlopeDegrees) && s.maxSlopeDegrees > 0.f && s.maxSlopeDegrees < 90.f &&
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

} // namespace fuhgame::physics

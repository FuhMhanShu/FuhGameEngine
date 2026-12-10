#include <fuhgame/physics/character_controller.hpp>

#include <algorithm>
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
    return false;
}

// Move one horizontal axis, keeping the other free to slide along an obstacle.
// A low box top may be stepped onto only from grounded state and with headroom.
void moveAxis(const CollisionWorld& world, const CharacterSettings& settings, CharacterState& state,
              Vec3 offset, float minNormalY) {
    if (offset.x == 0.f && offset.z == 0.f) return;
    Vec3 candidate = state.feet + offset;
    TerrainSample sample;
    if (!world.sampleTerrain(candidate.x, candidate.z, sample)) return; // finite world boundary
    const float climb = state.grounded ? settings.stepHeight : 0.f;
    const float limit = state.feet.y + climb + epsilon;
    if (sample.height > limit || (sample.height > state.feet.y + epsilon && sample.normal.y < minNormalY)) return;
    candidate.y = std::max(candidate.y, sample.height);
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
        if (ceiling < target + settings.height) {
            target = std::max(old, ceiling - settings.height);
            state.verticalVelocity = 0.f;
        }
        state.grounded = false;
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
    const float distance = settings_.walkSpeed * seconds * length(movement);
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

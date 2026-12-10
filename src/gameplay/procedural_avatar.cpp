#include <fuhgame/gameplay/procedural_avatar.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::gameplay {
namespace procedural = fuhglgraphics::procedural;
using namespace fuhgl::math;

bool LocomotionPose::advance(Vec3 displacement, bool grounded, float seconds) noexcept {
    if (!std::isfinite(displacement.x) || !std::isfinite(displacement.y) || !std::isfinite(displacement.z) ||
        !std::isfinite(seconds) || seconds <= 0.f || seconds > 0.25f) return false;
    const float distance = std::hypot(displacement.x, displacement.z);
    if (!std::isfinite(distance)) return false;
    if (distance > 0.0001f) yaw = std::atan2(displacement.x, displacement.z);
    // Airborne and blocked characters fade to the relaxed standing pose.
    // Clamp cadence to keep the visual stable even at the fast game walk speed.
    const float target = grounded ? std::clamp(distance / seconds / 0.5f, 0.f, 1.f) : 0.f;
    if (grounded) phase = std::fmod(phase + std::min(distance / 0.75f, seconds * 2.5f), 1.f);
    walkWeight += std::clamp(target - walkWeight, -seconds * 8.f, seconds * 8.f);
    return true;
}

bool ProceduralAvatar::generate(unsigned seed, int resolution) {
    if (resolution < 24 || resolution > 96) return false;
    procedural::HumanTraits traits;
    traits.ageYears = 30.f;
    const auto blueprint = procedural::deriveHumanBlueprint(traits, seed);
    const auto skeleton = procedural::buildHumanSkeleton(blueprint);
    const auto anatomy = procedural::deriveHumanAnatomy(blueprint);
    auto surface = procedural::extractSurface(skeleton, anatomy, resolution);
    procedural::paintHuman(surface, skeleton, blueprint, procedural::deriveHumanLook(traits, seed), anatomy);
    ProceduralAvatar next;
    next.rig_ = procedural::buildRig(skeleton);
    // Upstream skin attributes encode joint indices in one byte.
    if (surface.mesh.vertexCount() == 0 || next.rig_.jointCount() == 0 || next.rig_.jointCount() > 256) return false;
    next.skin_ = procedural::computeSkinWeights(surface.mesh, skeleton, 0.35f * anatomy.skinBlendK);
    next.bindMesh_ = std::move(surface.mesh);
    next.stature_ = blueprint.stature;
    const auto relaxed = procedural::humanArmRestPosture(skeleton);
    std::vector<Vec3> idlePositions;
    for (std::size_t joint = 0; joint < next.rig_.jointCount(); ++joint)
        idlePositions.push_back(relaxed.worldPos(static_cast<int>(joint)));
    next.idle_ = procedural::solveRigPose(next.rig_, idlePositions);
    next.walk_ = procedural::bakeGaitClip(relaxed, next.rig_, procedural::deriveHumanGait(blueprint));
    if (next.walk_.duration <= 0.f) return false;
    *this = std::move(next);
    return true;
}

bool ProceduralAvatar::pose(const LocomotionPose& locomotion, fuhgl::render::MeshData& mesh) const {
    if (bindMesh_.vertices.empty() || !std::isfinite(locomotion.phase) || !std::isfinite(locomotion.walkWeight) ||
        locomotion.phase < 0.f || locomotion.phase >= 1.f || locomotion.walkWeight < 0.f || locomotion.walkWeight > 1.f)
        return false;
    auto pose = idle_;
    if (locomotion.walkWeight > 0.f) {
        const auto walking = procedural::sampleClipPose(rig_, walk_, locomotion.phase * walk_.duration);
        for (std::size_t joint = 0; joint < rig_.jointCount(); ++joint) {
            pose.pos[joint] = lerp(idle_.pos[joint], walking.pos[joint], locomotion.walkWeight);
            pose.rot[joint] = slerp(idle_.rot[joint], walking.rot[joint], locomotion.walkWeight);
        }
    }
    fuhglgraphics::anim::skinMeshCpu(bindMesh_, skin_, procedural::rigPalette(rig_, pose), mesh);
    return true;
}
} // namespace fuhgame::gameplay

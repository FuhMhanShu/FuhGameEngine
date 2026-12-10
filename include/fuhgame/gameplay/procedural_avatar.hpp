#pragma once

#include <fuhglgraphics/procedural/humangen.hpp>
#include <fuhglgraphics/procedural/creature_rig.hpp>

namespace fuhgame::gameplay {

/// Presentation-only animation state. Advance from actual character movement
/// on fixed ticks, not input or render time. Collision remains authoritative.
struct LocomotionPose {
    float phase = 0.f; ///< normalized walk cycle
    float walkWeight = 0.f;
    float yaw = 0.f;   ///< facing +Z in the procedural bind coordinate system

    bool advance(fuhgl::math::Vec3 displacement, bool grounded, float seconds) noexcept;
};

/// CPU-skinned, clothed adult avatar for forward renderers (including GL 3.1).
/// Reuses the graphics project's human generator, rig and gait clip. Generate
/// once at loading time; pose() never re-meshes the anatomy or calls GL.
class ProceduralAvatar {
public:
    bool generate(unsigned seed, int resolution = 48);
    bool pose(const LocomotionPose& locomotion, fuhgl::render::MeshData& mesh) const;
    float stature() const noexcept { return stature_; }

private:
    fuhgl::render::MeshData bindMesh_;
    fuhglgraphics::anim::SkinWeights skin_;
    fuhglgraphics::procedural::CreatureRig rig_;
    fuhglgraphics::procedural::RigPose idle_;
    fuhglgraphics::anim::AnimationClip walk_;
    float stature_ = 0.f;
};

} // namespace fuhgame::gameplay

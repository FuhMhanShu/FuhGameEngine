#pragma once

/// @file human_figures.hpp
/// @brief Several animated humans for figures that something else moves (the
/// NPC agents). Each figure gets its own clothed procedural avatar, seeded from
/// its name so it keeps its look across runs, and a walk cycle driven by the
/// distance it actually moved. Presentation only and GL-free: pose() writes
/// CPU-skinned mesh data; collision and AI stay authoritative.

#include <fuhgame/gameplay/procedural_avatar.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace fuhgame::gameplay {

class HumanFigures {
public:
    /// More figures stay simple shapes (CPU skinning costs per frame).
    static constexpr std::size_t maxFigures = 16;
    /// Seed of a figure's avatar from its name (stable FNV-1a).
    static unsigned seedOf(const std::string& name) noexcept;
    /// Adds a figure of `height` metres; false (and nothing added) when full,
    /// for a bad height or when generation fails: the caller keeps its shape.
    bool add(const std::string& name, float height, int resolution = 48);
    std::size_t count() const noexcept { return figures_.size(); }
    /// Advance figure `index` by what it moved during `seconds` (one tick).
    bool advance(std::size_t index, fuhgl::math::Vec3 displacement, float seconds);
    /// Rest pose: no walk cycle (a figure that was teleported or restored).
    void settle(std::size_t index);
    const LocomotionPose& locomotion(std::size_t index) const { return figures_.at(index).locomotion; }
    /// Uniform scale from the avatar's stature to the figure's height.
    float scale(std::size_t index) const { return figures_.at(index).scale; }
    /// The avatar faces +Z in its own space.
    bool pose(std::size_t index, fuhgl::render::MeshData& mesh) const;

private:
    struct Figure {
        std::shared_ptr<const ProceduralAvatar> avatar;
        LocomotionPose locomotion;
        float scale = 1.f;
    };
    std::vector<Figure> figures_;
};

} // namespace fuhgame::gameplay

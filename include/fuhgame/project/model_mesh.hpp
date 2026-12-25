#pragma once

#include <fuhgl/render/mesh.hpp>

#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace fuhgame::project {

/// A light that belongs to a model, e.g. the flame of a lantern. It flickers and burns only at night.
struct ModelLamp {
    float at[3] = {0.f, 0.f, 0.f};              ///< in the model, metres
    float color[3] = {1.f, 0.62f, 0.28f};
    float intensity = 0.f;                      ///< 0 = none
    float radius = 12.f;
};

/// Relief for vertex colours: whatever has about this colour gets the bumps of `material` (picture "high").
/// "planks", "timber", "bark", "thatch", "hay", "rock", "iron", "cloth", "skin", "leaves", "soil", "masonry"
/// or "plain". Brightness counts little, so shades of one colour belong together.
struct ModelMaterial {
    float color[3] = {1.f, 1.f, 1.f};
    std::string material;
};

/// A named mesh (e.g. built with CSG by a game module), feet at y = 0, facing -Z.
/// Several frames are one looping animation: with `stride` > 0 it runs once per
/// `stride` metres walked, otherwise once per second.
struct ModelMesh {
    std::string name;
    std::vector<fuhgl::render::MeshData> frames;
    float stride = 0.f;
    /// Optional still part with a texture, e.g. masonry: relief comes from parallax mapping (picture
    /// "high") instead of triangles. UVs in metres. Drawn for towers and `runtime::Prop`s.
    fuhgl::render::MeshData surface{};
    std::string surfaceMaterial{}; ///< walls: "brick", "plaster", "stone", "wood", "adobe", "concrete"; roofs (V up the slope):
                                   ///< "clay-tiles", "slate", "shingles", "roof-thatch", "metal", "membrane"; vertex colours tint it
    float seconds = 0.f; ///< (last, so that modules may list the fields above)
                         ///< length of an imported clip; placed meshes play it in a loop, 0 = they stand still
    ModelLamp lamp{};    ///< shines wherever the model stands as a `runtime::Prop` or as scenery
    std::vector<ModelMaterial> materials{}; ///< use this instead of small shapes, see docs/concepts/lod.md
};

/// Frame of a looping clip of `seconds` (at least 0.001) at `time`.
inline std::size_t animationFrame(std::size_t frames, float seconds, double time) {
    const double phase = time / (seconds > 0.001f ? double(seconds) : 0.001);
    return frames == 0 ? 0 : std::size_t((phase - std::floor(phase)) * double(frames)) % frames;
}

} // namespace fuhgame::project

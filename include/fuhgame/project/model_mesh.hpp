#pragma once

#include <fuhgame/project/model_mark.hpp>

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
/// "planks", "timber", "bark", "thatch", "hay", "rock", "iron", "cloth", "skin", "leaves", "soil", "masonry",
/// "rags" (worn clothes), "decay" (dead skin), "leather", "fur", "wool", "feathers",
/// "scales", "horn", "brass", "glow" or "plain". Brightness counts little, so shades of one colour belong together.
struct ModelMaterial {
    float color[3] = {1.f, 1.f, 1.f};
    std::string material;
};

/// How scenery blocks the way of figures and bodies.
enum class ModelSolid : unsigned char {
    No,   ///< decoration, everybody walks through
    Mesh, ///< its walls: the textured `surface`, the first frame as well unless that one stands on the ground; for houses
    Box   ///< the box around the first frame; for small or gappy things such as fences, hedges, cars
};

/// How a model stands on uneven ground.
enum class ModelStand : unsigned char {
    Upright, ///< at the height of the ground below its origin
    Follow,  ///< upright, at the height below what touches the ground, e.g. a lantern beside its origin
    Lean     ///< tilts with the ground, at most 25 degrees, e.g. a fence, a hedge, a car
};

/// A place of a figure where something can be worn or held: "head", "chest", "hand.r" ... Any names; the ones games share
/// are listed in docs/concepts/tragen.md. `size` is the body part, so whatever is put there can be scaled to fit.
struct ModelSocket {
    struct Place { float at[3] = {0.f, 0.f, 0.f}; float turn[4] = {0.f, 0.f, 0.f, 1.f}; }; ///< metres and a quaternion (x, y, z, w) in the model
    std::string name;
    float size[3] = {0.f, 0.f, 0.f}; ///< width, height, depth in metres; 0 = things keep their own size
    std::vector<Place> frames;       ///< one per frame of the model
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
    ModelSolid solid = ModelSolid::No;      ///< as scenery: what nobody can walk through
    ModelStand stand = ModelStand::Upright; ///< as scenery or `runtime::Prop` on uneven ground
    float shine[3] = {0.f, 0.f, 0.f};       ///< as an effect played once (`impact`), in flight, as a `runtime::Pickup` or `runtime::Prop`: light added to its colours, seen at night too
    bool besideEffect = false;              ///< drawn although a particle effect with the same name plays; otherwise the effect replaces it
    std::vector<ModelSocket> sockets{};     ///< of a figure, see `runtime::Wear`
    float fit[3] = {0.f, 0.f, 0.f};         ///< of something worn: size of the body part it was made for, metres; its origin is the middle of that part
    std::vector<ModelMark> marks{};         ///< effects and sounds at moments of the clip, see docs/concepts/animation-marker.md
    std::vector<fuhgl::render::MeshData> distant{}; ///< of an animated figure, optional: the same poses built from few triangles, drawn from about
                                            ///< 20 m on. As many as `frames`, or none. For crowds, see docs/concepts/lod.md
};

/// Frame of a looping clip of `seconds` (at least 0.001) at `time`.
inline std::size_t animationFrame(std::size_t frames, float seconds, double time) {
    const double phase = time / (seconds > 0.001f ? double(seconds) : 0.001);
    return frames == 0 ? 0 : std::size_t((phase - std::floor(phase)) * double(frames)) % frames;
}

} // namespace fuhgame::project

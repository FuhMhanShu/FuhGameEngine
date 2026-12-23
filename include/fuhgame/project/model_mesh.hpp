#pragma once

#include <fuhgl/render/mesh.hpp>

#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace fuhgame::project {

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
    std::string surfaceMaterial{}; ///< "brick", "plaster", "stone", "wood", "adobe" or "concrete"
    float seconds = 0.f; ///< (last, so that modules may list the fields above)
                         ///< length of an imported clip; placed meshes play it in a loop, 0 = they stand still
};

/// Frame of a looping clip of `seconds` (at least 0.001) at `time`.
inline std::size_t animationFrame(std::size_t frames, float seconds, double time) {
    const double phase = time / (seconds > 0.001f ? double(seconds) : 0.001);
    return frames == 0 ? 0 : std::size_t((phase - std::floor(phase)) * double(frames)) % frames;
}

} // namespace fuhgame::project

#pragma once

#include <fuhgl/render/mesh.hpp>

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
};

} // namespace fuhgame::project

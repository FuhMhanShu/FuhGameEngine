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
};

} // namespace fuhgame::project

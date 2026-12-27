#pragma once

/// @file mesh_tiles.hpp
/// @brief Cuts a large mesh into tiles, so that only what is in view or near a lamp gets drawn. GL-free.

#include <fuhgl/render/mesh.hpp>

#include <vector>

namespace fuhgame::runtime {

/// Every triangle goes to the tile of `size` metres (X/Z) its middle lies in; vertices are copied, nothing moves,
/// so the picture stays the same. Broken triangles are left out, empty tiles as well. `size` <= 0 gives one piece.
std::vector<fuhgl::render::MeshData> tiledMesh(const fuhgl::render::MeshData& mesh, float size);

} // namespace fuhgame::runtime

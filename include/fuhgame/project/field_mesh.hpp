#pragma once

/// @file field_mesh.hpp
/// @brief Fields of a landscape as meshes that follow the ground: slightly curved furrows, standing
/// corn, stubble with sheaves, flowers, with uneven edges that fade into the ground. GL-free; the Player draws them with a coarse version for the distance.

#include <fuhgame/project/level_landscape.hpp>
#include <fuhgl/render/mesh.hpp>

#include <functional>
#include <string>
#include <vector>

namespace fuhgame::project {

using GroundHeight = std::function<float(float x, float z)>;
using GroundColour = std::function<fuhgl::math::Vec3(float x, float z)>;

bool validCrop(const std::string& crop);
/// World-space mesh. `detail` 1 = rows as they stand, smaller = wider and flatter ones (0.1..1).
/// `colour` is the ground around: the rim of the field fades into it.
fuhgl::render::MeshData buildFieldMesh(const LevelField& field, const GroundHeight& ground, float detail = 1.f, const GroundColour& colour = {});
/// A track that follows the ground: rounded bends, two ruts, grass in between, edges that fade into the ground.
fuhgl::render::MeshData buildPathMesh(const LevelPath& path, const GroundHeight& ground, const GroundColour& colour = {});
/// The same for the picture "high", with a tenth of the triangles: rows, clods, ruts and stones come from
/// textures with relief (FuhGlGraphics makeCropRowTextures() and makeTrackTextures()), the UVs fit them.
fuhgl::render::MeshData buildReliefField(const LevelField& field, const GroundHeight& ground, float detail = 1.f, const GroundColour& colour = {});
fuhgl::render::MeshData buildReliefPath(const LevelPath& path, const GroundHeight& ground, const GroundColour& colour = {});
/// Points all over the field, at most `spacing` apart: keeps trees off it, see clearLandscape().
std::vector<fuhgl::math::Vec3> fieldPoints(const LevelField& field, float spacing);
/// Places to keep free of plants: all fields, paths and scenery of a landscape.
std::vector<fuhgl::math::Vec3> farmedPlaces(const LevelLandscape& landscape);

} // namespace fuhgame::project

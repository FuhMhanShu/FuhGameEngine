#pragma once

/// @file mesh_picture.hpp
/// @brief A small HUD picture taken of a 3D mesh, e.g. an item in a bag: what
/// lies there looks like what the figure wears. Drawn by the processor once at
/// the start, no graphics context needed.

#include <fuhgame/hud/game_hud.hpp>
#include <fuhgl/render/mesh.hpp>

namespace fuhgame::hud {

struct HudShot {
    fuhgl::math::Vec3 from{0.55f, 0.45f, 1.f}; ///< the camera looks from there towards the mesh
    float roll = 0.f;      ///< degrees, clockwise; 45 lays a sword across the picture
    float margin = 0.05f;  ///< free border, share of the picture
    float ink = 0.022f;    ///< width of the outline, share of the picture; 0 = none
    float shine = 0.5f;    ///< highlights on grey and light colours, as metal has them
    fuhgl::math::Vec3 tint{1.f, 1.f, 1.f}; ///< factor on the colours
};
/// Square, `size` 8..128. The mesh fills the picture whatever its size. An empty or broken mesh gives an empty picture.
HudPicture meshPicture(const fuhgl::render::MeshData& mesh, std::string name, int size = 128, const HudShot& shot = {});

} // namespace fuhgame::hud

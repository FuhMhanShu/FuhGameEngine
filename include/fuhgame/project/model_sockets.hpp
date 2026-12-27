#pragma once

/// @file model_sockets.hpp
/// @brief Sockets of figures that were posed with fuhgl::render::sculpt, and pieces cut out of a dressed one.

#include <fuhgame/project/model_mesh.hpp>

#include <fuhgl/render/sculpt.hpp>

#include <functional>
#include <vector>

namespace fuhgame::project {

/// A place on a bone at rest: middle and size of the body part, metres, in the space of the skeleton.
struct SocketPlace {
    std::string name;
    int joint = 0;
    fuhgl::math::Vec3 middle{}, size{};
};
/// The sockets of a figure in the frames of one clip. `turned`: the skeleton looks along +Z and its meshes were turned to -Z.
std::vector<ModelSocket> modelSockets(const std::vector<SocketPlace>& places, const std::vector<fuhgl::render::sculpt::Bone>& bones,
                                      const std::vector<std::vector<fuhgl::render::sculpt::JointPose>>& frames, bool turned = true);
/// A mesh modelled on a figure at rest, moved to the origin of a socket and marked with the size it fits.
ModelMesh socketPiece(std::string name, fuhgl::render::MeshData mesh, const SocketPlace& place, bool turned = true);

} // namespace fuhgame::project

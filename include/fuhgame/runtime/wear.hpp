#pragma once

/// @file wear.hpp
/// @brief Things figures wear or hold: any model at any socket of any figure, scaled to fit. For the hero and NPCs alike.
/// See docs/concepts/tragen.md.

#include <fuhgame/project/model_mesh.hpp>

#include <functional>
#include <string>
#include <vector>

namespace fuhgame::runtime {

struct Wear {
    std::string model;          ///< a `Model`, e.g. an imported helmet; several pieces are models named "mail.chest", "mail.arm.l"
    std::string socket = {};    ///< `ModelSocket::name` of the figure; empty: every piece "model.socket" the figure has a socket for
    fuhgl::math::Vec3 shine{};  ///< light of its own, e.g. for something magic
};

/// One model at one socket of a figure.
struct WornPiece {
    std::string model;
    std::size_t socket = 0;
    fuhgl::math::Vec3 shine{};
};
/// What is drawn of `wears` on a figure with these sockets. What does not fit any socket stays away.
std::vector<WornPiece> wornPieces(const std::vector<Wear>& wears, const std::vector<project::ModelSocket>& sockets,
                                  const std::function<bool(const std::string& model)>& known);
/// From the piece to its figure. `fit`: ModelMesh::fit of the piece; it is stretched to the size of the socket.
fuhgl::math::Mat4 wornPlace(const project::ModelSocket& socket, std::size_t frame, const float (&fit)[3]);

} // namespace fuhgame::runtime

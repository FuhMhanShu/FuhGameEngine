#include <fuhgame/runtime/wear.hpp>

#include <fuhgl/math.hpp>

#include <algorithm>

namespace fuhgame::runtime {
using fuhgl::math::Mat4;
using fuhgl::math::Vec3;

std::vector<WornPiece> wornPieces(const std::vector<Wear>& wears, const std::vector<project::ModelSocket>& sockets,
                                  const std::function<bool(const std::string& model)>& known) {
    std::vector<WornPiece> pieces;
    for (const auto& wear : wears) {
        if (wear.model.empty()) continue;
        for (std::size_t i = 0; i < sockets.size(); ++i) {
            const auto name = wear.socket.empty() ? wear.model + '.' + sockets[i].name : wear.model;
            if ((wear.socket.empty() || wear.socket == sockets[i].name) && known(name)) pieces.push_back({name, i, wear.shine});
        }
    }
    return pieces;
}

Mat4 wornPlace(const project::ModelSocket& socket, std::size_t frame, const float (&fit)[3]) {
    if (socket.frames.empty()) return Mat4{};
    const auto& place = socket.frames[std::min(frame, socket.frames.size() - 1)];
    const auto size = [&](int k) { return fit[k] > 0.f && socket.size[k] > 0.f ? socket.size[k] / fit[k] : 1.f; };
    return fuhgl::math::translate({place.at[0], place.at[1], place.at[2]}) *
           fuhgl::math::toMat4(fuhgl::math::Quat{place.turn[0], place.turn[1], place.turn[2], place.turn[3]}) * fuhgl::math::scale(Vec3{size(0), size(1), size(2)});
}

} // namespace fuhgame::runtime

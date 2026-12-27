#include <fuhgame/project/model_sockets.hpp>

#include <utility>

namespace fuhgame::project {
using fuhgl::math::Quat;
using fuhgl::math::Vec3;

std::vector<ModelSocket> modelSockets(const std::vector<SocketPlace>& places, const std::vector<fuhgl::render::sculpt::Bone>& bones,
                                      const std::vector<std::vector<fuhgl::render::sculpt::JointPose>>& frames, bool turned) {
    std::vector<ModelSocket> sockets;
    for (const auto& place : places) {
        ModelSocket socket{place.name, {place.size.x, place.size.y, place.size.z}, {}};
        for (const auto& poses : frames) { // the same chain as sculpt::pose()
            std::vector<Quat> rotation(bones.size());
            std::vector<Vec3> position(bones.size());
            for (std::size_t i = 0; i < bones.size() && i < poses.size(); ++i) {
                const int parent = bones[i].parent;
                if (parent < 0 || std::size_t(parent) >= i) rotation[i] = poses[i].rotation, position[i] = bones[i].rest + poses[i].offset;
                else {
                    rotation[i] = rotation[std::size_t(parent)] * poses[i].rotation;
                    position[i] = position[std::size_t(parent)] + rotation[std::size_t(parent)] * (bones[i].rest - bones[std::size_t(parent)].rest + poses[i].offset);
                }
            }
            const auto j = std::size_t(place.joint);
            if (j >= bones.size()) continue;
            const Vec3 at = rotation[j] * (place.middle - bones[j].rest) + position[j];
            const auto& q = rotation[j];
            const float s = turned ? -1.f : 1.f;
            socket.frames.push_back({{s * at.x, at.y, s * at.z}, {s * q.x, q.y, s * q.z, q.w}});
        }
        sockets.push_back(std::move(socket));
    }
    return sockets;
}

ModelMesh socketPiece(std::string name, fuhgl::render::MeshData mesh, const SocketPlace& place, bool turned) {
    const float s = turned ? -1.f : 1.f;
    for (std::size_t v = 0; v < mesh.vertexCount(); ++v) {
        float* f = &mesh.vertices[v * fuhgl::render::MeshData::kFloatsPerVertex];
        f[0] = s * (f[0] - place.middle.x); f[1] -= place.middle.y; f[2] = s * (f[2] - place.middle.z);
        f[3] *= s; f[5] *= s;
    }
    ModelMesh model;
    model.name = std::move(name);
    model.frames.push_back(std::move(mesh));
    model.fit[0] = place.size.x; model.fit[1] = place.size.y; model.fit[2] = place.size.z;
    return model;
}

} // namespace fuhgame::project

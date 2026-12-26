#include <fuhgame/runtime/scenery_ground.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

namespace fuhgame::runtime {
namespace {
using namespace fuhgl::math;
constexpr std::size_t stride = fuhgl::render::MeshData::kFloatsPerVertex;
constexpr float steepest = 0.466f; // tan 25 degrees

struct Bounds {
    Vec3 low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};
    bool empty() const { return !(high.x > low.x && high.y > low.y && high.z > low.z); }
};
Bounds boundsOf(const fuhgl::render::MeshData& mesh, float below = 1e9f) {
    Bounds b;
    for (std::size_t v = 0; v + stride <= mesh.vertices.size(); v += stride) {
        const float* p = &mesh.vertices[v];
        if (p[1] > below) continue;
        for (int i = 0; i < 3; ++i) { b.low[i] = std::min(b.low[i], p[i]); b.high[i] = std::max(b.high[i], p[i]); }
    }
    return b;
}
/// Triangles of a model in its own space.
std::vector<Vec3> solidParts(const project::ModelMesh& model) {
    std::vector<Vec3> corners;
    if (model.solid == project::ModelSolid::Box) {
        const auto b = boundsOf(model.frames.empty() || model.frames[0].vertices.empty() ? model.surface : model.frames[0]);
        if (b.empty()) return corners;
        const auto corner = [&](int i) { return Vec3{i & 1 ? b.high.x : b.low.x, i & 2 ? b.high.y : b.low.y, i & 4 ? b.high.z : b.low.z}; };
        for (const int i : {0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1, 2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3}) corners.push_back(corner(i));
    } else if (model.solid == project::ModelSolid::Mesh) {
        const auto add = [&](const fuhgl::render::MeshData& mesh) {
            for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
                for (std::size_t k = 0; k < 3; ++k) {
                    const float* p = &mesh.vertices[std::size_t(mesh.indices[i + k]) * stride];
                    corners.push_back({p[0], p[1], p[2]});
                }
        };
        add(model.surface);
        const bool stands = !model.surface.indices.empty() && boundsOf(model.surface).low.y < 1.f; // else it is only a part higher up
        if (!stands && !model.frames.empty()) add(model.frames[0]);
    }
    return corners;
}
} // namespace

Footprint footprint(const project::ModelMesh& model) {
    if (model.stand == project::ModelStand::Upright) return {};
    const auto& mesh = !model.frames.empty() && !model.frames[0].vertices.empty() ? model.frames[0] : model.surface;
    const auto b = boundsOf(mesh, 0.4f);
    if (!(b.high.x > b.low.x && b.high.z > b.low.z)) return {};
    return {{(b.low.x + b.high.x) * 0.5f, (b.low.z + b.high.z) * 0.5f}, {(b.high.x - b.low.x) * 0.5f, (b.high.z - b.low.z) * 0.5f}, model.stand == project::ModelStand::Lean};
}

SceneryPose standOn(float x, float z, float yaw, float size, const Footprint& foot, const GroundAt& ground) {
    SceneryPose pose{{x, ground(x, z), z}, fromAxisAngle(yaw, {0.f, 1.f, 0.f})};
    if (foot.empty()) return pose;
    const Vec3 right = pose.turn * Vec3{1.f, 0.f, 0.f}, ahead = pose.turn * Vec3{0.f, 0.f, 1.f};
    const Vec3 middle = pose.at + (right * foot.middle.x + ahead * foot.middle.y) * size;
    const float a = std::max(foot.half.x * size, 0.2f), b = std::max(foot.half.y * size, 0.2f);
    const auto height = [&](float i, float k) { const Vec3 p = middle + right * (a * i) + ahead * (b * k); return ground(p.x, p.z); };
    const float r0 = height(-1.f, 0.f), r1 = height(1.f, 0.f), a0 = height(0.f, -1.f), a1 = height(0.f, 1.f);
    if (!foot.tilts) { pose.at.y = (r0 + r1 + a0 + a1) * 0.25f; return pose; }
    const float rise = std::clamp((r1 - r0) / (2.f * a), -steepest, steepest), climb = std::clamp((a1 - a0) / (2.f * b), -steepest, steepest);
    const Vec3 up = normalize(Vec3{0.f, 1.f, 0.f} - right * rise - ahead * climb);
    const Vec3 axis = cross(Vec3{0.f, 1.f, 0.f}, up);
    const float sine = length(axis);
    if (sine > 1e-5f) pose.turn = fromAxisAngle(std::atan2(sine, up.y), axis * (1.f / sine)) * pose.turn;
    // The middle of the footprint lies at the mean of the ground around it.
    pose.at.y = (r0 + r1 + a0 + a1) * 0.25f - (rise * foot.middle.x + climb * foot.middle.y) * size;
    return pose;
}

bool addSolidScenery(const project::LevelLandscape& landscape, const GroundAt& ground, const FindModel& find,
                     physics::CollisionWorld& collision, std::size_t& triangles, std::string& error) {
    struct Part { std::vector<Vec3> corners; Footprint foot; };
    std::map<std::string, Part> parts;
    std::vector<physics::CollisionTriangle> all;
    triangles = 0;
    for (const auto& item : landscape.scenery) {
        if (item.roam > 0) continue;
        const auto [known, fresh] = parts.try_emplace(item.model);
        if (fresh)
            if (const auto model = find(item.model); model && model->solid != project::ModelSolid::No) known->second = {solidParts(*model), footprint(*model)};
        const auto& part = known->second;
        if (part.corners.empty()) continue;
        const auto pose = sceneryPose(item, part.foot, ground);
        const auto placed = [&](std::size_t i) { return pose.at + pose.turn * (part.corners[i] * float(item.size)); };
        for (std::size_t i = 0; i + 2 < part.corners.size(); i += 3) all.push_back({placed(i), placed(i + 1), placed(i + 2)});
    }
    if (all.empty()) return true;
    physics::TriangleBvh solid;
    if (!solid.build(all)) { error = "Cannot make the scenery solid: broken mesh"; return false; }
    triangles = solid.triangleCount();
    return triangles == 0 || collision.addMesh(std::move(solid));
}

} // namespace fuhgame::runtime

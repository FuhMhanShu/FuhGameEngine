#include <fuhgame/project/level_world.hpp>

#include <fuhgl/render/simplify.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <map>
#include <numeric>
#include <thread>
#include <vector>

namespace fuhgame::project {
namespace {
using fuhgl::math::Vec3;
using fuhgl::render::MeshData;
constexpr std::size_t stride = MeshData::kFloatsPerVertex;

/// One loose piece of a plant: a leaf or a segment of a branch.
struct Piece {
    std::vector<std::size_t> triangles; ///< first index of each triangle
    Vec3 center{}, color{}, normal{};
    float size = 0.f;
    std::uint32_t order = 0; ///< fixed shuffle, so thinning leaves no pattern
    bool leaf = false;
    bool inside = false; ///< hidden in the crown, see addCrown()
};

std::vector<Piece> pieces(const MeshData& mesh) {
    std::vector<std::size_t> parent(mesh.vertexCount());
    std::iota(parent.begin(), parent.end(), std::size_t(0));
    const auto root = [&](std::size_t v) {
        while (parent[v] != v) v = parent[v] = parent[parent[v]];
        return v;
    };
    const auto at = [&](std::size_t v) { return &mesh.vertices[v * stride]; };
    std::map<std::array<float, 3>, std::size_t> places; // seams split vertices, positions join them
    for (std::size_t v = 0; v < mesh.vertexCount(); ++v) {
        const auto [found, fresh] = places.try_emplace({at(v)[0], at(v)[1], at(v)[2]}, v);
        if (!fresh) parent[root(v)] = root(found->second);
    }
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        parent[root(mesh.indices[i])] = root(mesh.indices[i + 1]);
        parent[root(mesh.indices[i + 1])] = root(mesh.indices[i + 2]);
    }
    std::map<std::size_t, std::size_t> slot;
    std::vector<Piece> result;
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const auto [found, fresh] = slot.try_emplace(root(mesh.indices[i]), result.size());
        if (fresh) result.emplace_back();
        result[found->second].triangles.push_back(i);
    }
    std::uint32_t number = 0;
    for (auto& piece : result) {
        Vec3 low{1e9f, 1e9f, 1e9f}, high = low * -1.f;
        float corners = 0.f;
        for (const auto first : piece.triangles)
            for (std::size_t k = 0; k < 3; ++k) {
                const float* v = at(mesh.indices[first + k]);
                piece.center = piece.center + Vec3{v[0], v[1], v[2]};
                piece.color = piece.color + Vec3{v[6], v[7], v[8]};
                low = {std::min(low.x, v[0]), std::min(low.y, v[1]), std::min(low.z, v[2])};
                high = {std::max(high.x, v[0]), std::max(high.y, v[1]), std::max(high.z, v[2])};
                ++corners;
            }
        piece.center = piece.center * (1.f / corners);
        piece.color = piece.color * (1.f / corners);
        piece.size = length(high - low);
        piece.leaf = piece.color.y > piece.color.x * 1.05f; // green; bark is brown or grey
        const float* v = at(mesh.indices[piece.triangles.front()]);
        piece.normal = normalize(Vec3{v[3], v[4], v[5]});
        piece.order = (++number) * 2654435761u;
    }
    return result;
}

/// A leaf as a diamond with two sides (4 triangles), `grow` times as large.
void addLeaf(MeshData& out, const MeshData& mesh, const Piece& piece, float grow) {
    const auto position = [&](std::size_t index) {
        const float* v = &mesh.vertices[mesh.indices[index] * stride];
        return Vec3{v[0], v[1], v[2]};
    };
    Vec3 stem = piece.center, tip = piece.center;
    const auto farthest = [&](Vec3 from) {
        Vec3 best = from;
        for (const auto first : piece.triangles)
            for (std::size_t k = 0; k < 3; ++k)
                if (length(position(first + k) - from) > length(best - from)) best = position(first + k);
        return best;
    };
    stem = farthest(piece.center);
    tip = farthest(stem);
    const Vec3 along = tip - stem;
    if (length(along) < 1e-5f) return;
    const Vec3 axis = normalize(along);
    Vec3 side{};
    for (const auto first : piece.triangles)
        for (std::size_t k = 0; k < 3; ++k) {
            const Vec3 offset = position(first + k) - stem, across = offset - axis * dot(offset, axis);
            if (length(across) > length(side)) side = across;
        }
    if (length(side) < 1e-5f) return;
    const Vec3 middle = (stem + tip) * 0.5f;
    std::array<Vec3, 4> corner{stem, middle + side, tip, middle - side};
    for (auto& c : corner) c = piece.center + (c - piece.center) * grow;
    Vec3 face = normalize(cross(corner[1] - corner[0], corner[2] - corner[0]));
    for (int back = 0; back < 2; ++back) {
        const auto base = unsigned(out.vertexCount());
        // Lean towards the sky like the generator's leaves: soft light on both sides.
        const Vec3 normal = normalize(face + Vec3{0.f, 0.35f, 0.f});
        for (int k = 0; k < 4; ++k) {
            const float shade = k == 0 ? 0.85f : k == 2 ? 1.1f : 1.f;
            const Vec3 c = piece.color * shade;
            out.vertices.insert(out.vertices.end(), {corner[std::size_t(k)].x, corner[std::size_t(k)].y, corner[std::size_t(k)].z,
                normal.x, normal.y, normal.z, c.x, c.y, c.z, k == 1 ? 1.f : 0.f, k == 2 ? 1.f : 0.f});
        }
        if (back == 0) out.indices.insert(out.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
        else out.indices.insert(out.indices.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
        face = face * -1.f;
    }
}

/// Closed bodies inside the crown, so that nobody looks through it between fewer leaves: the leaves fall into
/// groups, each becomes a rugged lump of 20 flat faces in their colour. Leaves inside a lump go last.
/// Only for crowns above a trunk; a bush of stalks or a fern would turn into a boulder.
void addCrown(MeshData& out, std::vector<Piece>& leaves, float height) {
    float lowest = height;
    for (const auto& leaf : leaves) lowest = std::min(lowest, leaf.center.y);
    if (leaves.size() < 40 || height < 2.f || lowest < height * 0.12f) return;
    constexpr std::size_t groups = 9;
    std::array<Vec3, groups> middle{};
    std::array<float, groups> members{};
    std::vector<std::size_t> of(leaves.size(), 0);
    // Seeds far from each other, then a few rounds of k-means.
    middle[0] = leaves.front().center;
    for (std::size_t g = 1; g < groups; ++g) {
        float best = -1.f;
        for (const auto& leaf : leaves) {
            float nearest = 1e9f;
            for (std::size_t k = 0; k < g; ++k) nearest = std::min(nearest, length(leaf.center - middle[k]));
            if (nearest > best) { best = nearest; middle[g] = leaf.center; }
        }
    }
    for (int round = 0; round < 6; ++round) {
        std::array<Vec3, groups> sum{};
        members = {};
        for (std::size_t i = 0; i < leaves.size(); ++i) {
            for (std::size_t g = 0; g < groups; ++g)
                if (length(leaves[i].center - middle[g]) < length(leaves[i].center - middle[of[i]])) of[i] = g;
            sum[of[i]] = sum[of[i]] + leaves[i].center;
            members[of[i]] += 1.f;
        }
        for (std::size_t g = 0; g < groups; ++g) if (members[g] > 0.f) middle[g] = sum[g] * (1.f / members[g]);
    }
    const float t = 1.618034f;
    const std::array<Vec3, 12> ball{{{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0}, {0, -1, t}, {0, 1, t}, {0, -1, -t}, {0, 1, -t}, {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}}};
    constexpr unsigned faces[60] = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
                                    3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1};
    for (std::size_t g = 0; g < groups; ++g) {
        if (members[g] < 4.f) continue;
        Vec3 spread{}, color{};
        for (std::size_t i = 0; i < leaves.size(); ++i) {
            if (of[i] != g) continue;
            const Vec3 d = leaves[i].center - middle[g];
            spread = spread + Vec3{d.x * d.x, d.y * d.y, d.z * d.z};
            color = color + leaves[i].color;
        }
        const auto radius = [&](float square) { return std::min(1.35f * std::sqrt(square / members[g]), 0.075f * height); };
        const Vec3 size{radius(spread.x), radius(spread.y), radius(spread.z)};
        color = color * (1.f / members[g]);
        const auto corner = [&](unsigned k) {
            const Vec3 n = normalize(ball[k]);
            const float dent = 0.72f + 0.11f * float((k * 7 + g * 3) % 5);
            return middle[g] + Vec3{n.x * size.x, n.y * size.y, n.z * size.z} * dent;
        };
        for (std::size_t f = 0; f < 60; f += 3) {
            const Vec3 a = corner(faces[f]), b = corner(faces[f + 1]), c = corner(faces[f + 2]);
            const Vec3 face = normalize(cross(b - a, c - a)), normal = normalize(face + Vec3{0.f, 0.35f, 0.f});
            const Vec3 shade = color * (0.78f + 0.12f * face.y + 0.05f * float((f / 3 * 7 + g) % 4));
            const auto base = unsigned(out.vertexCount());
            for (const Vec3& at : {a, b, c})
                out.vertices.insert(out.vertices.end(), {at.x, at.y, at.z, normal.x, normal.y, normal.z, shade.x, shade.y, shade.z, 0.f, 0.f});
            out.indices.insert(out.indices.end(), {base, base + 1, base + 2});
        }
        for (std::size_t i = 0; i < leaves.size(); ++i) {
            if (of[i] != g) continue;
            const Vec3 d = leaves[i].center - middle[g];
            const float x = d.x / std::max(size.x, 1e-3f), y = d.y / std::max(size.y, 1e-3f), z = d.z / std::max(size.z, 1e-3f);
            leaves[i].inside = x * x + y * y + z * z < 0.6f;
        }
    }
}

} // namespace

MeshData simplifiedPlant(const MeshData& mesh, std::size_t maxTriangles) {
    if (fuhgl::render::triangleCount(mesh) <= maxTriangles) return mesh;
    auto all = pieces(mesh);
    std::vector<Piece> leaves, wood;
    for (auto& piece : all) (piece.leaf ? leaves : wood).push_back(std::move(piece));
    if (leaves.size() < 8) { // no crown of loose leaves
        fuhgl::render::ReduceOptions options;
        options.maxTriangles = maxTriangles;
        return fuhgl::render::reduceMesh(mesh, options);
    }
    MeshData out;
    // Trunk and thick branches first; the crown hides the missing twigs. By size alone: knots and moss have ten
    // times the triangles of the trunk's sections, which once were left out for them (stumps, crowns in the air).
    std::stable_sort(wood.begin(), wood.end(), [](const Piece& a, const Piece& b) { return a.size > b.size; });
    const std::size_t woodBudget = maxTriangles / 2;
    for (const auto& piece : wood) {
        if (piece.triangles.size() > 60 && piece.triangles.size() * 4 > woodBudget) continue;
        if (out.indices.size() / 3 + piece.triangles.size() > woodBudget) continue;
        for (const auto first : piece.triangles)
            for (std::size_t k = 0; k < 3; ++k) {
                const auto v = mesh.vertices.begin() + std::ptrdiff_t(mesh.indices[first + k] * stride);
                out.indices.push_back(unsigned(out.vertexCount()));
                out.vertices.insert(out.vertices.end(), v, v + std::ptrdiff_t(stride));
            }
    }
    float height = 0.1f;
    for (std::size_t v = 0; v < mesh.vertexCount(); ++v) height = std::max(height, mesh.vertices[v * stride + 1]);
    if (maxTriangles >= 300) addCrown(out, leaves, height);
    const std::size_t budget = (maxTriangles - std::min(maxTriangles, out.indices.size() / 3)) / 4;
    std::stable_sort(leaves.begin(), leaves.end(), [](const Piece& a, const Piece& b) { return a.inside != b.inside ? b.inside : a.order < b.order; });
    const std::size_t keep = std::min(budget, leaves.size());
    // Fewer leaves cover the same area when each one grows.
    // Not beyond a sixth of the plant: big-leaved plants would end up as a few giant blades.
    float size = 0.f;
    for (const auto& leaf : leaves) size += leaf.size / float(leaves.size());
    const float grow = std::min(std::sqrt(float(leaves.size()) / float(std::max<std::size_t>(keep, 1))),
                                std::clamp(height / 6.f / std::max(size, 1e-3f), 1.f, 3.f));
    for (std::size_t i = 0; i < keep; ++i) addLeaf(out, mesh, leaves[i], grow);
    return out;
}

void simplifyPlants(fuhglgraphics::procedural::GeneratedWorld& world, std::size_t maxTriangles) {
    auto& meshes = world.vegetationPrototypes;
    std::atomic<std::size_t> next{0};
    const auto work = [&] {
        for (std::size_t i = next++; i < meshes.size(); i = next++)
            meshes[i] = simplifiedPlant(meshes[i], maxTriangles);
    };
    std::vector<std::thread> helpers;
    for (unsigned i = 1; i < std::clamp(std::thread::hardware_concurrency(), 1u, 8u); ++i) helpers.emplace_back(work);
    work();
    for (auto& helper : helpers) helper.join();
}

} // namespace fuhgame::project

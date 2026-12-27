// A large mesh in tiles: nothing lost, nothing moved, each tile near its place.
#include <fuhgame/runtime/mesh_tiles.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>

int main() {
    using fuhgl::render::MeshData;
    constexpr std::size_t stride = MeshData::kFloatsPerVertex;
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { if (!ok) { std::cerr << "FAILED: " << what << '\n'; ++failures; } };
    MeshData floor; // 40 x 40 m in squares of one metre
    for (int z = 0; z <= 40; ++z)
        for (int x = 0; x <= 40; ++x) floor.vertices.insert(floor.vertices.end(), {float(x - 20), 0.f, float(z - 20), 0, 1, 0, 1, 1, 1, 0, 0});
    for (unsigned z = 0; z < 40; ++z)
        for (unsigned x = 0; x < 40; ++x) {
            const unsigned a = z * 41 + x;
            for (const unsigned i : {a, a + 41, a + 1, a + 1, a + 41, a + 42}) floor.indices.push_back(i);
        }
    const auto area = [&](const MeshData& mesh) {
        double sum = 0.;
        for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const float *a = &mesh.vertices[mesh.indices[i] * stride], *b = &mesh.vertices[mesh.indices[i + 1] * stride], *c = &mesh.vertices[mesh.indices[i + 2] * stride];
            sum += 0.5 * std::abs((b[0] - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (b[2] - a[2]));
        }
        return sum;
    };
    const auto tiles = fuhgame::runtime::tiledMesh(floor, 10.f);
    check(tiles.size() == 16, "sixteen tiles");
    std::size_t triangles = 0;
    double whole = 0.;
    bool compact = true;
    for (const auto& tile : tiles) {
        triangles += tile.indices.size() / 3;
        whole += area(tile);
        float low = 1e9f, high = -1e9f;
        for (std::size_t v = 0; v < tile.vertices.size(); v += stride) low = std::min(low, tile.vertices[v]), high = std::max(high, tile.vertices[v]);
        compact = compact && high - low <= 10.01f && tile.vertices.size() / stride == 121;
    }
    check(triangles == floor.indices.size() / 3 && std::abs(whole - 1600.) < 1e-3, "nothing lost");
    check(compact, "small, and shared corners stay shared");
    check(fuhgame::runtime::tiledMesh(floor, 0.f).size() == 1 && fuhgame::runtime::tiledMesh({}, 10.f).empty(), "one piece, or none");
    MeshData broken = floor;
    broken.indices = {0, 1, 999999};
    check(fuhgame::runtime::tiledMesh(broken, 10.f).empty(), "a broken triangle is left out");
    return failures == 0 ? 0 : 1;
}

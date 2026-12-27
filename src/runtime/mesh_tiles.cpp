#include <fuhgame/runtime/mesh_tiles.hpp>

#include <cmath>
#include <cstdint>
#include <map>
#include <unordered_map>
#include <utility>

namespace fuhgame::runtime {

std::vector<fuhgl::render::MeshData> tiledMesh(const fuhgl::render::MeshData& mesh, float size) {
    using fuhgl::render::MeshData;
    constexpr std::size_t stride = MeshData::kFloatsPerVertex;
    struct Tile { MeshData mesh; std::unordered_map<std::uint32_t, std::uint32_t> vertices; };
    std::map<std::pair<int, int>, Tile> tiles;
    const std::size_t vertexCount = mesh.vertices.size() / stride, corners = mesh.indices.empty() ? vertexCount : mesh.indices.size();
    for (std::size_t i = 0; i + 2 < corners; i += 3) {
        std::uint32_t corner[3];
        float x = 0.f, z = 0.f;
        bool whole = true;
        for (std::size_t k = 0; k < 3; ++k) {
            corner[k] = mesh.indices.empty() ? std::uint32_t(i + k) : std::uint32_t(mesh.indices[i + k]);
            if (corner[k] >= vertexCount) { whole = false; break; }
            x += mesh.vertices[corner[k] * stride] / 3.f;
            z += mesh.vertices[corner[k] * stride + 2] / 3.f;
        }
        if (!whole || !std::isfinite(x) || !std::isfinite(z)) continue;
        auto& tile = tiles[size > 0.f ? std::pair{int(std::floor(x / size)), int(std::floor(z / size))} : std::pair{0, 0}];
        for (const auto from : corner) {
            const auto [known, fresh] = tile.vertices.try_emplace(from, std::uint32_t(tile.mesh.vertices.size() / stride));
            if (fresh) tile.mesh.vertices.insert(tile.mesh.vertices.end(), mesh.vertices.begin() + std::ptrdiff_t(from * stride), mesh.vertices.begin() + std::ptrdiff_t((from + 1) * stride));
            tile.mesh.indices.push_back(known->second);
        }
    }
    std::vector<MeshData> output;
    output.reserve(tiles.size());
    for (auto& [at, tile] : tiles) output.push_back(std::move(tile.mesh));
    return output;
}

} // namespace fuhgame::runtime

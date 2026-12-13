#include <fuhgame/physics/chunk_collision.hpp>

#include <cmath>

namespace fuhgame::physics {
namespace stream = fuhglgraphics::world;
namespace {

bool solid(stream::ChunkMeshKind kind) {
    switch (kind) {
    case stream::ChunkMeshKind::Rocks:
    case stream::ChunkMeshKind::Roads:
    case stream::ChunkMeshKind::Bridges:
    case stream::ChunkMeshKind::BuildingWalls:
    case stream::ChunkMeshKind::BuildingRoof:
    case stream::ChunkMeshKind::BuildingDetail:
    case stream::ChunkMeshKind::BuildingGlass:
    case stream::ChunkMeshKind::CityGround:
    case stream::ChunkMeshKind::CityRoads:
    case stream::ChunkMeshKind::CityPavements:
    case stream::ChunkMeshKind::CityWalls: return true;
    default: return false; // vegetation, decorative clutter, terrain skirts
    }
}

bool appendMesh(const fuhgl::render::MeshData& mesh, std::vector<CollisionTriangle>& triangles) {
    constexpr std::size_t stride = fuhgl::render::MeshData::kFloatsPerVertex;
    if (mesh.vertices.size() % stride) return false;
    const auto vertexCount = mesh.vertexCount();
    const auto count = mesh.indices.empty() ? vertexCount : mesh.indices.size();
    if (count % 3) return false;
    auto index = [&](std::size_t i) { return mesh.indices.empty() ? i : static_cast<std::size_t>(mesh.indices[i]); };
    auto position = [&](std::size_t i) {
        const auto offset = index(i)*stride;
        return fuhgl::math::Vec3{mesh.vertices[offset],mesh.vertices[offset+1],mesh.vertices[offset+2]};
    };
    for (std::size_t i=0;i<count;i+=3) {
        if (index(i)>=vertexCount || index(i+1)>=vertexCount || index(i+2)>=vertexCount) return false;
        triangles.push_back({position(i),position(i+1),position(i+2),staticLayer});
    }
    return true;
}
}

bool buildMeshCollision(const std::vector<const fuhgl::render::MeshData*>& meshes, TriangleBvh& collider) {
    std::vector<CollisionTriangle> triangles;
    for (const auto* mesh : meshes)
        if (!mesh || !appendMesh(*mesh, triangles)) return false;
    return collider.build(triangles);
}

bool buildChunkCollision(const stream::ChunkData& chunk, TriangleBvh& collider) {
    for (const auto& instances : chunk.instances)
        if (solid(instances.kind) && !instances.world.empty()) return false;
    std::vector<CollisionTriangle> triangles;
    for (const auto& mesh : chunk.meshes) {
        if (!solid(mesh.kind)) continue;
        if (mesh.lods.empty() || !appendMesh(mesh.lods.front(),triangles)) return false;
    }
    return collider.build(triangles);
}

bool prepareChunk(const fuhglgraphics::procedural::GeneratedWorld& world,const stream::StreamParams& params,
                  stream::ChunkCoord coord,PreparedChunk& result,
                  const std::map<stream::ChunkCoord,stream::CityChunkParts>* cityParts) {
    if (params.chunksPerSide <= 0 || params.chunksPerSide > std::min(world.gridW-1,world.gridH-1) ||
        coord.x < 0 || coord.z < 0 || coord.x >= params.chunksPerSide || coord.z >= params.chunksPerSide ||
        params.instancedHouses || (params.streamCities && !cityParts)) return false;
    PreparedChunk prepared;
    prepared.render=stream::buildChunk(world,params,coord,cityParts);
    if (prepared.render.meshes.empty() || !buildChunkCollision(prepared.render,prepared.collision)) return false;
    result=std::move(prepared);
    return true;
}

} // namespace fuhgame::physics

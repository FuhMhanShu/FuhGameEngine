#pragma once

#include <fuhgame/physics/triangle_bvh.hpp>
#include <fuhglgraphics/world/streaming.hpp>

namespace fuhgame::physics {

/// Construct physics from the exact world-space full-detail render meshes.
/// Terrain is deliberately excluded (global heightfield fallback). Reject
/// malformed mesh buffers or instanced houses, rather than silently omit solids.
/// Static triangles of plain meshes (no chunk semantics), e.g. dungeon floors and walls.
bool buildMeshCollision(const std::vector<const fuhgl::render::MeshData*>& meshes, TriangleBvh& collider);
bool buildChunkCollision(const fuhglgraphics::world::ChunkData& chunk, TriangleBvh& collider);

/// Worker-built payload: render and collision are generated from the same
/// CPU data before either becomes resident. No GL calls or borrowed mesh arrays.
struct PreparedChunk {
    fuhglgraphics::world::ChunkData render;
    TriangleBvh collision;
};

/// Reuse FuhGlGraphics' chunk builders. The caller can run this on a worker;
/// keep world and pre-cut city data immutable. Render code should activate the
/// collider only when the corresponding render chunk is attached.
bool prepareChunk(const fuhglgraphics::procedural::GeneratedWorld& world,
                  const fuhglgraphics::world::StreamParams& params,
                  fuhglgraphics::world::ChunkCoord coord, PreparedChunk& result,
                  const std::map<fuhglgraphics::world::ChunkCoord, fuhglgraphics::world::CityChunkParts>* cityParts = nullptr);

} // namespace fuhgame::physics

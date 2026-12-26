#pragma once

#include <fuhgame/physics/triangle_bvh.hpp>
#include <fuhglgraphics/world/streaming.hpp>
#include <map>
#include <vector>

namespace fuhglgraphics::procedural { struct GeneratedWorld; }

namespace fuhgame::physics {

/// Static CPU collision world. References the original GeneratedWorld heightmap
/// rather than copying/resampling it; the world must outlive this object and
/// remain immutable. Static triangle BVHs are activated per resident chunk;
/// the full terrain heightfield remains available even when chunks unload.
class CollisionWorld {
public:
    struct ResidentChunk {
        TriangleBvh collider;
        // A reloaded chunk at the same coordinate has a different revision.
        std::uint64_t revision;
    };
    using ResidentChunks = std::map<fuhglgraphics::world::ChunkCoord, ResidentChunk>;
    explicit CollisionWorld(const fuhglgraphics::procedural::GeneratedWorld& terrain) noexcept : terrain_(terrain) {}
    CollisionWorld(const fuhglgraphics::procedural::GeneratedWorld&&) = delete;
    bool sampleTerrain(float x, float z, TerrainSample& sample) const noexcept;
    /// Cell spacing in world units, or zero when no valid terrain exists.
    float terrainSpacing() const noexcept;
    const fuhglgraphics::procedural::GeneratedWorld& terrain() const noexcept { return terrain_; }
    const ResidentChunks& residentChunks() const noexcept { return chunks_; }
    bool addBox(const StaticBox& box);
    const std::vector<StaticBox>& boxes() const noexcept { return boxes_; }
    /// Change a box's layer; 0 switches it off (e.g. an open door). The terrain
    /// layer is reserved. Returns false for an unknown index or that layer.
    bool setBoxLayer(std::size_t index, LayerMask layer) noexcept;
    /// Move a box (e.g. one following a dynamic body). Rejects invalid bounds.
    bool setBoxBounds(std::size_t index, const Aabb& bounds) noexcept;
    /// Opt in to residency gating; zero disables it. Configure before activation.
    bool configureChunks(int chunksPerSide) noexcept;
    bool activateChunk(fuhglgraphics::world::ChunkCoord coord, TriangleBvh&& collider);
    bool deactivateChunk(fuhglgraphics::world::ChunkCoord coord) noexcept;
    bool isChunkActive(fuhglgraphics::world::ChunkCoord coord) const noexcept;
    std::size_t activeChunkCount() const noexcept { return chunks_.size(); }
    /// A one-chunk safety ring covers meshes assigned by placement/centroid
    /// which extend over a chunk boundary. Missing data blocks horizontal motion.
    bool chunksReady(float x, float z, float radius) const noexcept;
    /// A mesh that is always there whatever chunks are loaded, e.g. scenery. Listed among the
    /// resident chunks at the coordinate {-1, -1 - n}, so queries and rigid bodies see it. After configureChunks().
    bool addMesh(TriangleBvh&& collider);
    /// Closest triangle hit, independent of terrain and static boxes.
    bool raycastMeshes(fuhgl::math::Vec3 start, fuhgl::math::Vec3 end, RayHit& hit,
                       LayerMask mask, float minAbsNormalY = 0.f) const noexcept;
    /// Conservative body envelope versus triangles; walkable supports below
    /// the feet are ignored rather than treated as penetrations in slopes.
    bool meshBlocks(const Aabb& body, float minNormalY, LayerMask mask) const noexcept;
    /// Closest segment hit, filtered by layers. Exact slab test for boxes;
    /// heightfield crossing is sampled then refined (suitable for short camera
    /// probes, not a continuous terrain mesh collider). Start inside => t=0.
    bool raycast(fuhgl::math::Vec3 start, fuhgl::math::Vec3 end, RayHit& hit,
                 LayerMask mask = allLayers) const noexcept;

private:
    const fuhglgraphics::procedural::GeneratedWorld& terrain_;
    std::vector<StaticBox> boxes_;
    int chunksPerSide_ = 0;
    ResidentChunks chunks_;
    std::uint64_t nextChunkRevision_ = 1;
};

} // namespace fuhgame::physics

#pragma once

#include <fuhgl/math.hpp>
#include <cstdint>
#include <vector>

namespace fuhglgraphics::procedural { struct GeneratedWorld; }

namespace fuhgame::physics {

using LayerMask = std::uint32_t;
constexpr LayerMask terrainLayer = 1u;
constexpr LayerMask staticLayer = 2u;
constexpr LayerMask allLayers = ~LayerMask{0};

struct Aabb {
    fuhgl::math::Vec3 minimum, maximum;
    bool valid() const noexcept;
};

struct StaticBox {
    Aabb bounds;
    LayerMask layer = staticLayer;
};

struct TerrainSample {
    float height = 0.f;
    fuhgl::math::Vec3 normal{0.f, 1.f, 0.f};
    float waterDepth = 0.f;
};

struct RayHit {
    float fraction = 1.f; ///< segment parameter, 0 at origin, 1 at endpoint
    fuhgl::math::Vec3 position{}, normal{};
    LayerMask layer = 0;
};

/// Static CPU collision world. References the original GeneratedWorld heightmap
/// rather than copying/resampling it; the world must outlive this object and
/// remain immutable. Boxes are an initial static obstacle representation;
/// streamed triangle meshes and spatial acceleration are future extensions.
class CollisionWorld {
public:
    explicit CollisionWorld(const fuhglgraphics::procedural::GeneratedWorld& terrain) noexcept : terrain_(terrain) {}
    CollisionWorld(const fuhglgraphics::procedural::GeneratedWorld&&) = delete;
    bool sampleTerrain(float x, float z, TerrainSample& sample) const noexcept;
    /// Cell spacing in world units, or zero when no valid terrain exists.
    float terrainSpacing() const noexcept;
    bool addBox(const StaticBox& box);
    const std::vector<StaticBox>& boxes() const noexcept { return boxes_; }
    /// Closest segment hit, filtered by layers. Exact slab test for boxes;
    /// heightfield crossing is sampled then refined (suitable for short camera
    /// probes, not a continuous terrain mesh collider). Start inside => t=0.
    bool raycast(fuhgl::math::Vec3 start, fuhgl::math::Vec3 end, RayHit& hit,
                 LayerMask mask = allLayers) const noexcept;

private:
    const fuhglgraphics::procedural::GeneratedWorld& terrain_;
    std::vector<StaticBox> boxes_;
};

} // namespace fuhgame::physics

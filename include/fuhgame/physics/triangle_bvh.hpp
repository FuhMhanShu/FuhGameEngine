#pragma once

#include <fuhgame/physics/collision_types.hpp>
#include <cstddef>
#include <vector>

namespace fuhgame::physics {

struct CollisionTriangle {
    fuhgl::math::Vec3 a, b, c;
    LayerMask layer = staticLayer;
};

/// Immutable, balanced median-split BVH over world-space static triangles.
/// Build on a worker; queries allocate nothing. Degenerate triangles are skipped;
/// malformed finite/layer data rejects a build without replacing the old tree.
class TriangleBvh {
public:
    bool build(const std::vector<CollisionTriangle>& triangles);
    std::size_t triangleCount() const noexcept { return primitives_.size(); }
    std::size_t nodeCount() const noexcept { return nodes_.size(); }
    /// Copy the validated, nondegenerate world-space triangles for a second
    /// collision backend. Call on chunk activation, not on every query.
    std::vector<CollisionTriangle> triangles() const;
    /// Two-sided segment intersection with a normal facing against the ray.
    /// minAbsNormalY filters for floor/ceiling surfaces. Optional diagnostic
    /// counts exact triangle tests, never AABB rejection tests.
    bool raycast(fuhgl::math::Vec3 start, fuhgl::math::Vec3 end, RayHit& hit,
                 LayerMask mask = allLayers, float minAbsNormalY = 0.f,
                 std::size_t* triangleTests = nullptr) const noexcept;
    bool overlaps(const Aabb& box, LayerMask mask = allLayers) const noexcept;
    /// As overlap, but ignores walkable support planes at/below the feet.
    bool blocksBody(const Aabb& box, float minNormalY, LayerMask mask) const noexcept;

private:
    struct Primitive {
        CollisionTriangle triangle;
        Aabb bounds;
        fuhgl::math::Vec3 normal, center;
        std::size_t ordinal;
    };
    struct Node {
        Aabb bounds;
        std::size_t begin = 0, count = 0, left = 0, right = 0;
        LayerMask layers = 0;
    };
    std::size_t split(std::size_t begin, std::size_t end);
    void visitRay(std::size_t node, fuhgl::math::Vec3 start, fuhgl::math::Vec3 direction,
                  LayerMask mask, float minY, bool& found, RayHit& hit, std::size_t* tests) const noexcept;
    bool visitBox(std::size_t node, const Aabb& box, LayerMask mask, bool support, float minY) const noexcept;
    std::vector<Primitive> primitives_;
    std::vector<Node> nodes_;
};

} // namespace fuhgame::physics

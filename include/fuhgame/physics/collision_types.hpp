#pragma once

#include <fuhgl/math.hpp>
#include <cstdint>

namespace fuhgame::physics {

using LayerMask = std::uint32_t;
constexpr LayerMask terrainLayer = 1u;
constexpr LayerMask staticLayer = 2u;
/// Boxes that follow dynamic bodies (moved by DynamicBodies every tick).
constexpr LayerMask dynamicLayer = 4u;
/// Native kinematic player capsule (not mirrored from CollisionWorld).
constexpr LayerMask characterLayer = 8u;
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

} // namespace fuhgame::physics

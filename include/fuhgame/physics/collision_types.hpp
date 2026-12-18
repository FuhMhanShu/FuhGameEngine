#pragma once

#include <fuhgl/math.hpp>
#include <cstdint>
#include <optional>
#include <cmath>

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

/// Optional explicit coefficients for a fixed contact surface. Missing values
/// retain legacy backend defaults (including terrain and generated colliders).
struct SurfaceMaterial {
    float friction = .5f;
    float restitution = 1.f;
    bool valid() const noexcept {
        return std::isfinite(friction) && std::isfinite(restitution) &&
            friction >= 0.f && friction <= 1.f && restitution >= 0.f && restitution <= 1.f;
    }
    friend bool operator==(const SurfaceMaterial& a, const SurfaceMaterial& b) noexcept {
        return a.friction == b.friction && a.restitution == b.restitution;
    }
    friend bool operator!=(const SurfaceMaterial& a, const SurfaceMaterial& b) noexcept { return !(a==b); }
};
/// Exact box with a rotation (centre, half extents, orientation).
struct OrientedBox {
    fuhgl::math::Vec3 center{}, halfExtents{};
    fuhgl::math::Quat orientation{};
    bool valid() const noexcept;
    /// Smallest axis-aligned box that encloses the rotated box.
    Aabb enclosing() const noexcept;
    friend bool operator==(const OrientedBox& a, const OrientedBox& b) noexcept {
        return a.center == b.center && a.halfExtents == b.halfExtents && a.orientation.x == b.orientation.x &&
            a.orientation.y == b.orientation.y && a.orientation.z == b.orientation.z && a.orientation.w == b.orientation.w;
    }
};

struct StaticBox {
    /// Axis-aligned bounds used by CPU queries (character, rays, lightweight
    /// solver). With `oriented` this is its conservative enclosing box.
    Aabb bounds;
    LayerMask layer = staticLayer;
    std::optional<SurfaceMaterial> material = std::nullopt;
    /// Optional exact rotated box (e.g. an editor-rotated anchor). The native
    /// solver mirror uses it; `bounds` must enclose it (see orientedStaticBox).
    std::optional<OrientedBox> oriented = std::nullopt;
};

/// A static box whose CPU bounds enclose `box`; plain AABB for no rotation.
StaticBox orientedStaticBox(const OrientedBox& box, LayerMask layer = staticLayer);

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

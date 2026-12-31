#pragma once

#include <fuhgame/runtime/effect_pool.hpp>
#include <fuhgl/render/material.hpp>

#include <deque>

namespace fuhglgraphics::scene { struct FrameData; }

namespace fuhgame::runtime {

namespace detail {
/// GL-free conversion to the existing opaque material preset. Kept separate
/// from the context-owned adapter so selection and bounds can be unit tested.
struct EffectMeshMaterialFactors {
    fuhgl::math::Vec3 albedo;
    fuhgl::math::Vec3 emissive;
    float metallic = 0.f;
    float roughness = .5f;
};
EffectMeshMaterialFactors effectMeshMaterialFactors(const project::ImportedEffectMesh& mesh,
    std::size_t primitiveIndex, fuhgl::math::Vec3 tint, float intensity);
/// Validated opaque base-color image index, or -1 for a factor-only fallback.
int effectMeshBaseColorImage(const project::ImportedEffectMesh& mesh, std::size_t primitiveIndex);
/// Validated opaque unit-scale normal image index, or -1 without normal mapping.
int effectMeshNormalImage(const project::ImportedEffectMesh& mesh, std::size_t primitiveIndex);
} // namespace detail

/// Context-owned upload/draw-item adapter for existing static opaque meshes.
/// Opaque imported factors and optional base-color/normal textures use existing presets.
/// No shader, render pass, scene nodes or collision objects are created here.
/// Call once before rendering a frame; appended pointers expire at the next
/// append/clear. Destroy or clear before destroying the owning GL context.
class EffectMeshDraws {
public:
    static constexpr std::size_t maxAssets = 16;
    static constexpr std::size_t maxPrimitives = 128;
    static constexpr std::size_t maxGeometryBytes = 8 * 1024 * 1024;
    static constexpr std::size_t maxDrawItems = 128;
    static constexpr std::size_t maxMaterialTextures = 32;
    static constexpr std::size_t maxMaterialTextureBytes = 8 * 1024 * 1024;

    /// nullptr disables the visual adapter and releases its resources.
    /// Returns the number of appended primitive draw items.
    std::size_t append(const EffectPool* pool, std::vector<fuhgl::render::DrawItem>& draws);
    /// Deferred variant: append after scene batching, keeping every parallel
    /// per-item metadata array aligned. Effects are visual-only and cast no
    /// shadow; they have no persistent mover identity, skin or terrain tint.
    std::size_t append(const EffectPool* pool, fuhglgraphics::scene::FrameData& frame);
    void clear() noexcept;
    std::size_t assetCount() const noexcept { return resources_.size(); }
    std::size_t geometryBytes() const noexcept;
    std::size_t primitiveCount() const noexcept;
    std::size_t materialTextureCount() const noexcept;
    std::size_t materialTextureBytes() const noexcept;

private:
    using Lease = std::shared_ptr<const project::ImportedEffectAsset>;
    struct Resource {
        Lease asset;
        std::vector<fuhgl::render::Mesh> meshes;
        // Indexed by packed image; null entries retain a factor-only fallback.
        std::vector<std::unique_ptr<fuhgl::Texture>> materialTextures;
        // Per-primitive normal eligibility includes a bounded UV check.
        std::vector<int> normalImages;
        std::size_t textureBytes = 0;
    };
    std::vector<Resource> resources_;
    // deque keeps pointers stable as materials are appended for this frame.
    std::deque<fuhgl::render::Material> materials_;
};

} // namespace fuhgame::runtime

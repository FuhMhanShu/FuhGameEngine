#pragma once

#include <fuhgame/runtime/effect_render_bridge.hpp>
#include <fuhgl/gl/texture.hpp>

namespace fuhgame::runtime {

/// Forward presentation adapter for a single EffectPool. Construct and use
/// on the render thread with a current context, and detach/clear before the
/// context is destroyed. Headless pools do not install this sink.
/// Active particle windows own at most one Graphics ParticleSystem each;
/// stop/loop/restart detach it immediately; the idle system retains its GL
/// programs and buffers until reuse or clear(). All active AND idle systems
/// share the same fixed budget. Reset before reuse clears stale particles.
/// The budget limits both GPU memory and CPU fallback costs. Excess layers
/// wait for a free slot; the logical effect and its light remain unaffected.
class EffectParticleRenderer final : public EffectEventSink {
public:
    static constexpr std::size_t maxSystems = 64;
    static constexpr int particlesPerSystem = 4096;
    static constexpr std::size_t maxSpriteTextures = 16;
    static constexpr std::size_t maxSpriteBytes = 32 * 1024 * 1024;

    EffectParticleRenderer() = default;
    EffectParticleRenderer(const EffectParticleRenderer&) = delete;
    EffectParticleRenderer& operator=(const EffectParticleRenderer&) = delete;

    /// Reserve idle GPU resources while the loading screen is visible. No effects are
    /// started or emitted. A smaller/unsupported pool still works through lazy allocation.
    std::size_t warmUp(std::size_t requested) noexcept;

    void onEffectLayer(EffectTransition transition, const EffectLayerView& view) noexcept override;
    void onEffectAdvance(const EffectPool& pool, double seconds) noexcept override;

    /// The bands of this frame, moving ones included.
    std::vector<EffectRibbonPath> ribbonPaths(const EffectPool& pool) const { return gatherEffectRibbons(pool, &trails_); }
    /// Before another pool takes over, e.g. in the next level.
    void forgetTrails() noexcept { trails_.clear(); }
    /// How much to draw from the next tick on. Fewer births apply at once;
    /// layers beyond `systems` stop being drawn, the farthest first, and come
    /// back when there is room. Never touches the pool.
    void setBudget(const EffectBudget& budget) noexcept { budget_ = budget; }
    const EffectBudget& budget() const noexcept { return budget_; }
    /// True when this context moves particles on the graphics card.
    static bool computed() noexcept;
    /// Light on the small clouds (emitter `volume`) of the next pictures: direction toward it, its colour, light from all sides.
    /// `glow` scales their fire (emitter `heat`).
    void setLight(const fuhgl::math::Vec3& toLight, const fuhgl::math::Vec3& color, const fuhgl::math::Vec3& ambient, float glow = 1.f) {
        for (auto& resource : resources_) if (resource.system) resource.system->setCloudLight(toLight, color, ambient, glow);
    }
    /// What to draw now, far systems first when any blends with alpha. For a renderer with its own particle
    /// pass (FrameData::particleSystems of the deferred renderer); valid until the pool changes.
    std::vector<const fuhglgraphics::particles::ParticleSystem*> systems(const fuhgl::Camera& camera) const;
    /// Borrow the active ribbon's texture and path. Valid until the next pool
    /// mutation or clear(), and only while path is alive. No upload during draws.
    fuhglgraphics::render::RibbonDraw ribbonDraw(const EffectRibbonPath& path) const noexcept;
    /// Enable decal resource acquisition before starting/attaching the pool.
    /// Forward-only callers leave this off. Disabling releases every decal lease;
    /// enabling does not retry windows that have already started.
    void setDecalPresentationEnabled(bool enabled) noexcept;
    /// Draw the particle flame of fire layers (default). Off when the renderer
    /// draws them as volumes; turning it off removes those burning now.
    void setFireStandIn(bool enabled) noexcept;
    /// Frame-local G8 descriptors with a valid borrowed texture only. Missing,
    /// failed or over-budget textures never produce an untextured stain.
    /// Valid until the next pool mutation, disable or clear().
    std::vector<fuhglgraphics::render::Decal> decalDraws(const EffectPool& pool) const;
    /// Draw into the caller's existing opaque color/depth target before HUD.
    std::size_t draw(const fuhgl::Camera& camera, float aspect, const EffectPool* pool = nullptr) const;
    /// Active, drawable systems only (idle systems never draw or advance).
    std::size_t readyCount() const noexcept;
    /// Total allocated systems, including idle resources (at most maxSystems).
    std::size_t allocatedCount() const noexcept;
    std::size_t idleCount() const noexcept;
    /// Successful new allocations and resets since construction or clear().
    std::size_t createdCount() const noexcept { return createdCount_; }
    std::size_t reusedCount() const noexcept { return reusedCount_; }
    /// Number of layers waiting for a slot at the last simulation update.
    std::size_t pendingCount() const noexcept { return pendingCount_; }
    std::size_t failedCount() const noexcept;
    /// Actual resident RGBA8 uploads (no mipmaps), shared by active layers.
    std::size_t spriteTextureCount() const noexcept;
    std::size_t spriteTextureBytes() const noexcept;
    /// Release all context-owned resources and reset diagnostics. Call with
    /// the owning context current, after stopping/detaching the logical pool.
    void clear() noexcept;

private:
    struct SpriteTexture {
        std::shared_ptr<const project::ImportedEffectAsset> asset;
        fuhgl::Texture texture;
        std::size_t bytes = 0;
    };
    using SpriteLease = std::shared_ptr<const SpriteTexture>;
    /// One attempt per active layer window; no per-tick file read or upload retry.
    SpriteLease acquireSprite(const std::shared_ptr<const project::ImportedEffectAsset>& asset);
    // Weak entries allow immediate release after the last active system detaches.
    std::array<std::weak_ptr<const SpriteTexture>, maxSpriteTextures> sprites_{};
    struct Resource {
        EffectHandle instance;
        std::size_t layerIndex = 0;
        // Declared before the borrowing system so destruction happens in reverse order.
        SpriteLease sprite;
        std::unique_ptr<fuhglgraphics::particles::ParticleSystem> system;
        // A failed allocation/shader is not attempted again every tick.
        bool failed = false;
        bool standIn = false; ///< the flame of a fire layer
    };
    std::array<Resource, maxSystems> resources_{};
    // One slot per potentially visible textured ribbon. A failed acquisition
    // remains untextured for the current window; Stop releases the slot.
    struct RibbonResource {
        EffectHandle instance;
        std::size_t layerIndex = 0;
        SpriteLease sprite;
    };
    std::array<RibbonResource, fuhglgraphics::render::maxFrameRibbons> ribbonResources_{};
    // Separate bounded window identities, sharing the same weak sprite cache.
    struct DecalResource {
        EffectHandle instance;
        std::size_t layerIndex = 0;
        SpriteLease sprite;
    };
    std::array<DecalResource, fuhglgraphics::render::kMaxDecals> decalResources_{};
    bool decalPresentationEnabled_ = false;
    bool fireStandIn_ = true;
    // Lazy, context-owned static ribbon resource; never retained after clear().
    mutable std::unique_ptr<fuhglgraphics::render::RibbonRenderer> ribbons_;
    mutable bool ribbonCreateFailed_ = false;
    void release(Resource& resource) noexcept;
    EffectBudget budget_{};
    EffectTrails trails_;
    std::size_t pendingCount_ = 0;
    std::size_t createdCount_ = 0;
    std::size_t reusedCount_ = 0;
};

} // namespace fuhgame::runtime

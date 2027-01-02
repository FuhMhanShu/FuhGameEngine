#pragma once

#include <fuhgame/project/effect_assets.hpp>

#include <array>
#include <bitset>
#include <cstdint>
#include <map>
#include <memory>
#include <string_view>
#include <vector>

namespace fuhgame::runtime {

/// A handle identifies one run in this pool, not an asset. Generation zero is
/// invalid; reusing a slot never makes a stale handle valid again.
struct EffectHandle {
    std::size_t slot = 0;
    std::uint64_t generation = 0;
    explicit operator bool() const noexcept { return generation != 0; }
    bool operator==(const EffectHandle& other) const noexcept {
        return slot == other.slot && generation == other.generation;
    }
    bool operator!=(const EffectHandle& other) const noexcept { return !(*this == other); }
};

struct EffectPosition {
    float x = 0.f, y = 0.f, z = 0.f; ///< World-space origin, in engine units.
};

/// References are borrowed only during an event or active-layer visit.
struct EffectLayerView {
    EffectHandle instance;
    std::size_t layerIndex = 0;
    const project::EffectLayer* layer = nullptr;
    EffectPosition position;
    double elapsed = 0.0; ///< Time in the current cycle.
    const project::ImportedEffectAsset* importedAsset = nullptr; ///< Borrowed, only when loaded with the imported catalog.
    /// Previous time in this cycle for the current onEffectAdvance callback.
    /// At wrap/reset it is zero; outside the callback no interval is pending.
    double previousElapsed = 0.0;
    /// A mesh adapter may retain this aliasing lease, never the borrowed layer.
    std::shared_ptr<const project::ImportedEffectAsset> meshAssetLease{};
    /// Particle, ribbon and decal adapters may retain the immutable, validated texture snapshot.
    std::shared_ptr<const project::ImportedEffectAsset> spriteAssetLease{};
    double duration = 0.0; ///< Length of a cycle.
    bool looping = false;
};

enum class EffectTransition { Start, Stop };

class EffectPool;

/// Renderer/audio adapter interface. Event implementations must not throw,
/// mutate/reenter the pool or retain borrowed layer pointers. The sink must
/// outlive the pool (or detach when no effects are active).
class EffectEventSink {
public:
    virtual ~EffectEventSink() = default;
    virtual void onEffectLayer(EffectTransition transition, const EffectLayerView& view) noexcept = 0;
    /// Optional fixed-tick presentation update after all transitions. The pool
    /// is read-only and borrowed; no calls that mutate it are allowed.
    virtual void onEffectAdvance(const EffectPool&, double) noexcept {}
};

struct EffectAdvanceStats {
    /// Large loop advances coalesce missed cycles to bound event work. One is
    /// added for every instance whose intermediate cycles were skipped.
    std::size_t coalescedInstances = 0;
};

/// One-thread, GL-free fixed-capacity instance pool. Recipes are validated,
/// compiled into sorted time boundaries and shared by instances. Registration
/// may allocate; ordinary spawn, stop, move and advance do not. This pools
/// logical instances, not GPU buffers or audio voices.
class EffectPool {
public:
    static constexpr std::size_t maxInstances = 128;
    static constexpr unsigned maxCyclesPerAdvance = 8;
    explicit EffectPool(std::size_t capacity = maxInstances) noexcept;
    ~EffectPool();
    EffectPool(const EffectPool&) = delete;
    EffectPool& operator=(const EffectPool&) = delete;

    /// Install a new immutable recipe snapshot; running instances retain the
    /// old snapshot when an asset is replaced. Invalid IDs/recipes are rejected.
    bool registerRecipe(const std::string& id, const project::EffectDefinition& effect, std::string& error);
    /// Optional assets must come from the validated read-only project loader;
    /// the recipe shares their immutable lifetime rather than copying bytes.
    /// `complete` false: layers may name assets that are not there; they show nothing.
    bool registerRecipe(const std::string& id, const project::EffectDefinition& effect, std::string& error,
                        std::shared_ptr<const project::ImportedEffectAssets> importedAssets, bool complete = true);
    /// Atomically replace the catalog with registered .vfx.json manifest assets.
    /// Requires an empty instance pool. Failure keeps the old catalog.
    /// Pictures and models come straight from the project files; one that cannot
    /// be used is named in `notes()` and left out. `assets` false: recipes only.
    bool loadCatalog(const std::filesystem::path& root, const project::Manifest& manifest, std::string& error,
                     bool assets = true);
    /// What the last loadCatalog had to leave out.
    const std::vector<std::string>& notes() const noexcept { return notes_; }
    /// Opt-in to existing Graphics cache data. Both APIs read only; missing
    /// or stale imported assets fail atomically. No GPU/audio upload occurs.
    bool loadImportedCatalog(const std::filesystem::path& root, const project::Manifest& manifest,
                             std::string& error);
    bool loadImportedCatalog(const std::filesystem::path& root, const project::Manifest& manifest,
                             const fuhglgraphics::assets::AssetDatabase& database, std::string& error);
    std::size_t recipeCount() const noexcept { return recipes_.size(); }
    bool has(std::string_view id) const { return recipes_.find(id) != recipes_.end(); }
    /// Change sinks only while no instance is active. nullptr means headless.
    bool setSink(EffectEventSink* sink) noexcept;

    /// A valid spawn starts zero-time layers immediately. On failure (including
    /// capacity exhaustion), output is unchanged and no layer event is emitted.
    bool start(std::string_view id, EffectPosition position, EffectHandle& output, std::string& error);
    bool stop(EffectHandle handle) noexcept;
    /// Stop every active instance of the given asset ID. Returns the number stopped.
    std::size_t stopByAsset(std::string_view assetId) noexcept;
    bool move(EffectHandle handle, EffectPosition position) noexcept;
    /// Explicit teardown for level change or preview reset. Emits one Stop for
    /// every active layer, keeps recipe cache and handle generations.
    void clear() noexcept;
    void clearRecipes() noexcept;

    /// Process all crossed time boundaries, even short windows between ticks.
    /// Stable order within an instance: increasing time, Stop before Start at
    /// equal time, then authored layer order. Across instances: slot order.
    /// Excessively large looping deltas resynchronize to the final active
    /// windows without replaying unbounded missed cycles.
    bool advance(double seconds, EffectAdvanceStats* stats = nullptr) noexcept;

    std::size_t activeCount() const noexcept { return activeCount_; }
    std::size_t capacity() const noexcept { return capacity_; }
    bool active(EffectHandle handle) const noexcept;
    bool elapsed(EffectHandle handle, double& output) const noexcept;

    /// Visit current active layers without allocating a temporary result vector.
    /// Visitor must not mutate the pool; pointers are valid only in the call.
    template<class Visitor>
    void forEachActiveLayer(Visitor&& visitor) const {
        for (std::size_t slotIndex = 0; slotIndex < capacity_; ++slotIndex) {
            const auto& slot = slots_[slotIndex];
            if (!slot.recipe) continue;
            for (std::size_t index = 0; index < slot.recipe->effect.layers.size(); ++index) {
                if (slot.activeLayers.test(index)) visitor(view(slotIndex, index));
            }
        }
    }

private:
    struct Boundary {
        double seconds;
        std::size_t layerIndex;
        EffectTransition transition;
    };
    struct Recipe {
        project::EffectDefinition effect;
        std::vector<Boundary> boundaries;
        std::shared_ptr<const project::ImportedEffectAssets> importedAssets;
        explicit Recipe(const project::EffectDefinition& effect);
    };
    using Catalog = std::map<std::string, std::shared_ptr<const Recipe>, std::less<>>;
    bool installImportedCatalog(project::ImportedEffectCatalog&& catalog, std::string& error);
    struct Slot {
        std::shared_ptr<const Recipe> recipe;
        EffectPosition position;
        std::bitset<project::EffectDefinition::maxLayers> activeLayers;
        std::uint64_t generation = 0;
        double elapsed = 0.0;
        double previousElapsed = 0.0;
    };

    EffectLayerView view(std::size_t slotIndex, std::size_t layerIndex) const noexcept;
    void transition(std::size_t slotIndex, std::size_t layerIndex, EffectTransition event) noexcept;
    void applyAtZero(std::size_t slotIndex) noexcept;
    void processUntil(std::size_t slotIndex, double end) noexcept;
    void stopLayers(std::size_t slotIndex) noexcept;
    void retire(std::size_t slotIndex) noexcept;

    std::array<Slot, maxInstances> slots_{};
    Catalog recipes_;
    std::vector<std::string> notes_;
    std::size_t capacity_;
    std::size_t activeCount_ = 0;
    EffectEventSink* sink_ = nullptr;
};

} // namespace fuhgame::runtime

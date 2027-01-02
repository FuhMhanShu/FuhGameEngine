#include <fuhgame/runtime/effect_pool.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace fuhgame::runtime {
namespace {
bool fail(std::string& error, const std::string& message) {
    error = message;
    return false;
}

bool validRecipeId(std::string_view id) {
    if (id.empty() || id.size() > 128 || id == "." || id == "..") return false;
    return std::all_of(id.begin(), id.end(), [](char character) {
        return (character >= 'a' && character <= 'z') || (character >= '0' && character <= '9') ||
               character == '-' || character == '_' || character == '.';
    });
}

bool validPosition(EffectPosition position) noexcept {
    return std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z);
}
} // namespace

EffectPool::Recipe::Recipe(const project::EffectDefinition& source) : effect(source) {
    boundaries.reserve(effect.layers.size() * 2);
    for (std::size_t index = 0; index < effect.layers.size(); ++index) {
        const auto& layer = effect.layers[index];
        boundaries.push_back({layer.start, index, EffectTransition::Start});
        boundaries.push_back({layer.end, index, EffectTransition::Stop});
    }
    std::sort(boundaries.begin(), boundaries.end(), [](const Boundary& first, const Boundary& second) {
        if (first.seconds != second.seconds) return first.seconds < second.seconds;
        if (first.transition != second.transition) return first.transition == EffectTransition::Stop;
        return first.layerIndex < second.layerIndex;
    });
}

EffectPool::EffectPool(std::size_t capacity) noexcept : capacity_(std::min(capacity, maxInstances)) {}
EffectPool::~EffectPool() { clear(); }

bool EffectPool::registerRecipe(const std::string& id, const project::EffectDefinition& effect, std::string& error) {
    return registerRecipe(id, effect, error, {});
}

bool EffectPool::registerRecipe(const std::string& id, const project::EffectDefinition& effect, std::string& error,
                                std::shared_ptr<const project::ImportedEffectAssets> importedAssets, bool complete) {
    if (!validRecipeId(id)) return fail(error, "Invalid effect recipe ID: " + id);
    if (!project::validateEffectDefinition(effect, error)) return false;
    if (importedAssets && complete) {
        for (const auto& layer : effect.layers)
            if (!layer.assetId.empty() && importedAssets->count(layer.assetId) == 0)
                return fail(error, "Missing imported effect asset: " + layer.assetId);
    }
    auto recipe = std::make_shared<Recipe>(effect);
    recipe->importedAssets = std::move(importedAssets);
    recipes_.insert_or_assign(id, std::move(recipe));
    error.clear();
    return true;
}

bool EffectPool::loadCatalog(const std::filesystem::path& root, const project::Manifest& manifest, std::string& error, bool assets) {
    if (activeCount_ != 0) return fail(error, "Cannot replace effect catalog while instances are running");
    project::ImportedEffectCatalog catalog;
    std::vector<std::string> notes;
    if (assets) {
        if (!project::loadSourceEffectCatalog(root, manifest, catalog, notes, error)) return false;
    } else {
        if (!project::validateManifest(manifest, error)) return false;
        for (const auto& asset : manifest.assets) {
            project::EffectDefinition effect;
            if (!project::isEffectPath(asset.path)) continue;
            if (!project::loadEffectDefinition(root, manifest, asset.id, effect, error)) return false;
            catalog.recipes.emplace(asset.id, std::move(effect));
        }
    }
    if (!installImportedCatalog(std::move(catalog), error)) return false;
    notes_ = std::move(notes);
    return true;
}

bool EffectPool::installImportedCatalog(project::ImportedEffectCatalog&& imported, std::string& error) {
    // All recipes share one immutable snapshot; the original database can
    // close immediately. A failure before swap leaves the old catalog intact.
    auto shared = std::make_shared<const project::ImportedEffectAssets>(std::move(imported.assets));
    Catalog candidate;
    for (auto& entry : imported.recipes) {
        auto recipe = std::make_shared<Recipe>(entry.second);
        recipe->importedAssets = shared;
        candidate.emplace(entry.first, std::move(recipe));
    }
    recipes_.swap(candidate);
    error.clear();
    return true;
}

bool EffectPool::loadImportedCatalog(const std::filesystem::path& root, const project::Manifest& manifest,
                                     std::string& error) {
    if (activeCount_ != 0) return fail(error, "Cannot replace effect catalog while instances are running");
    project::ImportedEffectCatalog candidate;
    return project::loadImportedEffectCatalog(root, manifest, candidate, error) &&
           installImportedCatalog(std::move(candidate), error);
}

bool EffectPool::loadImportedCatalog(const std::filesystem::path& root, const project::Manifest& manifest,
                                     const fuhglgraphics::assets::AssetDatabase& database, std::string& error) {
    if (activeCount_ != 0) return fail(error, "Cannot replace effect catalog while instances are running");
    project::ImportedEffectCatalog candidate;
    return project::loadImportedEffectCatalog(root, manifest, database, candidate, error) &&
           installImportedCatalog(std::move(candidate), error);
}

bool EffectPool::setSink(EffectEventSink* sink) noexcept {
    if (activeCount_ != 0) return false;
    sink_ = sink;
    return true;
}

bool EffectPool::start(std::string_view id, EffectPosition position, EffectHandle& output, std::string& error) {
    if (!validPosition(position)) return fail(error, "Effect position must be finite");
    const auto recipe = recipes_.find(id);
    if (recipe == recipes_.end()) return fail(error, "Unknown effect recipe: " + std::string(id));
    for (std::size_t index = 0; index < capacity_; ++index) {
        auto& slot = slots_[index];
        // Never wrap a generation: an exhausted slot is permanently retired.
        if (slot.recipe || slot.generation == std::numeric_limits<std::uint64_t>::max()) continue;
        ++slot.generation;
        slot.recipe = recipe->second;
        slot.position = position;
        slot.elapsed = 0.0;
        slot.activeLayers.reset();
        ++activeCount_;
        output = {index, slot.generation};
        applyAtZero(index);
        error.clear();
        return true;
    }
    return fail(error, "Effect instance budget exhausted");
}

bool EffectPool::active(EffectHandle handle) const noexcept {
    return handle.generation != 0 && handle.slot < capacity_ &&
           slots_[handle.slot].recipe && slots_[handle.slot].generation == handle.generation;
}

bool EffectPool::elapsed(EffectHandle handle, double& output) const noexcept {
    if (!active(handle)) return false;
    output = slots_[handle.slot].elapsed;
    return true;
}

bool EffectPool::move(EffectHandle handle, EffectPosition position) noexcept {
    if (!active(handle) || !validPosition(position)) return false;
    slots_[handle.slot].position = position;
    return true;
}

bool EffectPool::stop(EffectHandle handle) noexcept {
    if (!active(handle)) return false;
    stopLayers(handle.slot);
    retire(handle.slot);
    return true;
}

std::size_t EffectPool::stopByAsset(std::string_view assetId) noexcept {
    const auto recipe = recipes_.find(assetId);
    if (recipe == recipes_.end()) return 0;
    std::size_t stopped = 0;
    for (std::size_t index = 0; index < capacity_; ++index) {
        if (slots_[index].recipe == recipe->second) {
            stopLayers(index);
            retire(index);
            ++stopped;
        }
    }
    return stopped;
}

void EffectPool::clear() noexcept {
    for (std::size_t index = 0; index < capacity_; ++index)
        if (slots_[index].recipe) {
            stopLayers(index);
            retire(index);
        }
}

void EffectPool::clearRecipes() noexcept {
    clear();
    recipes_.clear();
}

EffectLayerView EffectPool::view(std::size_t slotIndex, std::size_t layerIndex) const noexcept {
    const auto& slot = slots_[slotIndex];
    const auto& layer = slot.recipe->effect.layers[layerIndex];
    const project::ImportedEffectAsset* imported = nullptr;
    if (!layer.assetId.empty() && slot.recipe->importedAssets) {
        const auto found = slot.recipe->importedAssets->find(layer.assetId);
        if (found != slot.recipe->importedAssets->end()) imported = &found->second;
    }
    std::shared_ptr<const project::ImportedEffectAsset> meshLease;
    if (imported && layer.kind == project::EffectLayerKind::Mesh && imported->mesh)
        meshLease = {slot.recipe->importedAssets, imported};
    std::shared_ptr<const project::ImportedEffectAsset> spriteLease;
    if (imported && (layer.kind == project::EffectLayerKind::Particles ||
                     layer.kind == project::EffectLayerKind::Trail ||
                     layer.kind == project::EffectLayerKind::Decal) && imported->texture)
        spriteLease = {slot.recipe->importedAssets, imported};
    return {{slotIndex, slot.generation}, layerIndex, &layer, slot.position, slot.elapsed,
            imported, slot.previousElapsed, std::move(meshLease), std::move(spriteLease),
            slot.recipe->effect.duration, slot.recipe->effect.loop};
}

void EffectPool::transition(std::size_t slotIndex, std::size_t layerIndex, EffectTransition event) noexcept {
    auto& slot = slots_[slotIndex];
    const bool starting = event == EffectTransition::Start;
    if (slot.activeLayers.test(layerIndex) == starting) return;
    slot.activeLayers.set(layerIndex, starting);
    if (sink_) sink_->onEffectLayer(event, view(slotIndex, layerIndex));
}

void EffectPool::applyAtZero(std::size_t slotIndex) noexcept {
    auto& slot = slots_[slotIndex];
    slot.elapsed = 0.0;
    slot.previousElapsed = 0.0;
    for (const auto& boundary : slot.recipe->boundaries) {
        if (boundary.seconds != 0.0) break;
        transition(slotIndex, boundary.layerIndex, boundary.transition);
    }
}

void EffectPool::processUntil(std::size_t slotIndex, double end) noexcept {
    auto& slot = slots_[slotIndex];
    // Look up the previous time before dispatch (each event updates elapsed).
    const auto& boundaries = slot.recipe->boundaries;
    auto boundary = std::upper_bound(boundaries.begin(), boundaries.end(), slot.elapsed,
        [](double seconds, const Boundary& candidate) { return seconds < candidate.seconds; });
    while (boundary != boundaries.end() && boundary->seconds <= end) {
        slot.elapsed = boundary->seconds;
        transition(slotIndex, boundary->layerIndex, boundary->transition);
        ++boundary;
    }
    slot.elapsed = end;
}

void EffectPool::stopLayers(std::size_t slotIndex) noexcept {
    const auto& slot = slots_[slotIndex];
    for (std::size_t index = 0; index < slot.recipe->effect.layers.size(); ++index)
        transition(slotIndex, index, EffectTransition::Stop);
}

void EffectPool::retire(std::size_t slotIndex) noexcept {
    auto& slot = slots_[slotIndex];
    slot.activeLayers.reset();
    slot.recipe.reset();
    slot.elapsed = 0.0;
    slot.previousElapsed = 0.0;
    --activeCount_;
}

bool EffectPool::advance(double seconds, EffectAdvanceStats* stats) noexcept {
    if (!std::isfinite(seconds) || seconds < 0.0) return false;
    EffectAdvanceStats result;
    for (std::size_t index = 0; index < capacity_; ++index) {
        auto& slot = slots_[index];
        if (!slot.recipe) continue;
        slot.previousElapsed = slot.elapsed;
        const auto& effect = slot.recipe->effect;
        if (!effect.loop) {
            const double remaining = effect.duration - slot.elapsed;
            const double end = seconds >= remaining ? effect.duration : std::min(effect.duration, slot.elapsed + seconds);
            processUntil(index, end);
            if (end == effect.duration) {
                // All validated layer ends are <= duration.
                stopLayers(index);
                retire(index);
            }
            continue;
        }

        if (seconds > maxCyclesPerAdvance * effect.duration) {
            // For a large hitch or preview jump, close old layers once and
            // restart only those active at the final position. Reduce before
            // adding to avoid overflow with huge finite deltas.
            stopLayers(index);
            slot.elapsed = std::fmod(slot.elapsed + std::fmod(seconds, effect.duration), effect.duration);
            slot.previousElapsed = 0.0;
            for (std::size_t layerIndex = 0; layerIndex < effect.layers.size(); ++layerIndex) {
                const auto& layer = effect.layers[layerIndex];
                if (slot.elapsed >= layer.start && slot.elapsed < layer.end)
                    transition(index, layerIndex, EffectTransition::Start);
            }
            ++result.coalescedInstances;
            continue;
        }
        double remaining = seconds;
        while (remaining > 0.0) {
            const double toBoundary = effect.duration - slot.elapsed;
            const double next = std::min(effect.duration, slot.elapsed + remaining);
            if (remaining < toBoundary && next < effect.duration) {
                processUntil(index, next);
                break;
            }
            processUntil(index, effect.duration);
            remaining = std::max(0.0, remaining - toBoundary);
            applyAtZero(index);
        }
    }
    if (stats) *stats = result;
    if (sink_) sink_->onEffectAdvance(*this, seconds);
    // Views outside the one presentation callback must not replay old births.
    for (auto& slot : slots_) if (slot.recipe) slot.previousElapsed = slot.elapsed;
    return true;
}
} // namespace fuhgame::runtime

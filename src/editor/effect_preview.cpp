#include <fuhgame/editor/effect_preview.hpp>

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace fuhgame::editor {

bool EffectPreview::start(const project::EffectDefinition& definition, std::string& error) {
    return startSnapshot(definition, {}, error);
}

bool EffectPreview::startSnapshot(const project::EffectDefinition& definition, AssetSnapshot assets, std::string& error) {
    // Registration validates and compiles before retiring the old instance.
    // The single private key bounds the catalog even during repeated edits.
    if (!pool_.registerRecipe("preview", definition, error, assets, false)) return false;
    pool_.clear();
    handle_ = {};
    open_ = paused_ = false;
    seekRemaining_ = 0;
    seekTarget_ = 0.0;
    accumulator_ = 0.0;
    pool_.setSink(&sounds_);
    if (!pool_.start("preview", origin, handle_, error)) {
        pool_.clearRecipes();
        assets_.reset();
        return false;
    }
    definition_ = definition;
    assets_ = std::move(assets);
    flown_ = 0;
    circling_ = std::any_of(definition_.layers.begin(), definition_.layers.end(), [](const auto& layer) { return layer.ribbon && layer.ribbon->seconds > 0.0; });
    open_ = true;
    return true;
}

bool EffectPreview::refresh(const project::EffectDefinition& definition, std::string& error) {
    if (!open_ || definition_ == definition) return true;
    const bool wasPaused = paused_;
    if (!start(definition, error)) return false;
    paused_ = wasPaused;
    return true;
}

bool EffectPreview::startImported(const project::EffectDefinition& definition, const std::filesystem::path& root,
                                  const project::Manifest& manifest, std::string& error) {
    project::ImportedEffectAssets assets;
    if (!project::loadImportedEffectAssets(root, manifest, definition, assets, error)) return false;
    return startSnapshot(definition, std::make_shared<const project::ImportedEffectAssets>(std::move(assets)), error);
}

// A changed manifest path also invalidates reuse. Explicit Start always
// rereads the files; seeking and ordinary authoring retain the snapshot.
bool EffectPreview::reusable(const project::EffectDefinition& definition, const project::Manifest& manifest) const {
    const auto references = [](const project::EffectDefinition& recipe) {
        std::set<std::pair<std::string, project::EffectLayerKind>> result;
        for (const auto& layer : recipe.layers)
            if (!layer.assetId.empty()) result.emplace(layer.assetId, layer.kind);
        return result;
    };
    if (!assets_ || references(definition_) != references(definition)) return false;
    return std::all_of(assets_->begin(), assets_->end(), [&](const auto& entry) {
        const auto found = std::find_if(manifest.assets.begin(), manifest.assets.end(),
            [&](const auto& reference) { return reference.id == entry.first; });
        return found != manifest.assets.end() && found->path == entry.second.record.path;
    });
}

bool EffectPreview::refreshImported(const project::EffectDefinition& definition, const std::filesystem::path& root,
                                    const project::Manifest& manifest, std::string& error) {
    if (!open_) return true;
    if (!project::validateManifest(manifest, error) || !project::validateEffectDefinition(definition, error)) return false;
    const bool reuse = reusable(definition, manifest);
    if (reuse && definition_ == definition) return true;
    const bool wasPaused = paused_;
    if (!(reuse ? startSnapshot(definition, assets_, error) : startImported(definition, root, manifest, error)))
        return false;
    paused_ = wasPaused;
    return true;
}

bool EffectPreview::startSource(const project::EffectDefinition& definition, const std::filesystem::path& root,
                                const project::Manifest& manifest, std::string& error) {
    project::ImportedEffectAssets assets;
    std::vector<std::string> notes;
    if (!project::loadSourceEffectAssets(root, manifest, definition, assets, notes, error)) return false;
    notes_ = std::move(notes);
    if (!open_ || !paused_) sounds_.setMuted(false);
    prepareSounds(definition, root, manifest, true);
    return startSnapshot(definition, std::make_shared<const project::ImportedEffectAssets>(std::move(assets)), error);
}

bool EffectPreview::refreshSource(const project::EffectDefinition& definition, const std::filesystem::path& root,
                                  const project::Manifest& manifest, std::string& error) {
    if (!open_) return true;
    if (!project::validateManifest(manifest, error) || !project::validateEffectDefinition(definition, error)) return false;
    const bool reuse = reusable(definition, manifest);
    if (reuse && definition_ == definition) return true;
    const bool wasPaused = paused_;
    sounds_.setMuted(wasPaused);
    if (reuse) prepareSounds(definition, root, manifest, false);
    if (!(reuse ? startSnapshot(definition, assets_, error) : startSource(definition, root, manifest, error))) return false;
    paused_ = wasPaused;
    listen(0.0);
    return true;
}

void EffectPreview::prepareSounds(const project::EffectDefinition& definition, const std::filesystem::path& root,
                                  const project::Manifest& manifest, bool again) {
    std::set<std::string> wanted;
    for (const auto& layer : definition.layers) if (layer.kind == project::EffectLayerKind::Sound) wanted.insert(layer.assetId);
    std::vector<std::string> ids(wanted.begin(), wanted.end());
    if (!again && ids == heard_) return;
    sounds_.setAudio(nullptr);
    runtime::WorldAudioSetup setup;
    setup.sounds = heard_ = std::move(ids);
    std::string problem; // without an output the preview stays silent
    if (!audio_.build(root, manifest, {}, device_, problem, setup)) notes_.push_back(problem);
    for (const auto& note : audio_.notes()) notes_.push_back(note);
    sounds_.setFlat(true);
    sounds_.setAudio(&audio_);
}

void EffectPreview::listen(double seconds) noexcept {
    sounds_.setMuted(paused_ || seeking());
    if (audio_.engine()) audio_.engine()->update(float(seconds));
}

void EffectPreview::fixedTick() noexcept {
    if (circling_) {
        constexpr double radius = 0.7, turn = 2.0; // metres, seconds for one round
        const double angle = double(++flown_) * fixedStep / turn * 6.283185307179586;
        pool_.move(handle_, {float(origin.x + radius * std::sin(angle)), float(origin.y + 0.4 + 0.3 * std::sin(2.0 * angle)), float(origin.z + radius * std::cos(angle))});
    }
    pool_.advance(fixedStep);
}

void EffectPreview::stop() noexcept {
    pool_.clearRecipes(); // notify Stop before the host's context disappears
    sounds_.setAudio(nullptr);
    audio_.stop();
    heard_.clear();
    notes_.clear();
    assets_.reset();
    handle_ = {};
    accumulator_ = 0.0;
    seekRemaining_ = 0;
    seekTarget_ = 0.0;
    open_ = paused_ = false;
}

double EffectPreview::elapsed() const noexcept {
    double seconds = 0.0;
    if (pool_.elapsed(handle_, seconds)) return seconds;
    return open_ ? definition_.duration : 0.0;
}

bool EffectPreview::setPaused(bool paused) noexcept {
    if (!open_ || !active() || seeking()) return false;
    paused_ = paused;
    accumulator_ = 0.0;
    listen(0.0);
    return true;
}

bool EffectPreview::update(double seconds) noexcept {
    if (!std::isfinite(seconds) || seconds < 0.0) return false;
    listen(seconds);
    if (seeking()) { advanceSeek(maxSeekFrameTicks); return true; }
    if (!active() || paused_) return true;
    accumulator_ = std::min(accumulator_ + seconds, maxFrameTicks * fixedStep);
    while (active() && accumulator_ >= fixedStep) {
        accumulator_ -= fixedStep;
        fixedTick();
    }
    return true;
}

bool EffectPreview::step(unsigned ticks) noexcept {
    if (!paused_ || !active() || ticks == 0 || ticks > maxManualTicks) return false;
    if (seeking()) { advanceSeek(ticks); return true; }
    for (unsigned done = 0; done < ticks && active(); ++done) fixedTick();
    return true;
}

bool EffectPreview::seek(double seconds, std::string& error) {
    if (!open_ || !std::isfinite(seconds) || seconds < 0.0 || seconds > definition_.duration) {
        error = "Preview seek requires an open preview and seconds within its duration";
        return false;
    }
    // A looping effect's endpoint is exclusive. Never replay through a wrap
    // when scrubbing its first cycle. One-shot end includes its final stop;
    // allow one extra tick to account for accumulated floating-point rounding.
    const double duration = definition_.duration;
    const bool end = !definition_.loop && seconds == duration;
    unsigned ticks = unsigned(std::floor(seconds / fixedStep + 1e-9));
    if (end) ticks = unsigned(std::ceil(duration / fixedStep)) + 1;
    else if (definition_.loop)
        ticks = std::min(ticks, unsigned(std::max(0.0, std::ceil(duration / fixedStep - 1e-9) - 1)));
    sounds_.setMuted(true); // a scrubbed effect is looked at, not heard
    // Copy before restarting to avoid depending on an aliased member.
    const auto snapshot = definition_;
    if (!startSnapshot(snapshot, assets_, error)) return false;
    paused_ = true;
    seekTarget_ = seconds;
    seekRemaining_ = ticks;
    return true;
}

void EffectPreview::advanceSeek(unsigned budget) noexcept {
    const unsigned ticks = std::min(budget, seekRemaining_);
    for (unsigned tick = 0; tick < ticks && active(); ++tick) {
        fixedTick();
        --seekRemaining_;
    }
    if (!active()) seekRemaining_ = 0;
}

} // namespace fuhgame::editor

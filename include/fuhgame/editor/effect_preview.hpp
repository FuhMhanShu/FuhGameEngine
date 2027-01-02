#pragma once

#include <fuhgame/runtime/effect_sounds.hpp>

namespace fuhgame::editor {

/// Isolated, one-instance authoring preview using the Player's logical pool.
/// The host may attach its existing context-bound presentation sink. No
/// project files, physics, gameplay rules or level objects are touched.
class EffectPreview {
public:
    static constexpr double fixedStep = 1.0 / 60.0;
    static constexpr unsigned maxFrameTicks = 8;
    static constexpr unsigned maxManualTicks = 600;
    static constexpr unsigned maxSeekFrameTicks = 60; // at most one simulated second per rendered frame
    static constexpr runtime::EffectPosition origin{0.f, 0.55f, 0.f};

    /// Snapshot a validated draft and restart from zero. A bad recipe does
    /// not interrupt the last valid preview. A completed one-shot stays open
    /// on the preview stage until explicitly restarted or stopped.
    bool start(const project::EffectDefinition& definition, std::string& error);
    /// After a successful authoring edit, restart only if the recipe changed;
    /// preserve the pause state. No-op edits never reset the simulation.
    bool refresh(const project::EffectDefinition& definition, std::string& error);
    /// Explicit opt-in; snapshot only the draft's referenced cache assets.
    bool startImported(const project::EffectDefinition& definition, const std::filesystem::path& root,
                       const project::Manifest& manifest, std::string& error);
    /// Reuse immutable bytes for edits that leave referenced IDs/kinds/paths
    /// unchanged; changed references are resolved before starting a new run.
    bool refreshImported(const project::EffectDefinition& definition, const std::filesystem::path& root,
                         const project::Manifest& manifest, std::string& error);
    /// Like in a game: pictures, models and sounds straight from the project
    /// files, read again at every start. What cannot be used is in `notes()`.
    bool startSource(const project::EffectDefinition& definition, const std::filesystem::path& root,
                     const project::Manifest& manifest, std::string& error);
    /// Rereads files only when the recipe names other ones than before.
    bool refreshSource(const project::EffectDefinition& definition, const std::filesystem::path& root,
                       const project::Manifest& manifest, std::string& error);
    const std::vector<std::string>& notes() const noexcept { return notes_; }
    /// Sound of the preview: null = the real output. Before the first start; the device must outlive this.
    void setAudioDevice(audio::Device* device) noexcept { device_ = device; }
    const runtime::EffectSounds& sounds() const noexcept { return sounds_; }
    void stop() noexcept;
    bool setSink(runtime::EffectEventSink* sink) noexcept {
        if (!pool_.setSink(&sounds_)) return false;
        sounds_.setNext(sink);
        return true;
    }
    bool open() const noexcept { return open_; }
    bool active() const noexcept { return pool_.active(handle_); }
    bool paused() const noexcept { return paused_; }
    double elapsed() const noexcept;
    const runtime::EffectPool& pool() const noexcept { return pool_; }
    bool setPaused(bool paused) noexcept;
    /// Realtime fixed ticks (bounded catch-up) when playing.
    bool update(double seconds) noexcept;
    /// Deterministic manual advancement, only while paused.
    bool step(unsigned ticks) noexcept;
    /// Scrub an open snapshot by replaying from zero with the same fixed tick
    /// and presentation sink. The target is quantized down to a tick; the
    /// exact one-shot end is also reachable. Replay is paused and incremental.
    /// Invalid targets leave the current preview untouched.
    bool seek(double seconds, std::string& error);
    bool seeking() const noexcept { return seekRemaining_ != 0; }
    unsigned seekRemaining() const noexcept { return seekRemaining_; }
    double seekTarget() const noexcept { return seekTarget_; }

private:
    using AssetSnapshot = std::shared_ptr<const project::ImportedEffectAssets>;
    bool startSnapshot(const project::EffectDefinition& definition, AssetSnapshot assets, std::string& error);
    void advanceSeek(unsigned budget) noexcept;
    void fixedTick() noexcept; ///< one fixed step; a recipe with a moving band flies in a circle, standing still it would show nothing
    bool reusable(const project::EffectDefinition& definition, const project::Manifest& manifest) const;
    void prepareSounds(const project::EffectDefinition& definition, const std::filesystem::path& root,
                       const project::Manifest& manifest, bool again);
    void listen(double seconds) noexcept; ///< mute while paused or scrubbing, and keep the audio engine going
    audio::Device* device_ = nullptr;
    runtime::PlayAudio audio_;
    std::vector<std::string> heard_; ///< the sound assets audio_ was built for
    std::vector<std::string> notes_;
    runtime::EffectSounds sounds_; ///< outlives the pool that reports to it
    runtime::EffectPool pool_{1};
    runtime::EffectHandle handle_;
    project::EffectDefinition definition_;
    AssetSnapshot assets_;
    bool circling_ = false;
    unsigned flown_ = 0; ///< steps of the circle
    double accumulator_ = 0.0;
    unsigned seekRemaining_ = 0;
    double seekTarget_ = 0.0;
    bool open_ = false, paused_ = false;
};

} // namespace fuhgame::editor

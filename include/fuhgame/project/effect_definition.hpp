#pragma once

/// @file effect_definition.hpp
/// @brief Versioned visual/audio effect recipe, independent of graphics and gameplay.
/// Each layer occupies a half-open time window in seconds [start, end).
/// References are manifest asset IDs, never paths or executable code.

#include <fuhgame/project/manifest.hpp>

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace fuhgame::project {

/// Shake nudges the camera once at its start: intensity 0..1 is the strength, size the distance in metres
/// up to which it stays that strong.
/// Fire is a volumetric flame, size = its height in metres; Haze is shimmering hot air without a flame, size = its height.
enum class EffectLayerKind { Particles, Light, Mesh, Trail, Decal, Sound, Shake, Fire, Haze };

enum class EffectBlend { Additive, Alpha };

/// Optional particle-specific controls, in world units and seconds.
/// Defaults deliberately reproduce the original v1 emitter. Independent of
/// the graphics library so the same document can be used headless.
struct EffectEmitterParameters {
    std::array<double, 3> spawnBox{0, 0, 0};  ///< Half extents (zero means point).
    std::array<double, 3> direction{0, 1, 0}; ///< Nonzero emission axis.
    double rate = 80;                       ///< Particles/s before layer intensity.
    double speed = 2;                       ///< Initial velocity in units/s.
    double spread = 0.4;                    ///< Random velocity offset factor.
    double lifetime = 2;                    ///< Nominal lifetime in seconds.
    double grow = 0.25;                     ///< Billboard growth per second.
    double gravity = -0.5;                  ///< Vertical acceleration.
    std::array<double, 3> wind{0, 0, 0};    ///< Additional acceleration.
    double drag = 0.5;                      ///< Velocity damping (1/s).
    EffectBlend blend = EffectBlend::Additive;
    bool flame = false;                     ///< Animated flame rather than round sprite.
    double temperature = 0;                 ///< Kelvin; zero uses authored color.
    double streak = 0;                      ///< Velocity streak exposure in seconds.
    double volume = 0;                      ///< > 0: small lit clouds of this density instead of flat sprites.
    double heat = 0;                        ///< With volume: glows like fire at birth and cools to smoke.

    bool operator==(const EffectEmitterParameters& other) const noexcept {
        return spawnBox == other.spawnBox && direction == other.direction &&
               rate == other.rate && speed == other.speed && spread == other.spread &&
               lifetime == other.lifetime && grow == other.grow && gravity == other.gravity &&
               wind == other.wind && drag == other.drag && blend == other.blend &&
               flame == other.flame && temperature == other.temperature && streak == other.streak &&
               volume == other.volume && heat == other.heat;
    }
};

/// One normalized envelope key. Both coordinates are in [0,1].
struct EffectCurveKey {
    double progress = 0.0;
    double factor = 1.0;
    bool operator==(const EffectCurveKey& other) const noexcept {
        return progress == other.progress && factor == other.factor;
    }
};

/// RGB multipliers over one particle's age. White is neutral.
struct EffectColorCurveKey {
    double progress = 0.0;
    std::array<double, 3> factor{1.0, 1.0, 1.0};
    bool operator==(const EffectColorCurveKey& other) const noexcept {
        return progress == other.progress && factor == other.factor;
    }
};

/// One discrete birth request at a time relative to the particle layer start.
struct EffectSpawnBurst {
    double seconds = 0.0;
    int count = 1;
    bool operator==(const EffectSpawnBurst& other) const noexcept {
        return seconds == other.seconds && count == other.count;
    }
};

/// Camera-facing band. Either a static path in local world units (two points
/// form a beam) or, with `seconds`, the way a moving effect just took.
struct EffectRibbon {
    static constexpr std::size_t maxPoints = 128;
    std::vector<std::array<double, 3>> points;
    double width = 0.1; ///< Full width before the common size multiplier.
    EffectBlend blend = EffectBlend::Alpha;
    static constexpr double minSeconds = 0.05, maxSeconds = 5.0;
    double seconds = 0.0; ///< > 0: no points, the band follows the movement and is this long in time
    bool operator==(const EffectRibbon& other) const noexcept {
        return points == other.points && seconds == other.seconds && width == other.width && blend == other.blend;
    }
};

/// Only for sound layers. The layer's intensity is the loudness (1 = as
/// recorded), its size the distance in metres up to which it stays that loud.
struct EffectSound {
    static constexpr double minPitch = 0.5, maxPitch = 2.0;
    double pitch = 1.0; ///< Playback speed.
    bool loop = false;  ///< Repeat until the layer ends; seamless across a looping effect.
    bool operator==(const EffectSound& other) const noexcept { return pitch == other.pitch && loop == other.loop; }
};

/// Reference-free, visible starting path for explicit authoring actions.
inline EffectRibbon starterEffectRibbon() {
    return {{{-1.0, 0.5, 0.0}, {1.0, 0.5, 0.0}}, 0.2, EffectBlend::Alpha};
}

/// A single timed layer with common and kind-specific authoring properties.
struct EffectLayer {
    static constexpr std::size_t maxCurveKeys = 16;
    static constexpr std::size_t maxBursts = 16;
    static constexpr int maxBurstCount = 4096;
    std::string id;                         ///< Stable unique ID inside the recipe.
    EffectLayerKind kind = EffectLayerKind::Particles;
    double start = 0.0;                     ///< Seconds from the start of the effect.
    double end = 1.0;                       ///< Exclusive end, at most effect duration.
    std::string assetId;                    ///< Optional/required manifest asset by kind.
    double intensity = 1.0;                 ///< Non-negative multiplier, at most 100.
    double size = 1.0;                      ///< Positive visual scale, at most 1000.
    std::array<double, 4> color{1.0, 1.0, 1.0, 1.0}; ///< Linear RGB and alpha, 0..1.
    std::optional<EffectEmitterParameters> emitter{}; ///< Only for particle layers.

    /// Optional light intensity envelope; empty means constant strength.
    std::vector<EffectCurveKey> intensityCurve{};
    /// Optional particle birth-rate envelope; existing particles are unaffected.
    std::vector<EffectCurveKey> emissionCurve{};
    /// Optional billboard-size multiplier over each particle's normalized age.
    /// Empty means factor one; a zero factor hides a particle without killing it.
    std::vector<EffectCurveKey> sizeOverLife{};
    /// Optional multiplier on birth alpha over each particle's normalized age.
    /// Empty is neutral; zero hides the billboard without changing simulation.
    std::vector<EffectCurveKey> alphaOverLife{};
    /// RGB multipliers after particle shading; empty means white (neutral).
    /// Does not alter alpha, size or simulation.
    std::vector<EffectColorCurveKey> colorOverLife{};
    /// One-shot births per cycle; independent of continuous emission and intensity.
    std::vector<EffectSpawnBurst> bursts{};
    std::optional<EffectRibbon> ribbon{}; ///< Static trail/beam; absent preserves legacy metadata-only trail.
    EffectSound sound{};                  ///< Only for sound layers; defaults play the asset once.

    bool operator==(const EffectLayer& other) const noexcept {
        return id == other.id && kind == other.kind && start == other.start &&
               end == other.end && assetId == other.assetId &&
               intensity == other.intensity && size == other.size && color == other.color &&
               emitter == other.emitter && intensityCurve == other.intensityCurve &&
               emissionCurve == other.emissionCurve && sizeOverLife == other.sizeOverLife &&
               alphaOverLife == other.alphaOverLife && colorOverLife == other.colorOverLife &&
               bursts == other.bursts && ribbon == other.ribbon && sound == other.sound;
    }
};

/// Evaluate a validated envelope at the effect's cycle time, independent of
/// update history. The caller still enforces the half-open layer window.
double sampleIntensityCurve(const EffectLayer& layer, double elapsed) noexcept;
/// Evaluate the relative birth-rate multiplier at the same cycle time.
double sampleEmissionCurve(const EffectLayer& layer, double elapsed) noexcept;
/// Check the bounded particle-age envelope, including strictly increasing
/// representable float times and normal interval widths for shader interpolation.
/// This remains graphics-free so invalid documents fail in headless mode too.
bool validParticleAgeCurve(const std::vector<EffectCurveKey>& keys) noexcept;
/// The same float-safe age domain, with three independent normalized factors.
bool validParticleColorCurve(const std::vector<EffectColorCurveKey>& keys) noexcept;

struct EffectDefinition {
    static constexpr int currentFormatVersion = 1;
    static constexpr std::size_t maxLayers = 64;
    static constexpr std::size_t maxDocumentBytes = 1024 * 1024;
    static constexpr double maxDuration = 600.0;

    std::string name;                       ///< UTF-8 author-facing name.
    double duration = 1.0;                  ///< Seconds, 0.001..600.
    bool loop = false;                      ///< Repeat the entire timeline.
    std::vector<EffectLayer> layers;

    bool operator==(const EffectDefinition& other) const noexcept {
        return name == other.name && duration == other.duration &&
               loop == other.loop && layers == other.layers;
    }
};

/// Case-insensitive suffix check. A recipe is registered just like other assets.
bool isEffectPath(const std::string& path);
/// Stable lowercase name used in the document (empty for invalid enum values).
const char* effectLayerKindName(EffectLayerKind kind) noexcept;

/// Checks limits, finite values, kind-specific reference rules and unique IDs.
/// Pure and graphics-free. All successful APIs clear error.
bool validateEffectDefinition(const EffectDefinition& effect, std::string& error);
/// Strict JSON: unsupported versions, unknown/duplicate keys and invalid values
/// are rejected. Failure leaves output unchanged.
bool decodeEffectDefinition(const std::string& text, EffectDefinition& output, std::string& error);
bool encodeEffectDefinition(const EffectDefinition& effect, std::string& output, std::string& error);

/// Read-only validation of the recipe and its manifest dependencies. Used by
/// the editor before accepting an in-memory edit; never writes any file.
bool validateEffectDefinitionReferences(const std::filesystem::path& root, const Manifest& manifest,
                                        const EffectDefinition& effect, std::string& error);

/// Load/save a registered .vfx.json asset by ID; validate its references against
/// the manifest and check referenced files remain inside the project directory.
/// Save is atomic via the shared project document writer; no manifest changes.
bool loadEffectDefinition(const std::filesystem::path& root, const Manifest& manifest,
                          const std::string& assetId, EffectDefinition& output, std::string& error);
bool saveEffectDefinition(const std::filesystem::path& root, const Manifest& manifest,
                          const std::string& assetId, const EffectDefinition& effect, std::string& error);
/// Construct independent, reference-free starter recipes ("fire" or "sparks").
/// The caller supplies a display name; every preset goes through v1 validation.
bool makeEffectTemplate(const std::string& preset, const std::string& name,
                        EffectDefinition& output, std::string& error);
/// Create a new recipe under effects/<id>.vfx.json without clobbering files.
/// Returns a staged manifest with the registration; never writes project.json.
/// Use normal project history and explicit project save to persist registration.
bool createEffectTemplateAsset(const std::filesystem::path& root, const Manifest& manifest,
                               const std::string& id, const std::string& name, const std::string& preset,
                               Manifest& output, std::string& error);
/// Asset IDs of every sound layer of the registered recipes, without
/// duplicates: what a host prepares before the first effect starts.
/// Unreadable recipes are left out; loading the catalog reports them.
std::vector<std::string> effectSoundAssets(const std::filesystem::path& root, const Manifest& manifest);
/// Check every registered VFX recipe before a project can be played/exported.
bool validateEffectAssets(const std::filesystem::path& root, const Manifest& manifest, std::string& error);

} // namespace fuhgame::project

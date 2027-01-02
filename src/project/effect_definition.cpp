#include <fuhgame/project/effect_definition.hpp>
#include "document_files.hpp"
#include "document_validation.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <string_view>
#include <utility>

namespace fuhgame::project {
namespace {
using namespace detail;

constexpr EffectLayerKind layerKinds[] = {
    EffectLayerKind::Particles, EffectLayerKind::Light, EffectLayerKind::Mesh,
    EffectLayerKind::Trail, EffectLayerKind::Decal, EffectLayerKind::Sound, EffectLayerKind::Shake,
    EffectLayerKind::Fire, EffectLayerKind::Haze
};

bool inRange(double value, double minimum, double maximum) noexcept {
    return std::isfinite(value) && value >= minimum && value <= maximum;
}

bool knownFields(const Json& value, std::initializer_list<const char*> names,
                 const std::string& context, std::string& error) {
    if (!value.isObject()) return fail(error, context + ": expected an object");
    for (const auto& member : value.obj) {
        const auto known = std::find_if(names.begin(), names.end(), [&](const char* name) {
            return member.first == name;
        });
        if (known == names.end()) return fail(error, context + ": unknown field " + member.first);
    }
    return true;
}

bool readNumber(const Json& value, const char* field, double& output, bool required,
                const std::string& context, std::string& error) {
    if (!required && !value.contains(field)) return true;
    if (!value.at(field).isNumber()) return fail(error, context + ": " + field + " must be a number");
    output = value.at(field).number;
    return true;
}

// Shared table for the parser, writer and validator. Limits bound both GPU
// and CPU fallback workloads; omitted settings retain the v1 defaults.
struct EmitterNumber {
    const char* name;
    double EffectEmitterParameters::*member;
    double minimum, maximum;
};
constexpr EmitterNumber emitterNumbers[] = {
    {"rate", &EffectEmitterParameters::rate, 0, 1000},
    {"speed", &EffectEmitterParameters::speed, 0, 100},
    {"spread", &EffectEmitterParameters::spread, 0, 10},
    {"lifetime", &EffectEmitterParameters::lifetime, 0.01, 20},
    {"grow", &EffectEmitterParameters::grow, 0, 2},
    {"gravity", &EffectEmitterParameters::gravity, -100, 100},
    {"drag", &EffectEmitterParameters::drag, 0, 20},
    {"temperature", &EffectEmitterParameters::temperature, 0, 12000},
    {"streak", &EffectEmitterParameters::streak, 0, 0.25},
    {"volume", &EffectEmitterParameters::volume, 0, 20},
    {"heat", &EffectEmitterParameters::heat, 0, 2}
};
struct EmitterVector {
    const char* name;
    std::array<double, 3> EffectEmitterParameters::*member;
    double minimum, maximum;
};
constexpr EmitterVector emitterVectors[] = {
    {"spawnBox", &EffectEmitterParameters::spawnBox, 0, 100},
    {"direction", &EffectEmitterParameters::direction, -1, 1},
    {"wind", &EffectEmitterParameters::wind, -100, 100}
};

bool validateEmitter(const EffectEmitterParameters& emitter, const std::string& context, std::string& error) {
    for (const auto& field : emitterNumbers)
        if (!inRange(emitter.*field.member, field.minimum, field.maximum))
            return fail(error, context + ": emitter." + field.name + " outside allowed range");
    for (const auto& field : emitterVectors)
        for (const double component : emitter.*field.member)
            if (!inRange(component, field.minimum, field.maximum))
                return fail(error, context + ": emitter." + field.name + " outside allowed range");
    const auto& direction = emitter.direction;
    const double lengthSquared = direction[0]*direction[0] + direction[1]*direction[1] + direction[2]*direction[2];
    if (lengthSquared < 1e-8) return fail(error, context + ": emitter.direction must be nonzero");
    if (emitter.blend != EffectBlend::Additive && emitter.blend != EffectBlend::Alpha)
        return fail(error, context + ": invalid emitter.blend");
    if (emitter.temperature != 0 && emitter.temperature < 1000)
        return fail(error, context + ": emitter.temperature must be zero or 1000..12000 K");
    if (emitter.flame && emitter.streak > 0)
        return fail(error, context + ": flame and streak cannot be combined in one layer");
    if (emitter.volume > 0 && (emitter.flame || emitter.streak > 0 || emitter.temperature > 0))
        return fail(error, context + ": volume cannot be combined with flame, streak or temperature in one layer");
    if (emitter.heat > 0 && emitter.volume <= 0)
        return fail(error, context + ": heat needs volume");
    return true;
}

bool readEmitter(const Json& value, EffectEmitterParameters& emitter, const std::string& context, std::string& error) {
    if (!value.isObject()) return fail(error, context + ": emitter must be an object");
    for (const auto& member : value.obj) {
        const auto number = std::find_if(std::begin(emitterNumbers), std::end(emitterNumbers),
            [&](const EmitterNumber& field) { return member.first == field.name; });
        if (number != std::end(emitterNumbers)) {
            if (!readNumber(value, number->name, emitter.*number->member, false, context + ".emitter", error)) return false;
            continue;
        }
        const auto vector = std::find_if(std::begin(emitterVectors), std::end(emitterVectors),
            [&](const EmitterVector& field) { return member.first == field.name; });
        if (vector != std::end(emitterVectors)) {
            if (!member.second.isArray() || member.second.arr.size() != 3)
                return fail(error, context + ": emitter." + member.first + " must have three numbers");
            auto& target = emitter.*vector->member;
            for (std::size_t index = 0; index < target.size(); ++index) {
                if (!member.second.arr[index].isNumber())
                    return fail(error, context + ": emitter." + member.first + " must have three numbers");
                target[index] = member.second.arr[index].number;
            }
        } else if (member.first == "blend") {
            if (!member.second.isString() || (member.second.str != "additive" && member.second.str != "alpha"))
                return fail(error, context + ": emitter.blend must be additive or alpha");
            emitter.blend = member.second.str == "alpha" ? EffectBlend::Alpha : EffectBlend::Additive;
        } else if (member.first == "flame") {
            if (!member.second.isBool()) return fail(error, context + ": emitter.flame must be a boolean");
            emitter.flame = member.second.boolean;
        } else return fail(error, context + ": unknown emitter field " + member.first);
    }
    return true;
}

Json emitterJson(const EffectEmitterParameters& emitter) {
    const EffectEmitterParameters defaults;
    auto output = objectValue();
    for (const auto& field : emitterNumbers)
        if (emitter.*field.member != defaults.*field.member)
            output.obj[field.name] = numberValue(emitter.*field.member);
    for (const auto& field : emitterVectors) {
        if (emitter.*field.member == defaults.*field.member) continue;
        auto value = arrayValue();
        for (const double component : emitter.*field.member) value.arr.push_back(numberValue(component));
        output.obj[field.name] = std::move(value);
    }
    if (emitter.blend == EffectBlend::Alpha) output.obj["blend"] = stringValue("alpha");
    if (emitter.flame) {
        Json value; value.type = Json::Type::Bool; value.boolean = true;
        output.obj["flame"] = value;
    }
    return output;
}

// The envelope types share the same bounded normalized key format. Empty
// is the legacy constant envelope; endpoints make interpolation unambiguous.
bool validateCurve(const std::vector<EffectCurveKey>& keys, bool correctKind,
                   const std::string& context, const char* field, std::string& error) {
    if (keys.empty()) return true;
    const auto description = context + ": " + field;
    if (!correctKind)
        return fail(error, description + " is not valid for this layer kind");
    if (keys.size() < 2 || keys.size() > EffectLayer::maxCurveKeys ||
        keys.front().progress != 0.0 || keys.back().progress != 1.0)
        return fail(error, description + " requires 2..16 keys from progress 0 to 1");
    double previousProgress = -1.0;
    for (const auto& key : keys) {
        if (!inRange(key.progress, 0.0, 1.0) || !inRange(key.factor, 0.0, 1.0) ||
            key.progress <= previousProgress)
            return fail(error, description + " needs strictly increasing progress and factors in 0..1");
        previousProgress = key.progress;
    }
    return true;
}

// A present field is kind-specific even when its array is empty.
bool readCurve(const Json& value, const char* field, bool correctKind,
               std::vector<EffectCurveKey>& keys, const std::string& context, std::string& error) {
    if (!value.contains(field)) return true;
    const auto& curve = value.at(field);
    const auto description = context + ": " + field;
    if (!correctKind || !curve.isArray() || curve.arr.size() > EffectLayer::maxCurveKeys)
        return fail(error, description + " must be an array of at most 16 keys on the matching layer kind");
    for (const auto& key : curve.arr) {
        if (!key.isArray() || key.arr.size() != 2 || !key.arr[0].isNumber() || !key.arr[1].isNumber())
            return fail(error, description + " keys must be [progress, factor] number pairs");
        keys.push_back({key.arr[0].number, key.arr[1].number});
    }
    return true;
}

void writeCurve(Json& output, const char* field, const std::vector<EffectCurveKey>& keys) {
    if (keys.empty()) return;
    auto curve = arrayValue();
    for (const auto& key : keys) {
        auto pair = arrayValue();
        pair.arr.push_back(numberValue(key.progress));
        pair.arr.push_back(numberValue(key.factor));
        curve.arr.push_back(std::move(pair));
    }
    output.obj[field] = std::move(curve);
}

// All three RGB channels share one key time. Reject even an empty field on
// other layer kinds, just like the existing scalar envelopes.
bool readColorCurve(const Json& value, EffectLayer& layer, const std::string& context, std::string& error) {
    if (!value.contains("colorOverLife")) return true;
    const auto& curve = value.at("colorOverLife");
    if (layer.kind != EffectLayerKind::Particles || !curve.isArray() ||
        curve.arr.size() > EffectLayer::maxCurveKeys)
        return fail(error, context + ": colorOverLife must be an array of at most 16 keys on particles");
    for (const auto& key : curve.arr) {
        if (!key.isArray() || key.arr.size() != 4 ||
            !std::all_of(key.arr.begin(), key.arr.end(), [](const Json& component) { return component.isNumber(); }))
            return fail(error, context + ": colorOverLife keys must be [progress, r, g, b] numbers");
        layer.colorOverLife.push_back({key[0].number, {key[1].number, key[2].number, key[3].number}});
    }
    return true;
}

void writeColorCurve(Json& output, const std::vector<EffectColorCurveKey>& keys) {
    if (keys.empty()) return;
    auto curve = arrayValue();
    for (const auto& key : keys) {
        auto row = arrayValue();
        row.arr.push_back(numberValue(key.progress));
        for (double component : key.factor) row.arr.push_back(numberValue(component));
        curve.arr.push_back(std::move(row));
    }
    output.obj["colorOverLife"] = std::move(curve);
}

// Reject wrong kinds even for an explicitly empty array. Bounds are checked
// before narrowing count to int, while time ordering uses the double timeline.
bool readBursts(const Json& value, EffectLayer& layer, const std::string& context, std::string& error) {
    if (!value.contains("bursts")) return true;
    const auto& bursts = value.at("bursts");
    if (layer.kind != EffectLayerKind::Particles || !bursts.isArray() ||
        bursts.arr.size() > EffectLayer::maxBursts)
        return fail(error, context + ": bursts must be an array of at most 16 keys on particles");
    for (const auto& key : bursts.arr) {
        if (!key.isArray() || key.arr.size() != 2 || !key[0].isNumber() || !key[1].isNumber())
            return fail(error, context + ": bursts keys must be [seconds, count] numbers");
        const double count = key[1].number;
        if (!inRange(count, 1, EffectLayer::maxBurstCount) || std::floor(count) != count)
            return fail(error, context + ": burst count must be an integer in 1..4096");
        layer.bursts.push_back({key[0].number, static_cast<int>(count)});
    }
    return true;
}

bool validateBursts(const EffectLayer& layer, const std::string& context, std::string& error) {
    if (layer.bursts.empty()) return true;
    if (layer.kind != EffectLayerKind::Particles || layer.bursts.size() > EffectLayer::maxBursts)
        return fail(error, context + ": bursts are only valid on particles (at most 16)");
    double previous = -1.0;
    for (const auto& burst : layer.bursts) {
        if (!std::isfinite(burst.seconds) || burst.seconds < 0 ||
            burst.seconds >= layer.end - layer.start || burst.seconds <= previous ||
            burst.count < 1 || burst.count > EffectLayer::maxBurstCount)
            return fail(error, context + ": burst times must strictly increase in [0, end-start), count 1..4096");
        previous = burst.seconds;
    }
    return true;
}

void writeBursts(Json& output, const std::vector<EffectSpawnBurst>& bursts) {
    if (bursts.empty()) return;
    auto keys = arrayValue();
    for (const auto& burst : bursts) {
        auto key = arrayValue();
        key.arr.push_back(numberValue(burst.seconds));
        key.arr.push_back(numberValue(burst.count));
        keys.arr.push_back(std::move(key));
    }
    output.obj["bursts"] = std::move(keys);
}

bool readRibbon(const Json& value, EffectLayer& layer, const std::string& context, std::string& error) {
    if (!value.contains("ribbon")) return true;
    const auto& ribbon = value.at("ribbon");
    if (layer.kind != EffectLayerKind::Trail || !knownFields(ribbon, {"points", "width", "blend", "seconds"}, context + ".ribbon", error))
        return fail(error, context + ": ribbon is only valid on trail layers");
    EffectRibbon result;
    const bool moving = ribbon.contains("seconds");
    if (moving && ribbon.contains("points")) return fail(error, context + ": ribbon has either points or seconds");
    if (moving && !readNumber(ribbon, "seconds", result.seconds, true, context + ".ribbon", error)) return false;
    if (moving && result.seconds <= 0.0) return fail(error, context + ": ribbon seconds must be 0.05..5");
    const auto& points = ribbon.at("points");
    if (!moving && (!points.isArray() || points.arr.size() < 2 || points.arr.size() > EffectRibbon::maxPoints))
        return fail(error, context + ": ribbon needs 2..128 points");
    for (const auto& point : points.arr) {
        if (!point.isArray() || point.arr.size() != 3 ||
            !point[0].isNumber() || !point[1].isNumber() || !point[2].isNumber())
            return fail(error, context + ": ribbon point must be [x,y,z]");
        result.points.push_back({point[0].number, point[1].number, point[2].number});
    }
    if (!readNumber(ribbon, "width", result.width, false, context + ".ribbon", error)) return false;
    if (ribbon.contains("blend")) {
        const auto& blend = ribbon.at("blend");
        if (!blend.isString() || (blend.str != "alpha" && blend.str != "additive"))
            return fail(error, context + ": ribbon blend must be alpha or additive");
        result.blend = blend.str == "alpha" ? EffectBlend::Alpha : EffectBlend::Additive;
    }
    layer.ribbon = std::move(result);
    return true;
}

bool validateRibbon(const EffectLayer& layer, const std::string& context, std::string& error) {
    if (!layer.ribbon) return true;
    const auto& ribbon = *layer.ribbon;
    const bool moving = ribbon.seconds != 0.0;
    if (moving && (!ribbon.points.empty() || !inRange(ribbon.seconds, EffectRibbon::minSeconds, EffectRibbon::maxSeconds)))
        return fail(error, context + ": a moving ribbon has no points and lasts 0.05..5 seconds");
    if (layer.kind != EffectLayerKind::Trail || (!moving && ribbon.points.size() < 2) ||
        ribbon.points.size() > EffectRibbon::maxPoints || !inRange(ribbon.width, .001, 10) ||
        (ribbon.blend != EffectBlend::Alpha && ribbon.blend != EffectBlend::Additive))
        return fail(error, context + ": invalid ribbon kind, point count, width or blend");
    // Reject a local path without two distinct float-representable positions.
    bool distinct = false;
    for (const auto& point : ribbon.points) {
        double squared = 0;
        for (std::size_t axis = 0; axis < 3; ++axis) {
            if (!inRange(point[axis], -1000, 1000))
                return fail(error, context + ": ribbon coordinates must be -1000..1000");
            const double delta = double(float(point[axis])) - float(ribbon.points.front()[axis]);
            squared += delta * delta;
        }
        distinct |= squared >= 1e-10;
    }
    if (!distinct && !moving) return fail(error, context + ": ribbon needs distinct points");
    return true;
}

void writeRibbon(Json& output, const EffectRibbon& ribbon) {
    auto value = objectValue(), points = arrayValue();
    for (const auto& point : ribbon.points) {
        auto coordinates = arrayValue();
        for (double component : point) coordinates.arr.push_back(numberValue(component));
        points.arr.push_back(std::move(coordinates));
    }
    if (ribbon.seconds > 0.0) value.obj["seconds"] = numberValue(ribbon.seconds);
    else value.obj["points"] = std::move(points);
    value.obj["width"] = numberValue(ribbon.width);
    value.obj["blend"] = stringValue(ribbon.blend == EffectBlend::Alpha ? "alpha" : "additive");
    output.obj["ribbon"] = std::move(value);
}

bool readSound(const Json& value, EffectLayer& layer, const std::string& context, std::string& error) {
    if (!value.contains("sound")) return true;
    const auto& sound = value.at("sound");
    if (layer.kind != EffectLayerKind::Sound) return fail(error, context + ": sound is only valid on sound layers");
    if (!knownFields(sound, {"pitch", "loop"}, context + ".sound", error) ||
        !readNumber(sound, "pitch", layer.sound.pitch, false, context + ".sound", error)) return false;
    if (sound.contains("loop")) {
        if (!sound.at("loop").isBool()) return fail(error, context + ": sound.loop must be a boolean");
        layer.sound.loop = sound.at("loop").boolean;
    }
    return true;
}

bool readLayer(const Json& value, EffectLayer& layer, std::string& error) {
    const std::string context = "Effect layer";
    if (!knownFields(value, {"id", "kind", "start", "end", "asset", "intensity", "size", "color", "emitter", "intensityCurve", "emissionCurve", "sizeOverLife", "alphaOverLife", "colorOverLife", "bursts", "ribbon", "sound"},
                     context, error)) return false;
    if (!value.at("id").isString() || !value.at("kind").isString())
        return fail(error, context + ": id and kind must be strings");
    layer.id = value.at("id").str;
    const auto kindName = value.at("kind").str;
    const auto kind = std::find_if(std::begin(layerKinds), std::end(layerKinds), [&](EffectLayerKind entry) {
        return kindName == effectLayerKindName(entry);
    });
    if (kind == std::end(layerKinds)) return fail(error, context + ": unknown kind " + kindName);
    layer.kind = *kind;
    const auto description = context + " " + layer.id;
    if (!readNumber(value, "start", layer.start, true, description, error) ||
        !readNumber(value, "end", layer.end, true, description, error) ||
        !readNumber(value, "intensity", layer.intensity, false, description, error) ||
        !readNumber(value, "size", layer.size, false, description, error)) return false;
    if (value.contains("asset")) {
        if (!value.at("asset").isString() || value.at("asset").str.empty())
            return fail(error, description + ": asset must be a non-empty ID");
        layer.assetId = value.at("asset").str;
    }
    if (value.contains("color")) {
        const auto& color = value.at("color");
        if (!color.isArray() || color.arr.size() != layer.color.size())
            return fail(error, description + ": color must be a four-component array");
        for (std::size_t index = 0; index < layer.color.size(); ++index) {
            if (!color.arr[index].isNumber()) return fail(error, description + ": color must contain numbers");
            layer.color[index] = color.arr[index].number;
        }
    }
    if (value.contains("emitter")) {
        layer.emitter.emplace();
        if (!readEmitter(value.at("emitter"), *layer.emitter, description, error)) return false;
    }
    return readCurve(value, "intensityCurve", layer.kind == EffectLayerKind::Light,
                     layer.intensityCurve, description, error) &&
           readCurve(value, "emissionCurve", layer.kind == EffectLayerKind::Particles,
                     layer.emissionCurve, description, error) &&
           readCurve(value, "sizeOverLife", layer.kind == EffectLayerKind::Particles,
                     layer.sizeOverLife, description, error) &&
           readCurve(value, "alphaOverLife", layer.kind == EffectLayerKind::Particles,
                     layer.alphaOverLife, description, error) &&
           readColorCurve(value, layer, description, error) &&
           readBursts(value, layer, description, error) && readRibbon(value, layer, description, error) &&
           readSound(value, layer, description, error);
}

Json layerJson(const EffectLayer& layer) {
    auto output = objectValue();
    output.obj["id"] = stringValue(layer.id);
    output.obj["kind"] = stringValue(effectLayerKindName(layer.kind));
    output.obj["start"] = numberValue(layer.start);
    output.obj["end"] = numberValue(layer.end);
    if (!layer.assetId.empty()) output.obj["asset"] = stringValue(layer.assetId);
    if (layer.intensity != 1.0) output.obj["intensity"] = numberValue(layer.intensity);
    if (layer.size != 1.0) output.obj["size"] = numberValue(layer.size);
    if (layer.color != std::array<double, 4>{1.0, 1.0, 1.0, 1.0}) {
        auto color = arrayValue();
        for (double component : layer.color) color.arr.push_back(numberValue(component));
        output.obj["color"] = std::move(color);
    }
    if (layer.emitter) output.obj["emitter"] = emitterJson(*layer.emitter);
    writeCurve(output, "intensityCurve", layer.intensityCurve);
    writeCurve(output, "emissionCurve", layer.emissionCurve);
    writeCurve(output, "sizeOverLife", layer.sizeOverLife);
    writeCurve(output, "alphaOverLife", layer.alphaOverLife);
    writeColorCurve(output, layer.colorOverLife);
    writeBursts(output, layer.bursts);
    if (layer.ribbon) writeRibbon(output, *layer.ribbon);
    if (!(layer.sound == EffectSound{})) {
        auto sound = objectValue();
        if (layer.sound.pitch != 1.0) sound.obj["pitch"] = numberValue(layer.sound.pitch);
        if (layer.sound.loop) { Json loop; loop.type = Json::Type::Bool; loop.boolean = true; sound.obj["loop"] = loop; }
        output.obj["sound"] = std::move(sound);
    }
    return output;
}

const AssetReference* assetById(const Manifest& manifest, const std::string& id) {
    const auto found = std::find_if(manifest.assets.begin(), manifest.assets.end(), [&](const auto& asset) {
        return asset.id == id;
    });
    return found == manifest.assets.end() ? nullptr : &*found;
}

// Compare portable paths conservatively, including case aliases on Windows.
std::string lowercasePath(std::string path) {
    for (char& character : path)
        if (character >= 'A' && character <= 'Z') character = char(character - 'A' + 'a');
    return path;
}

const AssetReference* recipeAsset(const Manifest& manifest, const std::string& id, std::string& error) {
    const auto* asset = assetById(manifest, id);
    if (!asset || !isEffectPath(asset->path)) {
        fail(error, "Effect asset " + id + ": expected a registered .vfx.json file");
        return nullptr;
    }
    // A recipe must never replace a level or the game document.
    const auto levels = playableLevels(manifest);
    const auto recipePath = lowercasePath(asset->path);
    if (recipePath == lowercasePath(manifest.game) ||
        std::any_of(levels.begin(), levels.end(), [&](const std::string& path) {
            return recipePath == lowercasePath(path);
        })) {
        fail(error, "Effect asset " + id + ": path is already used by a game or level document");
        return nullptr;
    }
    return asset;
}

bool checkDependencies(const std::filesystem::path& root, const Manifest& manifest,
                       const EffectDefinition& effect, std::string& error) {
    for (const auto& layer : effect.layers) {
        if (layer.assetId.empty()) continue;
        const auto* asset = assetById(manifest, layer.assetId);
        if (!asset) return fail(error, "Effect layer " + layer.id + ": missing asset ID " + layer.assetId);
        if (isEffectPath(asset->path))
            return fail(error, "Effect layer " + layer.id + ": nested effect recipes are not supported");
        if (isSoundPath(asset->path) != (layer.kind == EffectLayerKind::Sound))
            return fail(error, "Effect layer " + layer.id + ": incompatible sound/visual asset " + layer.assetId);
        std::filesystem::path resolved;
        if (!resolveProjectFile(root, asset->path, resolved, error)) {
            error = "Effect layer " + layer.id + ": " + error;
            return false;
        }
    }
    error.clear();
    return true;
}

bool loadRecipe(const std::filesystem::path& root, const Manifest& manifest, const std::string& id,
                EffectDefinition& output, std::string& error) {
    const auto* asset = recipeAsset(manifest, id, error);
    if (!asset) return false;
    std::string text;
    EffectDefinition candidate;
    if (!readProjectDocument(root, asset->path, EffectDefinition::maxDocumentBytes, text, error) ||
        !decodeEffectDefinition(text, candidate, error) ||
        !checkDependencies(root, manifest, candidate, error)) {
        error = asset->path + ": " + error;
        return false;
    }
    output = std::move(candidate);
    return true;
}
double sampleCurve(const std::vector<EffectCurveKey>& keys,
                   const EffectLayer& layer, double elapsed) noexcept {
    if (keys.empty()) return 1.0;
    // The recipe is validated before entering the runtime. No accumulated
    // state, allocation or integration is needed for a replay or a loop.
    const double progress = std::clamp((elapsed - layer.start) / (layer.end - layer.start), 0.0, 1.0);
    const auto right = std::upper_bound(keys.begin(), keys.end(), progress,
        [](double position, const EffectCurveKey& key) { return position < key.progress; });
    if (right == keys.begin()) return keys.front().factor;
    if (right == keys.end()) return keys.back().factor;
    const auto& left = *std::prev(right);
    const double weight = (progress - left.progress) / (right->progress - left.progress);
    return left.factor + (right->factor - left.factor) * weight;
}
} // namespace

bool isEffectPath(const std::string& path) {
    constexpr std::string_view suffix = ".vfx.json";
    if (path.size() < suffix.size()) return false;
    const auto begin = path.size() - suffix.size();
    for (std::size_t index = 0; index < suffix.size(); ++index) {
        char character = path[begin + index];
        if (character >= 'A' && character <= 'Z') character = char(character - 'A' + 'a');
        if (character != suffix[index]) return false;
    }
    return true;
}

const char* effectLayerKindName(EffectLayerKind kind) noexcept {
    switch (kind) {
        case EffectLayerKind::Particles: return "particles";
        case EffectLayerKind::Light: return "light";
        case EffectLayerKind::Mesh: return "mesh";
        case EffectLayerKind::Trail: return "trail";
        case EffectLayerKind::Decal: return "decal";
        case EffectLayerKind::Sound: return "sound";
        case EffectLayerKind::Shake: return "shake";
        case EffectLayerKind::Fire: return "fire";
        case EffectLayerKind::Haze: return "haze";
    }
    return "";
}

double sampleIntensityCurve(const EffectLayer& layer, double elapsed) noexcept {
    return sampleCurve(layer.intensityCurve, layer, elapsed);
}

double sampleEmissionCurve(const EffectLayer& layer, double elapsed) noexcept {
    return sampleCurve(layer.emissionCurve, layer, elapsed);
}

namespace {
template<class Key, class FactorsValid>
bool validAgeKeys(const std::vector<Key>& keys, FactorsValid factorsValid) noexcept {
    if (keys.empty()) return true;
    if (keys.size() < 2 || keys.size() > EffectLayer::maxCurveKeys ||
        keys.front().progress != 0.0 || keys.back().progress != 1.0) return false;
    float previousProgress = 0.f;
    for (std::size_t index = 0; index < keys.size(); ++index) {
        const auto& key = keys[index];
        // Check the double domain before narrowing. Strictly ordered double
        // keys can coincide as floats, and subnormal gaps can flush to zero
        // on shader hardware, making interpolation undefined.
        if (!inRange(key.progress, 0.0, 1.0) || !factorsValid(key))
            return false;
        const float progress = static_cast<float>(key.progress);
        if (index > 0 && (progress <= previousProgress ||
            progress - previousProgress < std::numeric_limits<float>::min())) return false;
        previousProgress = progress;
    }
    return true;
}

} // namespace

bool validParticleAgeCurve(const std::vector<EffectCurveKey>& keys) noexcept {
    return validAgeKeys(keys, [](const EffectCurveKey& key) { return inRange(key.factor, 0.0, 1.0); });
}

bool validParticleColorCurve(const std::vector<EffectColorCurveKey>& keys) noexcept {
    return validAgeKeys(keys, [](const EffectColorCurveKey& key) {
        return std::all_of(key.factor.begin(), key.factor.end(),
                           [](double component) { return inRange(component, 0.0, 1.0); });
    });
}

bool validateEffectDefinition(const EffectDefinition& effect, std::string& error) {
    if (!validText(effect.name, 256)) return fail(error, "Effect name must be visible UTF-8 (1..256 bytes)");
    if (!inRange(effect.duration, 0.001, EffectDefinition::maxDuration))
        return fail(error, "Effect duration must be 0.001..600 seconds");
    if (effect.layers.size() > EffectDefinition::maxLayers)
        return fail(error, "Effect supports at most 64 layers");
    std::set<std::string> layerIds;
    for (const auto& layer : effect.layers) {
        const auto context = "Effect layer " + layer.id;
        if (!validId(layer.id) || !layerIds.insert(layer.id).second)
            return fail(error, context + ": invalid or duplicate ID");
        if (*effectLayerKindName(layer.kind) == '\0') return fail(error, context + ": invalid kind");
        if (!inRange(layer.start, 0.0, effect.duration) ||
            !inRange(layer.end, 0.0, effect.duration) || layer.start >= layer.end)
            return fail(error, context + ": require 0 <= start < end <= duration");
        if (!inRange(layer.intensity, 0.0, 100.0) || !inRange(layer.size, 0.001, 1000.0))
            return fail(error, context + ": intensity must be 0..100 and size 0.001..1000");
        for (double component : layer.color)
            if (!inRange(component, 0.0, 1.0)) return fail(error, context + ": color components must be 0..1");
        if (!layer.assetId.empty() && !validId(layer.assetId))
            return fail(error, context + ": invalid asset ID");
        const bool required = layer.kind == EffectLayerKind::Mesh ||
                              layer.kind == EffectLayerKind::Decal || layer.kind == EffectLayerKind::Sound;
        if (required && layer.assetId.empty()) return fail(error, context + ": asset ID required for this kind");
        if (layer.kind == EffectLayerKind::Light && !layer.assetId.empty())
            return fail(error, context + ": light has no asset reference");
        if (layer.kind == EffectLayerKind::Shake && !layer.assetId.empty())
            return fail(error, context + ": shake has no asset reference");
        const bool burning = layer.kind == EffectLayerKind::Fire || layer.kind == EffectLayerKind::Haze;
        if (burning && !layer.assetId.empty()) return fail(error, context + ": fire and haze have no asset reference");
        if (burning && (layer.intensity > 10.0 || !inRange(layer.size, 0.1, 30.0)))
            return fail(error, context + ": fire and haze need intensity 0..10 and size 0.1..30");
        if (layer.kind == EffectLayerKind::Shake && layer.intensity > 1.0)
            return fail(error, context + ": intensity of a shake must be 0..1");
        if (layer.emitter) {
            if (layer.kind != EffectLayerKind::Particles)
                return fail(error, context + ": emitter is only valid for particle layers");
            if (!validateEmitter(*layer.emitter, context, error)) return false;
        }
        if (!validateCurve(layer.intensityCurve, layer.kind == EffectLayerKind::Light,
                           context, "intensityCurve", error) ||
            !validateCurve(layer.emissionCurve, layer.kind == EffectLayerKind::Particles,
                           context, "emissionCurve", error) ||
            !validateCurve(layer.sizeOverLife, layer.kind == EffectLayerKind::Particles,
                           context, "sizeOverLife", error) ||
            !validateCurve(layer.alphaOverLife, layer.kind == EffectLayerKind::Particles,
                           context, "alphaOverLife", error)) return false;
        if (!validParticleAgeCurve(layer.sizeOverLife))
            return fail(error, context + ": sizeOverLife progress must remain strictly increasing with normal float intervals");
        if (!validParticleAgeCurve(layer.alphaOverLife))
            return fail(error, context + ": alphaOverLife progress must remain strictly increasing with normal float intervals");
        if (!layer.colorOverLife.empty() && layer.kind != EffectLayerKind::Particles)
            return fail(error, context + ": colorOverLife is only valid for particle layers");
        if (!validParticleColorCurve(layer.colorOverLife))
            return fail(error, context + ": colorOverLife needs 2..16 float-safe progress keys and RGB factors in 0..1");
        if (layer.kind != EffectLayerKind::Sound && !(layer.sound == EffectSound{}))
            return fail(error, context + ": sound settings are only valid on sound layers");
        if (!inRange(layer.sound.pitch, EffectSound::minPitch, EffectSound::maxPitch))
            return fail(error, context + ": sound.pitch must be 0.5..2");
        if (!validateBursts(layer, context, error) || !validateRibbon(layer, context, error)) return false;
    }
    error.clear();
    return true;
}

bool decodeEffectDefinition(const std::string& text, EffectDefinition& output, std::string& error) {
    if (text.size() > EffectDefinition::maxDocumentBytes) return fail(error, "Effect document exceeds 1 MiB");
    Json value;
    if (!fuhglgraphics::io::parseJson(text, value, &error) || !uniqueObjectKeys(text, error)) return false;
    if (!knownFields(value, {"formatVersion", "name", "duration", "loop", "layers"}, "Effect document", error))
        return false;
    if (!value.at("formatVersion").isNumber() || value.at("formatVersion").number != EffectDefinition::currentFormatVersion)
        return fail(error, "Effect document: unsupported formatVersion (expected 1)");
    if (!value.at("name").isString() || !value.at("layers").isArray() ||
        value.at("layers").arr.size() > EffectDefinition::maxLayers)
        return fail(error, "Effect document: name and at most 64 layers required");
    EffectDefinition candidate;
    candidate.name = value.at("name").str;
    if (!readNumber(value, "duration", candidate.duration, true, "Effect document", error)) return false;
    if (value.contains("loop")) {
        if (!value.at("loop").isBool()) return fail(error, "Effect document: loop must be a boolean");
        candidate.loop = value.at("loop").boolean;
    }
    for (const auto& entry : value.at("layers").arr) {
        EffectLayer layer;
        if (!readLayer(entry, layer, error)) return false;
        candidate.layers.push_back(std::move(layer));
    }
    if (!validateEffectDefinition(candidate, error)) return false;
    output = std::move(candidate);
    return true;
}

bool encodeEffectDefinition(const EffectDefinition& effect, std::string& output, std::string& error) {
    if (!validateEffectDefinition(effect, error)) return false;
    auto value = objectValue(), layers = arrayValue();
    value.obj["formatVersion"] = numberValue(EffectDefinition::currentFormatVersion);
    value.obj["name"] = stringValue(effect.name);
    value.obj["duration"] = numberValue(effect.duration);
    if (effect.loop) {
        Json loop; loop.type = Json::Type::Bool; loop.boolean = true;
        value.obj["loop"] = loop;
    }
    for (const auto& layer : effect.layers) layers.arr.push_back(layerJson(layer));
    value.obj["layers"] = std::move(layers);
    auto text = fuhglgraphics::io::writeJson(value) + "\n";
    if (text.size() > EffectDefinition::maxDocumentBytes) return fail(error, "Effect document exceeds 1 MiB");
    output = std::move(text);
    return true;
}

bool validateEffectDefinitionReferences(const std::filesystem::path& root, const Manifest& manifest,
                                        const EffectDefinition& effect, std::string& error) {
    return validateManifest(manifest, error) && validateEffectDefinition(effect, error) &&
           checkDependencies(root, manifest, effect, error);
}

bool loadEffectDefinition(const std::filesystem::path& root, const Manifest& manifest,
                          const std::string& assetId, EffectDefinition& output, std::string& error) {
    return validateManifest(manifest, error) && loadRecipe(root, manifest, assetId, output, error);
}

bool saveEffectDefinition(const std::filesystem::path& root, const Manifest& manifest,
                          const std::string& assetId, const EffectDefinition& effect, std::string& error) {
    if (!validateManifest(manifest, error)) return false;
    const auto* asset = recipeAsset(manifest, assetId, error);
    if (!asset) return false;
    std::string text;
    return encodeEffectDefinition(effect, text, error) && checkDependencies(root, manifest, effect, error) &&
           writeProjectDocument(root, asset->path, text, error);
}

bool makeEffectTemplate(const std::string& preset, const std::string& name,
                        EffectDefinition& output, std::string& error) {
    EffectDefinition candidate;
    candidate.name = name;
    EffectLayer particles;
    particles.emitter.emplace();
    auto& emitter = *particles.emitter;
    if (preset == "fire") {
        candidate.duration = 8.0;
        candidate.loop = true;
        particles.id = "flame";
        particles.end = candidate.duration;
        particles.intensity = 1.0; particles.size = 0.9;
        particles.color = {1.0, 0.28, 0.045, 0.32};
        emitter.spawnBox = {0.25, 0.08, 0.25};
        emitter.rate = 120; emitter.speed = 1.6; emitter.lifetime = 1.3;
        emitter.spread = 0.45; emitter.grow = 0.4; emitter.gravity = 0.35;
        emitter.flame = true;
    } else if (preset == "sparks") {
        candidate.duration = 2.5;
        particles.id = "sparks";
        particles.end = candidate.duration;
        particles.size = 0.48;
        particles.color = {1.0, 0.56, 0.12, 0.75};
        emitter.rate = 100; emitter.speed = 3.2; emitter.lifetime = 0.8;
        emitter.spread = 0.8; emitter.grow = 0.0; emitter.gravity = -2.0;
        emitter.drag = 0.15; emitter.streak = 0.08;
    } else return fail(error, "Unknown effect template: " + preset);
    candidate.layers.push_back(particles);
    EffectLayer light;
    light.kind = EffectLayerKind::Light;
    light.id = "glow";
    light.end = candidate.duration;
    light.intensity = preset == "fire" ? 4.0 : 2.0;
    light.size = 1.4;
    light.color = {1.0, 0.35, 0.07, 1.0};
    candidate.layers.push_back(light);
    if (!validateEffectDefinition(candidate, error)) return false;
    output = std::move(candidate);
    return true;
}

bool createEffectTemplateAsset(const std::filesystem::path& root, const Manifest& manifest,
                               const std::string& id, const std::string& name, const std::string& preset,
                               Manifest& output, std::string& error) {
    namespace fs = std::filesystem;
    if (!validId(id) || id.size() > 64) return fail(error, "Effect asset ID must be stable (max 64 characters)");
    EffectDefinition effect;
    if (!makeEffectTemplate(preset, name, effect, error)) return false;
    const std::string path = "effects/" + id + ".vfx.json";
    Manifest candidate = manifest;
    candidate.assets.push_back({id, path, "", {preset}, {}});
    std::string encodedManifest, document;
    // Validate ID, portable path, uniqueness and size before creating anything.
    if (!encodeManifest(candidate, encodedManifest, error) ||
        !encodeEffectDefinition(effect, document, error) ||
        !validateEffectDefinitionReferences(root, candidate, effect, error)) return false;
    std::error_code ec;
    const auto canonicalRoot = fs::canonical(root, ec);
    if (ec) return fail(error, "Cannot resolve project root");
    const auto folder = canonicalRoot / "effects";
    const auto status = fs::symlink_status(folder, ec);
    if (ec && ec != std::errc::no_such_file_or_directory)
        return fail(error, "Cannot inspect effects folder");
    if (fs::exists(status) && !fs::is_directory(status))
        return fail(error, "Effects folder must be a real directory, not a link");
    ec.clear();
    fs::create_directory(folder, ec);
    if (ec || fs::canonical(folder, ec) != folder || ec)
        return fail(error, "Effects folder must be inside the project and not linked");
    // Also reject an unregistered differently-cased filename on case-sensitive
    // systems so the project remains portable to case-insensitive filesystems.
    const std::string filename = id + ".vfx.json";
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        auto existing = it->path().filename().u8string();
        for (auto& character : existing)
            if (character >= 'A' && character <= 'Z') character = char(character-'A'+'a');
        if (existing == filename) return fail(error, "Effect recipe file already exists: " + path);
    }
    if (ec) return fail(error, "Cannot inspect contents of effects folder");
    if (!createProjectDocument(canonicalRoot, path, document, error)) return false;
    output = std::move(candidate);
    return true;
}

std::vector<std::string> effectSoundAssets(const std::filesystem::path& root, const Manifest& manifest) {
    std::set<std::string> found;
    std::string ignored;
    for (const auto& asset : manifest.assets) {
        EffectDefinition effect;
        if (!isEffectPath(asset.path) || !loadRecipe(root, manifest, asset.id, effect, ignored)) continue;
        for (const auto& layer : effect.layers) if (layer.kind == EffectLayerKind::Sound) found.insert(layer.assetId);
    }
    return {found.begin(), found.end()};
}

bool validateEffectAssets(const std::filesystem::path& root, const Manifest& manifest, std::string& error) {
    if (!validateManifest(manifest, error)) return false;
    for (const auto& asset : manifest.assets) {
        if (!isEffectPath(asset.path)) continue;
        EffectDefinition effect;
        if (!loadRecipe(root, manifest, asset.id, effect, error)) return false;
    }
    error.clear();
    return true;
}
} // namespace fuhgame::project

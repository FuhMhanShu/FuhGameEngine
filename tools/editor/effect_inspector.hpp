#pragma once

// The effect inspector translates displayed values into a partial recipe patch.
// It does not own recipes or duplicate validation: EffectDraft is the authority.
#include <fuhglgraphics/io/json.hpp>
#include <fuhgame/project/effect_definition.hpp>
#include <fuhgame/project/effect_assets.hpp>
#include <optional>
#include <vector>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <utility>

namespace editor_effect {
using fuhglgraphics::io::Json;
namespace io = fuhglgraphics::io;

/// Expose only reference kinds with an existing visible render path.
inline std::optional<fuhgame::project::EffectLayerKind> referenceKind(const Json& layer) {
    using Kind = fuhgame::project::EffectLayerKind;
    const auto& kind = layer.at("kind").str;
    if (kind == "particles") return Kind::Particles;
    if (kind == "trail") return Kind::Trail;
    if (kind == "mesh") return Kind::Mesh;
    if (kind == "decal") return Kind::Decal;
    if (kind == "sound") return Kind::Sound;
    return std::nullopt;
}

/// Manifest IDs, not paths or cache entries. The import catalog and patch
/// dispatcher share the actual source-type check; cache validation is later.
inline std::vector<std::string> referenceChoices(fuhgame::project::EffectLayerKind kind,
                                                  const fuhgame::project::Manifest& manifest) {
    std::vector<std::string> ids;
    for (const auto& reference : manifest.assets)
        if (fuhgame::project::isImportedEffectReferenceCompatible(kind, reference))
            ids.push_back(reference.id);
    std::sort(ids.begin(), ids.end());
    return ids;
}

inline std::vector<std::string> referenceChoices(const Json& layer,
                                                  const fuhgame::project::Manifest& manifest) {
    const auto kind = referenceKind(layer);
    return kind ? referenceChoices(*kind, manifest) : std::vector<std::string>{};
}

/// Only particles and trails support removing an optional image reference.
inline bool referenceOptional(fuhgame::project::EffectLayerKind kind) {
    using Kind = fuhgame::project::EffectLayerKind;
    return kind == Kind::Particles || kind == Kind::Trail;
}

/// Mesh and decal references are required. No-op edits never materialize an optional
/// value. The dispatcher repeats validation against the current manifest.
inline bool referencePatch(const Json& layer, const fuhgame::project::Manifest& manifest,
                           const std::string& id, Json& output) {
    const auto kind = referenceKind(layer);
    if (!kind || (id.empty() && !referenceOptional(*kind))) return false;
    if (!id.empty()) {
        const auto ids = referenceChoices(layer, manifest);
        if (!std::binary_search(ids.begin(), ids.end(), id)) return false;
    }
    Json changes; changes.type = Json::Type::Object;
    if (id != layer.at("asset").str) {
        auto& value = changes.obj["asset"];
        if (!id.empty()) { value.type = Json::Type::String; value.str = id; }
    }
    output = std::move(changes);
    return true;
}

inline std::array<double,3> values(const Json& layer) {
    return {layer.at("intensity").asNumber(1.0), layer.at("size").asNumber(1.0),
            layer.at("kind").str == "sound" ? layer.at("sound").at("pitch").asNumber(1.0) : layer.at("emitter").at("rate").asNumber(80.0)};
}

/// Only changed, enabled controls are emitted. Compare the original display
/// strings rather than rounded numeric values to preserve full JSON precision
/// and avoid materializing optional fields or disturbing redo for a no-op.
inline bool numericPatch(const std::array<std::string,3>& displayed,
                         const std::array<std::string,3>& edited,
                         bool particles, Json& output) {
    Json changes; changes.type = Json::Type::Object;
    const char* keys[] = {"intensity","size","rate"};
    for (std::size_t index = 0; index < (particles ? 3u : 2u); ++index) {
        if (displayed[index] == edited[index]) continue;
        Json number;
        if (!io::parseJson(edited[index],number) || !number.isNumber() || !std::isfinite(number.number))
            return false; // no partial patch
        if (index == 2) {
            changes.obj["emitter"].type = Json::Type::Object;
            changes.obj["emitter"].obj["rate"] = number;
        } else changes.obj[keys[index]] = number;
    }
    output = std::move(changes);
    return true;
}

/// Use the exact original JSON value for an unchanged rounded display string.
/// This helper only converts text; all timing bounds remain in EffectDraft.
inline bool timingNumber(const Json& original, const std::string& displayed,
                         const std::string& edited, Json& output) {
    if (displayed == edited && original.isNumber()) { output = original; return true; }
    Json candidate;
    if (!io::parseJson(edited,candidate) || !candidate.isNumber() || !std::isfinite(candidate.number))
        return false;
    output = std::move(candidate);
    return true;
}

/// The same for a layer of any kind: the third control of a sound is its pitch.
inline bool numericPatch(const std::array<std::string,3>& displayed, const std::array<std::string,3>& edited,
                         const Json& layer, Json& output) {
    const bool sound = layer.at("kind").str == "sound";
    if (!numericPatch(displayed, edited, sound || layer.at("kind").str == "particles", output)) return false;
    if (sound && output.contains("emitter")) {
        auto pitch = output.at("emitter").at("rate");
        output.obj.erase("emitter");
        output.obj["sound"].type = Json::Type::Object;
        output.obj["sound"].obj["pitch"] = std::move(pitch);
    }
    return true;
}
inline bool soundLoops(const Json& layer) { return layer.at("sound").at("loop").asBool(); }
inline Json soundLoopPatch(bool loop) {
    Json changes, value; changes.type = Json::Type::Object; value.type = Json::Type::Bool; value.boolean = loop;
    changes.obj["sound"].type = Json::Type::Object;
    changes.obj["sound"].obj["loop"] = value;
    return changes;
}

/// Files of the project that can become a layer of their own, and as what.
inline std::vector<std::string> layerFiles(const fuhgame::project::Manifest& manifest) {
    using Kind = fuhgame::project::EffectLayerKind;
    std::vector<std::string> ids;
    for (const auto kind : {Kind::Decal, Kind::Mesh, Kind::Sound})
        for (auto& id : referenceChoices(kind, manifest)) ids.push_back(std::move(id));
    return ids;
}
inline bool servesAs(const std::string& id, fuhgame::project::EffectLayerKind kind, const fuhgame::project::Manifest& manifest) {
    const auto ids = referenceChoices(kind, manifest);
    return std::binary_search(ids.begin(), ids.end(), id);
}

/// Start and exclusive end use the same validated layer patch as other controls.
inline bool timeWindowPatch(const Json& layer, const std::array<std::string,2>& displayed,
                            const std::array<std::string,2>& edited, Json& output) {
    Json changes; changes.type = Json::Type::Object;
    const char* keys[] = {"start","end"};
    for (std::size_t index = 0; index < displayed.size(); ++index) {
        if (displayed[index] == edited[index]) continue;
        Json number;
        if (!timingNumber(layer.at(keys[index]),displayed[index],edited[index],number)) return false;
        changes.obj[keys[index]] = std::move(number);
    }
    output = std::move(changes);
    return true;
}

/// Map a validated time window onto the timeline. Clamp defensively so a
/// hidden/no-recipe view cannot paint outside its bounds or divide by zero.
inline std::array<float,2> timeWindowFractions(double duration, double start, double end) {
    if (!std::isfinite(duration) || duration <= 0 || !std::isfinite(start) ||
        !std::isfinite(end) || start >= end) return {0.f,0.f};
    return {float(std::clamp(start / duration,0.0,1.0)),
            float(std::clamp(end / duration,0.0,1.0))};
}

/// A burst list is an exact view of the recipe: missing means no events.
inline bool hasBurstControls(const Json& layer) {
    return layer.at("kind").str == "particles";
}
inline Json burstPoints(const Json& layer) {
    Json points; points.type = Json::Type::Array;
    if (hasBurstControls(layer) && layer.at("bursts").isArray()) return layer.at("bursts");
    return points;
}
inline Json burstPatch(Json points) {
    Json changes; changes.type = Json::Type::Object;
    changes.obj["bursts"] = std::move(points);
    return changes;
}

/// Convert both fields atomically, retaining exact unchanged coordinates.
/// Add inserts by time, editing retains the current ordering (the shared
/// EffectDraft rejects duplicates, out-of-window time and invalid counts).
/// No-op edits return an empty patch, so redo history is not disturbed.
inline bool burstPointPatch(const Json& layer, int selected, bool add,
                            const std::array<std::string,2>& displayed,
                            const std::array<std::string,2>& edited, Json& output,
                            int& resultRow) {
    if (!hasBurstControls(layer)) return false;
    auto points = burstPoints(layer);
    const bool hasSelection = selected >= 0 && std::size_t(selected) < points.arr.size();
    if ((!add && !hasSelection) ||
        (add && points.arr.size() >= fuhgame::project::EffectLayer::maxBursts)) return false;
    Json key; key.type = Json::Type::Array;
    for (std::size_t index = 0; index < displayed.size(); ++index) {
        const auto original = hasSelection ? points.arr[std::size_t(selected)][index] : Json{};
        Json value;
        if (!timingNumber(original,displayed[index],edited[index],value)) return false;
        key.arr.push_back(std::move(value));
    }
    if (add) {
        const auto position = std::lower_bound(points.arr.begin(),points.arr.end(),key[0].number,
            [](const Json& existing,double time) { return existing[0].number < time; });
        resultRow = int(position-points.arr.begin());
        points.arr.insert(position,std::move(key));
    } else {
        const auto& original = points.arr[std::size_t(selected)];
        resultRow = selected;
        if (key[0].number == original[0].number && key[1].number == original[1].number) {
            output = {}; output.type = Json::Type::Object; return true;
        }
        points.arr[std::size_t(selected)] = std::move(key);
    }
    output = burstPatch(std::move(points));
    return true;
}

inline bool removeBurstPoint(const Json& layer, int selected, Json& output) {
    auto points = burstPoints(layer);
    if (selected < 0 || std::size_t(selected) >= points.arr.size()) return false;
    points.arr.erase(points.arr.begin()+selected);
    output = burstPatch(std::move(points)); // [] explicitly clears the last burst
    return true;
}

/// The ribbon inspector edits the existing recipe only. The shared decoder
/// remains responsible for coordinate bounds, distinct positions and width.
inline bool hasRibbonControls(const Json& layer) {
    return layer.at("kind").str == "trail";
}
inline Json ribbonPoints(const Json& layer) {
    Json points; points.type = Json::Type::Array;
    if (hasRibbonControls(layer) && layer.at("ribbon").at("points").isArray())
        return layer.at("ribbon").at("points");
    return points;
}
inline Json ribbonPatch(Json ribbon) {
    Json changes; changes.type = Json::Type::Object;
    changes.obj["ribbon"] = std::move(ribbon);
    return changes;
}
/// Explicit initialization only; merely opening a legacy trail is read-only.
inline Json defaultRibbonPatch() {
    const auto starter = fuhgame::project::starterEffectRibbon();
    Json ribbon; ribbon.type = Json::Type::Object;
    auto& points = ribbon.obj["points"]; points.type = Json::Type::Array;
    for (const auto& position : starter.points) {
        Json point; point.type = Json::Type::Array;
        for (const double coordinate : position) {
            Json component; component.type = Json::Type::Number; component.number = coordinate;
            point.arr.push_back(component);
        }
        points.arr.push_back(std::move(point));
    }
    auto& width = ribbon.obj["width"]; width.type = Json::Type::Number; width.number = starter.width;
    auto& blend = ribbon.obj["blend"]; blend.type = Json::Type::String;
    blend.str = starter.blend == fuhgame::project::EffectBlend::Alpha ? "alpha" : "additive";
    return ribbonPatch(std::move(ribbon));
}
/// A band that follows a moving effect instead of a fixed path.
inline double ribbonSeconds(const Json& layer) {
    return hasRibbonControls(layer) && layer.at("ribbon").at("seconds").isNumber() ? layer.at("ribbon").at("seconds").number : 0.0;
}
inline Json movingRibbonPatch() {
    Json ribbon; ribbon.type = Json::Type::Object;
    const auto number = [&](const char* key, double value) { auto& field = ribbon.obj[key]; field.type = Json::Type::Number; field.number = value; };
    number("seconds", 0.4);
    number("width", 0.2);
    auto& blend = ribbon.obj["blend"]; blend.type = Json::Type::String; blend.str = "additive";
    return ribbonPatch(std::move(ribbon));
}
inline bool ribbonSecondsPatch(const Json& layer, const std::string& displayed, const std::string& edited, Json& output) {
    Json value;
    if (ribbonSeconds(layer) <= 0.0 || !timingNumber(layer.at("ribbon").at("seconds"), displayed, edited, value)) return false;
    output = {}; output.type = Json::Type::Object;
    if (value.number == layer.at("ribbon").at("seconds").number) return true;
    auto ribbon = layer.at("ribbon");
    ribbon.obj["seconds"] = value;
    output = ribbonPatch(std::move(ribbon));
    return true;
}
/// XYZ values are inserted after the selected point, never spatially sorted.
/// Unchanged display strings retain full precision and no-op edits keep redo.
inline bool ribbonPointPatch(const Json& layer, int selected, bool insert,
                             const std::array<std::string,3>& displayed,
                             const std::array<std::string,3>& edited, Json& output,
                             int& resultRow) {
    auto points = ribbonPoints(layer);
    if (selected < 0 || std::size_t(selected) >= points.arr.size() ||
        (insert && points.arr.size() >= fuhgame::project::EffectRibbon::maxPoints)) return false;
    const auto& original = points.arr[std::size_t(selected)];
    Json point; point.type = Json::Type::Array;
    bool changed = false;
    for (std::size_t axis = 0; axis < displayed.size(); ++axis) {
        Json value;
        if (!timingNumber(original[axis],displayed[axis],edited[axis],value)) return false;
        changed = changed || value.number != original[axis].number;
        point.arr.push_back(std::move(value));
    }
    resultRow = selected;
    if (!insert && !changed) { output = {}; output.type = Json::Type::Object; return true; }
    if (insert) {
        ++resultRow;
        points.arr.insert(points.arr.begin()+resultRow,std::move(point));
    } else points.arr[std::size_t(selected)] = std::move(point);
    auto ribbon = layer.at("ribbon");
    ribbon.obj["points"] = std::move(points);
    output = ribbonPatch(std::move(ribbon));
    return true;
}
inline bool removeRibbonPoint(const Json& layer, int selected, Json& output) {
    auto points = ribbonPoints(layer);
    if (points.arr.size() <= 2 || selected < 0 || std::size_t(selected) >= points.arr.size()) return false;
    points.arr.erase(points.arr.begin()+selected);
    auto ribbon = layer.at("ribbon");
    ribbon.obj["points"] = std::move(points);
    output = ribbonPatch(std::move(ribbon));
    return true;
}
/// Width and blend are independent edits to the complete validated ribbon.
inline bool ribbonWidthPatch(const Json& layer, const std::string& displayed,
                             const std::string& edited, Json& output) {
    if (ribbonPoints(layer).arr.empty()) return false;
    auto ribbon = layer.at("ribbon");
    Json width;
    if (!timingNumber(ribbon.at("width"),displayed,edited,width)) return false;
    if (width.number == ribbon.at("width").number) {
        output = {}; output.type = Json::Type::Object; return true;
    }
    ribbon.obj["width"] = std::move(width);
    output = ribbonPatch(std::move(ribbon));
    return true;
}
inline bool ribbonBlendPatch(const Json& layer, const std::string& blend, Json& output) {
    if (ribbonPoints(layer).arr.empty() || (blend != "alpha" && blend != "additive")) return false;
    auto ribbon = layer.at("ribbon");
    if (ribbon.at("blend").str == blend) { output = {}; output.type = Json::Type::Object; return true; }
    Json value; value.type = Json::Type::String; value.str = blend;
    ribbon.obj["blend"] = std::move(value);
    output = ribbonPatch(std::move(ribbon));
    return true;
}

/// Curve controls are a view of the validated recipe, not a second draft.
/// An absent curve displays the implicit constant envelope. Only an explicit
/// edit materializes it; opening the page never modifies the recipe.
inline Json curveKey(double progress, double factor) {
    Json key; key.type = Json::Type::Array;
    for (double coordinate : {progress,factor}) {
        Json value; value.type = Json::Type::Number; value.number = coordinate;
        key.arr.push_back(value);
    }
    return key;
}

/// Typed selection: layer time drives intensity/emission, while the
/// particle-age curves change each individual billboard independently.
enum class CurveTarget { LayerTime, ParticleSize, ParticleAlpha, ParticleColor };

inline bool isParticleAgeCurve(CurveTarget target) noexcept {
    return target == CurveTarget::ParticleSize || target == CurveTarget::ParticleAlpha ||
           target == CurveTarget::ParticleColor;
}

/// Resolve the supported envelope by layer kind and typed selection, never
/// by an arbitrary caller-provided JSON field name.
inline const char* curveField(const Json& layer, CurveTarget target = CurveTarget::LayerTime) {
    const auto& kind = layer.at("kind").str;
    if (target == CurveTarget::ParticleSize) return kind == "particles" ? "sizeOverLife" : nullptr;
    if (target == CurveTarget::ParticleAlpha) return kind == "particles" ? "alphaOverLife" : nullptr;
    if (target == CurveTarget::ParticleColor) return kind == "particles" ? "colorOverLife" : nullptr;
    if (kind == "light") return "intensityCurve";
    if (kind == "particles") return "emissionCurve";
    return nullptr;
}

inline Json colorCurveKey(double progress, double red, double green, double blue) {
    auto key = curveKey(progress,red);
    for (double component : {green,blue}) {
        Json value; value.type = Json::Type::Number; value.number = component;
        key.arr.push_back(value);
    }
    return key;
}

inline Json curvePoints(const Json& layer, CurveTarget target = CurveTarget::LayerTime) {
    Json points; points.type = Json::Type::Array;
    const auto* field = curveField(layer,target);
    if (!field) return points;
    const auto& authored = layer.at(field);
    if (authored.isArray() && !authored.arr.empty()) return authored;
    if (target == CurveTarget::ParticleColor)
        points.arr = {colorCurveKey(0,1,1,1),colorCurveKey(1,1,1,1)};
    else points.arr = {curveKey(0,1),curveKey(1,1)};
    return points;
}

inline Json curvePatch(const Json& layer, Json points, CurveTarget target = CurveTarget::LayerTime) {
    Json changes; changes.type = Json::Type::Object;
    if (const auto* field = curveField(layer,target)) changes.obj[field] = std::move(points);
    return changes;
}

/// Beginner presets: light pulse, delayed particle births, shrinking or
/// fading particles. All share the normalized envelope and validated patch path.
inline Json presetCurvePatch(const Json& layer, CurveTarget target = CurveTarget::LayerTime) {
    Json points; points.type = Json::Type::Array;
    if (target == CurveTarget::ParticleSize)
        points.arr = {curveKey(0,1),curveKey(.5,.5),curveKey(1,0)};
    else if (target == CurveTarget::ParticleAlpha)
        points.arr = {curveKey(0,0),curveKey(.5,1),curveKey(1,0)};
    else if (target == CurveTarget::ParticleColor)
        points.arr = {colorCurveKey(0,1,1,1),colorCurveKey(.5,0,1,1),colorCurveKey(1,0,1,1)};
    else if (layer.at("kind").str == "particles")
        points.arr = {curveKey(0,0),curveKey(.25,0),curveKey(.5,1),curveKey(1,1)};
    else if (layer.at("kind").str == "light")
        points.arr = {curveKey(0,0),curveKey(.5,1),curveKey(1,0)};
    return curvePatch(layer,std::move(points),target);
}

inline Json constantCurvePatch(const Json& layer, CurveTarget target = CurveTarget::LayerTime) {
    Json points; points.type = Json::Type::Array;
    return curvePatch(layer,std::move(points),target);
}

/// Convert one key atomically. Keep exact, unchanged JSON coordinates and
/// fixed endpoint times; the shared EffectDraft validates bounds and order.
inline bool curvePointPatch(const Json& layer, std::size_t selected,
                                 const std::array<std::string,2>& displayed,
                                 const std::array<std::string,2>& edited, Json& output,
                                 CurveTarget target = CurveTarget::LayerTime,
                                 std::size_t channel = 1) {
    auto points = curvePoints(layer,target);
    if (selected >= points.arr.size()) return false;
    auto& point = points.arr[selected];
    const std::size_t expectedSize = target == CurveTarget::ParticleColor ? 4 : 2;
    if (point.arr.size() != expectedSize || channel == 0 || channel >= expectedSize) return false;
    bool changed = false;
    for (std::size_t field = 0; field < 2; ++field) {
        const std::size_t coordinate = field == 0 ? 0 : channel;
        if (coordinate == 0 && (selected == 0 || selected+1 == points.arr.size())) continue;
        if (displayed[field] == edited[field]) continue;
        Json number;
        if (!timingNumber(point[coordinate],displayed[field],edited[field],number))
            return false;
        if (number.number == point[coordinate].number) continue;
        point.arr[coordinate] = std::move(number);
        changed = true;
    }
    if (changed) output = curvePatch(layer,std::move(points),target);
    else { output = {}; output.type = Json::Type::Object; }
    return true;
}

/// Insert within the selected interval (before the end key when the end is
/// selected). Midpoint interpolation preserves the existing curve exactly
/// in real arithmetic; reject adjacent doubles without an interior value.
inline bool insertCurvePoint(const Json& layer, std::size_t selected,
                                  Json& output, std::size_t& inserted,
                                  CurveTarget target = CurveTarget::LayerTime) {
    auto points = curvePoints(layer,target);
    if (points.arr.size() < 2 || selected >= points.arr.size() ||
        points.arr.size() >= fuhgame::project::EffectLayer::maxCurveKeys) return false;
    const std::size_t left = std::min(selected,points.arr.size()-2);
    const auto& first = points.arr[left];
    const auto& second = points.arr[left+1];
    const double progress = first[0].number + (second[0].number-first[0].number)*.5;
    if (!(first[0].number < progress && progress < second[0].number)) return false;
    if (isParticleAgeCurve(target)) {
        // If the midpoint cannot be represented between the two shader
        // float times, do not move the selection to a nonexistent key.
        const float leftTime=static_cast<float>(first[0].number);
        const float middleTime=static_cast<float>(progress);
        const float rightTime=static_cast<float>(second[0].number);
        if (middleTime-leftTime < std::numeric_limits<float>::min() ||
            rightTime-middleTime < std::numeric_limits<float>::min()) return false;
    }
    // Use the rounded representable position, not an assumed exact half.
    const double fraction = (progress-first[0].number)/(second[0].number-first[0].number);
    const auto interpolate = [&](std::size_t channel) {
        return std::clamp(first[channel].number+fraction*(second[channel].number-first[channel].number),0.0,1.0);
    };
    auto key = target == CurveTarget::ParticleColor ?
        colorCurveKey(progress,interpolate(1),interpolate(2),interpolate(3)) :
        curveKey(progress,interpolate(1));
    points.arr.insert(points.arr.begin()+left+1,std::move(key));
    output = curvePatch(layer,std::move(points),target);
    inserted = left+1;
    return true;
}

/// The two endpoint keys are mandatory. Removing an interior key reconnects
/// its neighbors linearly, with all remaining coordinates unchanged.
inline bool removeCurvePoint(const Json& layer, std::size_t selected, Json& output,
                             CurveTarget target = CurveTarget::LayerTime) {
    auto points = curvePoints(layer,target);
    if (selected == 0 || selected >= points.arr.size() || selected+1 == points.arr.size()) return false;
    points.arr.erase(points.arr.begin()+selected);
    output = curvePatch(layer,std::move(points),target);
    return true;
}

/// A palette changes only RGB; transparency and all other fields survive.
inline Json colorPatch(const Json& layer, double red, double green, double blue) {
    const auto& previous = layer.at("color").arr;
    const double alpha = previous.size() == 4 ? previous[3].number : 1.0;
    Json changes, color; changes.type = Json::Type::Object; color.type = Json::Type::Array;
    for (const double component : {red,green,blue,alpha}) {
        Json value; value.type = Json::Type::Number; value.number = component; color.arr.push_back(value);
    }
    changes.obj["color"] = std::move(color);
    return changes;
}
} // namespace editor_effect

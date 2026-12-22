#pragma once

// The effect inspector translates displayed values into a partial recipe patch.
// It does not own recipes or duplicate validation: EffectDraft is the authority.
#include <fuhglgraphics/io/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>

namespace editor_effect {
using fuhglgraphics::io::Json;
namespace io = fuhglgraphics::io;

inline std::array<double,3> values(const Json& layer) {
    return {layer.at("intensity").asNumber(1.0), layer.at("size").asNumber(1.0),
            layer.at("emitter").at("rate").asNumber(80.0)};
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

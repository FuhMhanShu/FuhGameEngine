#pragma once

// The effect inspector translates displayed values into a partial recipe patch.
// It does not own recipes or duplicate validation: EffectDraft is the authority.
#include <fuhglgraphics/io/json.hpp>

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

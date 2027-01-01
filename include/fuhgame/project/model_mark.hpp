#pragma once

/// @file model_mark.hpp
/// @brief A mark on the time line of an animation (VFX-D): an effect or a
/// sound that belongs to the picture, e.g. the sparks of a blow. Only looks
/// and sound; whether a blow hits is decided by the rules of the game.

#include <fuhglgraphics/io/json.hpp>

#include <array>
#include <string>
#include <vector>

namespace fuhgame::project {

struct ModelMark {
    static constexpr std::size_t maxPerModel = 16;
    static constexpr double maxOffset = 100.0;
    double at = 0.0;        ///< share of the clip, 0 .. below 1
    std::string effect;     ///< effect asset (.vfx.json) started there; may be empty when there is a sound
    std::string sound;      ///< cue of the audio document; may be empty when there is an effect
    std::string socket;     ///< body part (`ModelSocket::name`); empty = the feet
    std::array<double, 3> offset{{0.0, 0.0, 0.0}}; ///< metres, turned with the figure
    bool follow = false;    ///< the effect stays at the body part while it plays

    bool valid() const noexcept;
    bool operator==(const ModelMark& other) const;
};

/// Exact fields, at most `maxPerModel`, sorted by time afterwards.
bool decodeModelMarks(const fuhglgraphics::io::Json& value, std::vector<ModelMark>& output, std::string& error);
fuhglgraphics::io::Json encodeModelMarks(const std::vector<ModelMark>& marks);

} // namespace fuhgame::project

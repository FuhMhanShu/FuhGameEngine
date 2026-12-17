#pragma once

#include <fuhgame/audio/sound.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace fuhgame::audio {

/// Decodes an OGG Vorbis file into a float32 `Sound`. Resamples to
/// `targetSampleRate` if it differs. Returns false on any error or when
/// stb_vorbis is not available (FUHGAME_HAS_STB_VORBIS not defined).
bool decodeOggFile(const std::string& path, unsigned targetSampleRate, Sound& out);

/// Decodes an OGG Vorbis from an in-memory buffer.
bool decodeOggMemory(const std::vector<std::uint8_t>& data, unsigned targetSampleRate, Sound& out);

/// Returns true if OGG decoding is available (stb_vorbis vendored).
bool oggDecoderAvailable();

} // namespace fuhgame::audio

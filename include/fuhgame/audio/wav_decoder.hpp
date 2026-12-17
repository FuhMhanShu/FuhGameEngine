#pragma once

#include <fuhgame/audio/sound.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace fuhgame::audio {

/// Decodes a WAV file (PCM 8/16/24/32-bit int or IEEE float 32/64-bit,
/// mono or stereo) into a float32 `Sound`. Resamples to `targetSampleRate`
/// if it differs from the file's rate. Returns false on any error
/// (missing file, unsupported format, truncated data).
///
/// Implemented without external dependencies so the engine works headless
/// and in CI without miniaudio. When miniaudio is available the engine may
/// use its decoder instead (AUD-2).
bool decodeWavFile(const std::string& path, unsigned targetSampleRate, Sound& out);

/// Decodes a WAV from an in-memory buffer (same semantics as decodeWavFile).
bool decodeWavMemory(const std::vector<std::uint8_t>& data, unsigned targetSampleRate, Sound& out);

} // namespace fuhgame::audio

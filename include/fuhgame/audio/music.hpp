#pragma once

/// @file music.hpp
/// @brief Music decoded while it plays: minutes of it cost kilobytes of memory, not tens of megabytes.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace fuhgame::audio {

/// An endless stereo track. Read by the audio thread only.
class MusicStream {
public:
    virtual ~MusicStream() = default;
    /// Next `frames` stereo frames at `sampleRate`, starting over at the end.
    virtual void read(float* stereo, std::size_t frames, unsigned sampleRate) = 0;
    virtual void rewind() = 0;
};

/// Streams an OGG Vorbis file held in memory; null when it cannot be read (or without stb_vorbis).
std::unique_ptr<MusicStream> openOggMusic(std::vector<std::uint8_t> file);

/// Loops samples that are already in memory (mono or stereo).
std::unique_ptr<MusicStream> loopMusic(std::vector<float> samples, unsigned channels, unsigned sampleRate);

} // namespace fuhgame::audio

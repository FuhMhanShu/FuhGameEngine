#include <fuhgame/audio/ogg_decoder.hpp>

#include <algorithm>
#include <cstring>
#include <fstream>

#ifdef FUHGAME_HAS_STB_VORBIS
#define STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c>
#endif

namespace fuhgame::audio {

bool oggDecoderAvailable() {
#ifdef FUHGAME_HAS_STB_VORBIS
    return true;
#else
    return false;
#endif
}

#ifdef FUHGAME_HAS_STB_VORBIS

bool decodeOggMemory(const std::vector<std::uint8_t>& data, unsigned targetSampleRate, Sound& out) {
    if (data.empty()) return false;

    int error = 0;
    stb_vorbis* vorbis = stb_vorbis_open_memory(data.data(),
                                                static_cast<int>(data.size()),
                                                &error, nullptr);
    if (!vorbis) return false;

    stb_vorbis_info info = stb_vorbis_get_info(vorbis);
    const unsigned channels = static_cast<unsigned>(info.channels);
    const unsigned srcRate = info.sample_rate;
    if (channels == 0 || channels > 2 || srcRate == 0) {
        stb_vorbis_close(vorbis);
        return false;
    }

    const unsigned totalSamples = stb_vorbis_total_samples(vorbis);
    if (totalSamples == 0) {
        stb_vorbis_close(vorbis);
        return false;
    }

    std::vector<float> decoded(static_cast<std::size_t>(totalSamples) * channels);
    int samplesDecoded = 0;
    while (samplesDecoded < static_cast<int>(totalSamples)) {
        int n = stb_vorbis_get_samples_float_interleaved(
            vorbis, channels,
            decoded.data() + static_cast<std::size_t>(samplesDecoded) * channels,
            (static_cast<int>(totalSamples) - samplesDecoded) * channels);
        if (n <= 0) break;
        samplesDecoded += n;
    }
    stb_vorbis_close(vorbis);

    if (samplesDecoded == 0) return false;
    decoded.resize(static_cast<std::size_t>(samplesDecoded) * channels);

    const std::size_t totalFrames = samplesDecoded;
    if (targetSampleRate != 0 && targetSampleRate != srcRate) {
        const float ratio = static_cast<float>(srcRate) / static_cast<float>(targetSampleRate);
        const std::size_t outFrames = static_cast<std::size_t>(static_cast<float>(totalFrames) / ratio);
        if (outFrames == 0) return false;
        std::vector<float> resampled(outFrames * channels);
        for (std::size_t i = 0; i < outFrames; ++i) {
            const float srcPos = static_cast<float>(i) * ratio;
            const std::size_t srcIdx = static_cast<std::size_t>(srcPos);
            const float frac = srcPos - static_cast<float>(srcIdx);
            const std::size_t nextIdx = std::min(srcIdx + 1, totalFrames - 1);
            for (unsigned c = 0; c < channels; ++c) {
                const float s0 = decoded[srcIdx * channels + c];
                const float s1 = decoded[nextIdx * channels + c];
                resampled[i * channels + c] = s0 + (s1 - s0) * frac;
            }
        }
        out.samples = std::move(resampled);
        out.sampleRate = targetSampleRate;
    } else {
        out.samples = std::move(decoded);
        out.sampleRate = srcRate;
    }
    out.channels = channels;
    return true;
}

#else

bool decodeOggMemory(const std::vector<std::uint8_t>&, unsigned, Sound&) {
    return false;
}

#endif // FUHGAME_HAS_STB_VORBIS

bool decodeOggFile(const std::string& path, unsigned targetSampleRate, Sound& out) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(file)),
                                    std::istreambuf_iterator<char>());
    if (data.empty()) return false;
    return decodeOggMemory(data, targetSampleRate, out);
}

} // namespace fuhgame::audio

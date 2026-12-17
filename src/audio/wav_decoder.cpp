#include <fuhgame/audio/wav_decoder.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

namespace fuhgame::audio {

namespace {

#pragma pack(push, 1)
struct WavRiffHeader {
    char riff[4];           // "RIFF"
    std::uint32_t fileSize; // file size - 8
    char wave[4];           // "WAVE"
};

struct WavChunkHeader {
    char id[4];
    std::uint32_t size;
};

struct WavFmtChunk {
    std::uint16_t audioFormat;   // 1 = PCM int, 3 = IEEE float, 0xFFFE = extensible
    std::uint16_t numChannels;
    std::uint32_t sampleRate;
    std::uint32_t byteRate;
    std::uint16_t blockAlign;
    std::uint16_t bitsPerSample;
};
#pragma pack(pop)

bool readBytes(const std::uint8_t*& p, const std::uint8_t* end, void* dst, std::size_t n) {
    if (static_cast<std::size_t>(end - p) < n) return false;
    std::memcpy(dst, p, n);
    p += n;
    return true;
}

template <typename T>
T readLE(const std::uint8_t*& p, const std::uint8_t* end) {
    T v{};
    readBytes(p, end, &v, sizeof(T));
    return v;
}

float decodeSample(const std::uint8_t* p, std::uint16_t bitsPerSample, std::uint16_t audioFormat) {
    if (audioFormat == 3) {
        // IEEE float
        if (bitsPerSample == 32) {
            float f;
            std::memcpy(&f, p, 4);
            return f;
        } else if (bitsPerSample == 64) {
            double d;
            std::memcpy(&d, p, 8);
            return static_cast<float>(d);
        }
        return 0.0f;
    }
    // PCM integer
    switch (bitsPerSample) {
        case 8: {
            // 8-bit PCM is unsigned, centered at 128
            return (static_cast<float>(*p) - 128.0f) / 128.0f;
        }
        case 16: {
            std::int16_t v;
            std::memcpy(&v, p, 2);
            return static_cast<float>(v) / 32768.0f;
        }
        case 24: {
            std::int32_t v = static_cast<std::int32_t>(p[0]) |
                             (static_cast<std::int32_t>(p[1]) << 8) |
                             (static_cast<std::int32_t>(p[2]) << 16);
            if (v & 0x800000) v |= ~0xFFFFFF; // sign-extend
            return static_cast<float>(v) / 8388608.0f;
        }
        case 32: {
            std::int32_t v;
            std::memcpy(&v, p, 4);
            return static_cast<float>(v) / 2147483648.0f;
        }
        default:
            return 0.0f;
    }
}

std::size_t bytesPerSample(std::uint16_t bitsPerSample) {
    return (bitsPerSample + 7) / 8;
}

} // namespace

bool decodeWavMemory(const std::vector<std::uint8_t>& data, unsigned targetSampleRate, Sound& out) {
    if (data.size() < sizeof(WavRiffHeader)) return false;

    const std::uint8_t* p = data.data();
    const std::uint8_t* end = p + data.size();

    WavRiffHeader riff;
    if (!readBytes(p, end, &riff, sizeof(riff))) return false;
    if (std::memcmp(riff.riff, "RIFF", 4) != 0) return false;
    if (std::memcmp(riff.wave, "WAVE", 4) != 0) return false;

    WavFmtChunk fmt{};
    bool haveFmt = false;
    const std::uint8_t* dataChunk = nullptr;
    std::uint32_t dataSize = 0;

    while (p + sizeof(WavChunkHeader) <= end) {
        WavChunkHeader ch;
        std::memcpy(&ch, p, sizeof(ch));
        p += sizeof(ch);

        if (std::memcmp(ch.id, "fmt ", 4) == 0) {
            const std::size_t toRead = std::min<std::size_t>(ch.size, sizeof(fmt));
            if (!readBytes(p, end, &fmt, toRead)) return false;
            // skip any extra bytes
            const std::size_t extra = ch.size - toRead;
            if (static_cast<std::size_t>(end - p) < extra) return false;
            p += extra;
            haveFmt = true;
        } else if (std::memcmp(ch.id, "data", 4) == 0) {
            dataChunk = p;
            dataSize = ch.size;
            if (static_cast<std::size_t>(end - p) < dataSize) {
                dataSize = static_cast<std::uint32_t>(end - p); // truncated
            }
            p += dataSize;
        } else {
            // skip unknown chunk (word-aligned)
            std::size_t skip = ch.size + (ch.size & 1);
            if (static_cast<std::size_t>(end - p) < skip) return false;
            p += skip;
        }
    }

    if (!haveFmt || !dataChunk || dataSize == 0) return false;
    if (fmt.numChannels == 0 || fmt.numChannels > 2) return false;
    if (fmt.sampleRate == 0) return false;

    std::uint16_t audioFormat = fmt.audioFormat;
    std::uint16_t bits = fmt.bitsPerSample;
    // Handle WAVE_FORMAT_EXTENSIBLE (0xFFFE): check sub-format GUID for PCM/float
    if (audioFormat == 0xFFFE && fmt.bitsPerSample >= 40) {
        // The fmt chunk was truncated to sizeof(WavFmtChunk)=16, so we may not
        // have the extension. We accept 0xFFFE only if bits is 16/24/32 and
        // treat it as PCM unless we can read the sub-format. For simplicity,
        // treat 0xFFFE with 16-bit as PCM, 32-bit as float if cbSize indicates.
        // Without the extension bytes we conservatively treat as PCM int.
        audioFormat = 1;
    }
    if (audioFormat != 1 && audioFormat != 3) return false;
    if (bits != 8 && bits != 16 && bits != 24 && bits != 32 && bits != 64) return false;
    if (audioFormat == 1 && bits == 64) return false; // no 64-bit PCM int
    if (audioFormat == 3 && bits != 32 && bits != 64) return false;

    const std::size_t bps = bytesPerSample(bits);
    const unsigned channels = fmt.numChannels;
    const std::size_t bytesPerFrame = bps * channels;
    const std::size_t totalFrames = dataSize / bytesPerFrame;
    if (totalFrames == 0) return false;

    std::vector<float> decoded(totalFrames * channels);
    const std::uint8_t* dp = dataChunk;
    for (std::size_t f = 0; f < totalFrames; ++f) {
        for (unsigned c = 0; c < channels; ++c) {
            decoded[f * channels + c] = decodeSample(dp, bits, audioFormat);
            dp += bps;
        }
    }

    // Resample if needed (linear interpolation):
    if (targetSampleRate != 0 && targetSampleRate != fmt.sampleRate) {
        const float ratio = static_cast<float>(fmt.sampleRate) / static_cast<float>(targetSampleRate);
        const std::size_t outFrames = static_cast<std::size_t>(
            static_cast<float>(totalFrames) / ratio);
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
        out.sampleRate = fmt.sampleRate;
    }
    out.channels = channels;
    return true;
}

bool decodeWavFile(const std::string& path, unsigned targetSampleRate, Sound& out) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(file)),
                                    std::istreambuf_iterator<char>());
    if (data.empty()) return false;
    return decodeWavMemory(data, targetSampleRate, out);
}

} // namespace fuhgame::audio

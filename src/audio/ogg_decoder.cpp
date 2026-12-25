#include <fuhgame/audio/music.hpp>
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

    const unsigned totalSamples = stb_vorbis_stream_length_in_samples(vorbis);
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

namespace {
class OggMusic final : public MusicStream {
public:
    explicit OggMusic(std::vector<std::uint8_t> file) : file_(std::move(file)) {
        int error = 0;
        vorbis_ = stb_vorbis_open_memory(file_.data(), static_cast<int>(file_.size()), &error, nullptr);
        if (vorbis_) rate_ = stb_vorbis_get_info(vorbis_).sample_rate;
    }
    ~OggMusic() override { if (vorbis_) stb_vorbis_close(vorbis_); }
    OggMusic(const OggMusic&) = delete;
    OggMusic& operator=(const OggMusic&) = delete;
    bool usable() { return vorbis_ && rate_ > 0 && fill() && (rewind(), true); }

    void read(float* stereo, std::size_t frames, unsigned sampleRate) override {
        const double step = static_cast<double>(rate_) / static_cast<double>(sampleRate ? sampleRate : rate_);
        for (std::size_t i = 0; i < frames; ++i) {
            while (at_ >= 1.0) { // `from_` .. `to_` are the two source frames around the read position
                from_[0] = to_[0]; from_[1] = to_[1];
                next(to_);
                at_ -= 1.0;
            }
            const float f = static_cast<float>(at_);
            stereo[2 * i] = from_[0] + (to_[0] - from_[0]) * f;
            stereo[2 * i + 1] = from_[1] + (to_[1] - from_[1]) * f;
            at_ += step;
        }
    }
    void rewind() override {
        stb_vorbis_seek_start(vorbis_);
        count_ = used_ = 0;
        at_ = 2.0; // reads two fresh frames first
    }

private:
    static constexpr int kChunk = 1024;
    bool fill() {
        used_ = 0;
        count_ = stb_vorbis_get_samples_float_interleaved(vorbis_, 2, chunk_, 2 * kChunk);
        if (count_ <= 0) { // the end: go on with the start, without a gap
            stb_vorbis_seek_start(vorbis_);
            count_ = stb_vorbis_get_samples_float_interleaved(vorbis_, 2, chunk_, 2 * kChunk);
        }
        return count_ > 0;
    }
    void next(float* frame) {
        if (used_ >= count_ && !fill()) { frame[0] = frame[1] = 0.f; count_ = 0; return; }
        frame[0] = chunk_[2 * used_];
        frame[1] = stb_vorbis_get_info(vorbis_).channels > 1 ? chunk_[2 * used_ + 1] : frame[0];
        ++used_;
    }
    std::vector<std::uint8_t> file_; ///< the decoder reads from it
    stb_vorbis* vorbis_ = nullptr;
    unsigned rate_ = 0;
    float chunk_[2 * kChunk] = {}, from_[2] = {}, to_[2] = {};
    int count_ = 0, used_ = 0;
    double at_ = 2.0;
};
} // namespace

std::unique_ptr<MusicStream> openOggMusic(std::vector<std::uint8_t> file) {
    if (file.empty()) return nullptr;
    auto music = std::make_unique<OggMusic>(std::move(file));
    if (!music->usable()) return nullptr;
    return music;
}

#else

std::unique_ptr<MusicStream> openOggMusic(std::vector<std::uint8_t>) { return nullptr; }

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

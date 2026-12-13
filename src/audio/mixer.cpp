#include <fuhgame/audio/mixer.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace fuhgame::audio {

Mixer::Mixer() { reset(); }

void Mixer::setBus(Bus bus, float gain, bool muted) {
    auto& b = buses_[static_cast<std::size_t>(bus)];
    b.gain = std::clamp(gain, 0.0f, 10.0f);
    b.muted = muted;
}

BusSettings Mixer::bus(Bus bus) const {
    return buses_[static_cast<std::size_t>(bus)];
}

bool Mixer::setBusByName(const std::string& name, float gain, bool muted) {
    for (std::size_t i = 0; i < busCount(); ++i) {
        if (name == busName(static_cast<Bus>(i))) {
            setBus(static_cast<Bus>(i), gain, muted);
            return true;
        }
    }
    return false;
}

void Mixer::setMasterGain(float gain) {
    setBus(Bus::Master, gain, buses_[0].muted);
}

float Mixer::mix(const AudioBuffer* inputs, std::size_t inputCount,
                 float* output, std::size_t frameCount, unsigned outChannels) {
    std::memset(output, 0, frameCount * outChannels * sizeof(float));

    for (std::size_t i = 0; i < inputCount; ++i) {
        const auto& in = inputs[i];
        if (!in.samples || in.frames == 0) continue;

        const auto busIdx = static_cast<std::size_t>(in.bus);
        const float busGain = buses_[busIdx].muted ? 0.0f : buses_[busIdx].gain;
        const float masterGain = buses_[0].muted ? 0.0f : buses_[0].gain;
        const float totalGain = in.gain * busGain * masterGain;
        if (totalGain <= 0.0f) continue;

        const std::size_t frames = std::min(in.frames, frameCount);
        const unsigned inCh = in.channels;

        for (std::size_t f = 0; f < frames; ++f) {
            for (unsigned ic = 0; ic < outChannels; ++ic) {
                float sample = 0.0f;
                if (inCh == 1) {
                    sample = in.samples[f];
                } else {
                    const unsigned srcCh = (outChannels == 1) ? 0 : std::min(ic, inCh - 1);
                    sample = in.samples[f * inCh + srcCh];
                }
                output[f * outChannels + ic] += sample * totalGain;
            }
        }
    }

    float peak = 0.0f;
    for (std::size_t i = 0; i < frameCount * outChannels; ++i) {
        peak = std::max(peak, std::abs(output[i]));
    }
    return peak;
}

void Mixer::reset() {
    for (auto& b : buses_) b = BusSettings{};
}

} // namespace fuhgame::audio

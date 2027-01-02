#include <fuhgame/audio/mixer.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

namespace fuhgame::audio {

Mixer::Mixer() { reset(); }

void Mixer::setBus(Bus bus, float gain, bool muted) {
    auto& b = buses_[static_cast<std::size_t>(bus)];
    b.settings.gain = std::clamp(gain, 0.0f, 10.0f);
    b.settings.muted = muted;
}

BusSettings Mixer::bus(Bus bus) const {
    return buses_[static_cast<std::size_t>(bus)].settings;
}

void Mixer::setBusEffects(Bus bus, const BusEffects& effects) {
    buses_[static_cast<std::size_t>(bus)].effects = effects;
}

BusEffects Mixer::busEffects(Bus bus) const {
    return buses_[static_cast<std::size_t>(bus)].effects;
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
    setBus(Bus::Master, gain, buses_[0].settings.muted);
}

void Mixer::applyLowpass(BusState& state, Bus /*bus*/, float* samples,
                         std::size_t frameCount, unsigned channels,
                         unsigned sampleRate) {
    const float cutoff = std::clamp(state.effects.lowpassCutoffHz, 10.0f,
                                    static_cast<float>(sampleRate) * 0.49f);
    const float rc = 1.0f / (2.0f * 3.14159265f * cutoff);
    const float dt = 1.0f / static_cast<float>(sampleRate);
    const float alpha = dt / (rc + dt);

    for (unsigned c = 0; c < channels && c < 8; ++c) {
        float y = state.lpState[c];
        for (std::size_t f = 0; f < frameCount; ++f) {
            const float x = samples[f * channels + c];
            y += alpha * (x - y);
            samples[f * channels + c] = y;
        }
        state.lpState[c] = y;
    }
}

void Mixer::applyHall(BusState& state, float* samples,
                      std::size_t frameCount, unsigned channels,
                      unsigned sampleRate) {
    const float delaySec = std::clamp(state.effects.hallDelaySeconds, 0.001f, 0.5f);
    const std::size_t delayFrames = std::min<std::size_t>(
        BusState::maxDelay - 1,
        static_cast<std::size_t>(delaySec * static_cast<float>(sampleRate)));
    const float feedback = std::clamp(state.effects.hallFeedback, 0.0f, 0.95f);
    const float wet = std::clamp(state.effects.hallMix, 0.0f, 1.0f);

    for (std::size_t f = 0; f < frameCount; ++f) {
        for (unsigned c = 0; c < channels && c < 8; ++c) {
            const std::size_t readPos = (state.delayPos + BusState::maxDelay - delayFrames) % BusState::maxDelay;
            const float delayed = state.delay[c][readPos];
            const float input = samples[f * channels + c];
            state.delay[c][state.delayPos] = input + delayed * feedback;
            samples[f * channels + c] = input * (1.0f - wet) + delayed * wet;
        }
        state.delayPos = (state.delayPos + 1) % BusState::maxDelay;
    }
}

float Mixer::computeDuckLevel(BusState& state, Bus targetBus,
                              const float* mixed, std::size_t frameCount,
                              unsigned channels, float sampleRate, float dt) {
    // Measure RMS of the target bus signal:
    float rms = 0.0f;
    if (mixed && frameCount > 0) {
        for (std::size_t i = 0; i < frameCount * channels; ++i) {
            rms += mixed[i] * mixed[i];
        }
        rms = std::sqrt(rms / static_cast<float>(frameCount * channels));
    }

    const float target = state.effects.duckingEnabled && rms > 0.01f ? std::clamp(state.effects.duckAmount, 0.0f, 1.0f) : 0.0f; // threshold
    const float attackRate = state.effects.duckAttack > 0.0f
        ? dt / state.effects.duckAttack : 1.0f;
    const float releaseRate = state.effects.duckRelease > 0.0f
        ? dt / state.effects.duckRelease : 1.0f;

    if (target > state.duckLevel) {
        state.duckLevel = std::min(target, state.duckLevel + attackRate);
    } else {
        state.duckLevel = std::max(target, state.duckLevel - releaseRate);
    }
    return state.duckLevel;
}

float Mixer::mix(const AudioBuffer* inputs, std::size_t inputCount,
                 float* output, std::size_t frameCount, unsigned outChannels,
                 unsigned sampleRate) {
    std::memset(output, 0, frameCount * outChannels * sizeof(float));

    const float dt = static_cast<float>(frameCount) / static_cast<float>(sampleRate); // one step of the envelope per block

    // First pass: sum all inputs per bus into temporary buffers.
    // We need per-bus mixed signal for ducking measurement.
    std::array<std::vector<float>, busCount()> busBuffers;

    for (auto& buf : busBuffers) {
        buf.resize(frameCount * outChannels, 0.0f);
    }

    for (std::size_t i = 0; i < inputCount; ++i) {
        const auto& in = inputs[i];
        if (!in.samples || in.frames == 0) continue;

        const auto busIdx = static_cast<std::size_t>(in.bus);
        auto& busBuf = busBuffers[busIdx];

        const std::size_t frames = std::min(in.frames, frameCount);
        const unsigned inCh = in.channels;

        for (std::size_t f = 0; f < frames; ++f) {
            for (unsigned oc = 0; oc < outChannels; ++oc) {
                float sample = 0.0f;
                if (inCh == 1) {
                    sample = in.samples[f];
                } else {
                    const unsigned srcCh = (outChannels == 1) ? 0 : std::min(oc, inCh - 1);
                    sample = in.samples[f * inCh + srcCh];
                }
                busBuf[f * outChannels + oc] += sample * in.gain;
            }
        }
    }

    // Compute duck levels: each bus with ducking enabled measures its target.
    std::array<float, busCount()> duckBefore{}, duckLevels{};
    for (std::size_t b = 0; b < busCount(); ++b) {
        auto& state = buses_[b];
        duckBefore[b] = state.duckLevel;
        if (state.effects.duckingEnabled || state.duckLevel > 0.0f) { // switched off it still comes back softly
            const auto targetIdx = static_cast<std::size_t>(state.effects.duckTarget);
            duckLevels[b] = computeDuckLevel(state, static_cast<Bus>(targetIdx),
                                             busBuffers[targetIdx].data(),
                                             frameCount, outChannels, sampleRate, dt);
        }
    }

    // Second pass: apply per-bus effects and sum into output.
    for (std::size_t b = 0; b < busCount(); ++b) {
        auto& state = buses_[b];
        if (state.settings.muted) continue;

        const float busGain = state.settings.gain;

        auto& buf = busBuffers[b];

        // Apply lowpass:
        if (state.effects.lowpassEnabled && b != 0) {
            applyLowpass(state, static_cast<Bus>(b), buf.data(), frameCount, outChannels, sampleRate);
        }

        // Apply hall:
        if (state.effects.hallEnabled && b != 0) {
            applyHall(state, buf.data(), frameCount, outChannels, sampleRate);
        }

        // Sum into output (skip master here, applied last):
        if (b == 0) continue;
        for (std::size_t f = 0; f < frameCount; ++f) { // the ducking glides within the block: no steps to be heard
            const float duck = duckBefore[b] + (duckLevels[b] - duckBefore[b]) * static_cast<float>(f + 1) / static_cast<float>(frameCount);
            for (unsigned c = 0; c < outChannels; ++c) output[f * outChannels + c] += buf[f * outChannels + c] * busGain * (1.0f - duck);
        }
    }

    // Master bus:
    auto& master = buses_[0];
    const float masterGain = master.settings.muted ? 0.0f : master.settings.gain;
    for (std::size_t i = 0; i < frameCount * outChannels; ++i) {
        output[i] = output[i] * masterGain + busBuffers[0][i] * masterGain;
    }

    float peak = 0.0f;
    for (std::size_t i = 0; i < frameCount * outChannels; ++i) {
        peak = std::max(peak, std::abs(output[i]));
    }
    return peak;
}

void Mixer::reset() {
    for (auto& b : buses_) b = BusState{};
}

} // namespace fuhgame::audio

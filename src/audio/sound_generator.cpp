#include <fuhgame/audio/sound_generator.hpp>

#include "world_sounds.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace fuhgame::audio {

namespace {

struct Rng {
    uint64_t state;
    explicit Rng(uint64_t seed) : state(seed ? seed : 1) {}
    uint64_t next() {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        return state;
    }
    float nextFloat() {
        return static_cast<float>((next() >> 11) & 0xFFFFFFFF) / 4294967296.0f;
    }
    float nextSigned() { return nextFloat() * 2.0f - 1.0f; }
};

constexpr float twoPi = 6.28318530717958647692f;

float midiToHz(int midi) {
    return 440.0f * std::pow(2.0f, (static_cast<float>(midi) - 69.0f) / 12.0f);
}

const int scalePatterns[][8] = {
    {0, 2, 4, 5, 7, 8, 10, 12},
    {0, 2, 3, 5, 7, 8, 10, 12},
    {0, 2, 4, 7, 9, 12, 0, 0},
};

void applyLowpass(float* samples, std::size_t count, float sampleRate,
                  float cutoffHz) {
    if (cutoffHz <= 0.0f || cutoffHz >= sampleRate * 0.5f || count < 2) return;
    const float rc = 1.0f / (twoPi * cutoffHz);
    const float dt = 1.0f / sampleRate;
    const float alpha = dt / (rc + dt);
    float prev = samples[0];
    for (std::size_t i = 1; i < count; ++i) {
        prev += alpha * (samples[i] - prev);
        samples[i] = prev;
    }
}

} // namespace

bool SoundGenerator::generate(const GeneratorParams& params, Sound& out) {
    if (params.sampleRate == 0 || params.channels == 0 ||
        params.durationSeconds <= 0.0f) {
        return false;
    }

    const std::size_t totalSamples =
        static_cast<std::size_t>(params.durationSeconds * static_cast<float>(params.sampleRate))
        * params.channels;
    out.samples.assign(totalSamples, 0.0f);
    out.sampleRate = params.sampleRate;
    out.channels = params.channels;

    Rng rng(params.seed);

    switch (params.type) {
        case GeneratorType::Impact: {
            const float decay = std::max(0.01f, params.decaySeconds);
            const std::size_t monoFrames = totalSamples / params.channels;
            for (std::size_t i = 0; i < monoFrames; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(params.sampleRate);
                const float env = std::exp(-t / decay);
                const float n = rng.nextSigned() * env;
                for (unsigned c = 0; c < params.channels; ++c) {
                    out.samples[i * params.channels + c] = n;
                }
            }
            applyLowpass(out.samples.data(), monoFrames, params.sampleRate,
                         params.noiseLowpass);
            if (params.channels == 2) {
                applyLowpass(out.samples.data() + 1, monoFrames, params.sampleRate,
                             params.noiseLowpass);
            }
            break;
        }

        case GeneratorType::Tone: {
            const std::size_t monoFrames = totalSamples / params.channels;
            const float decay = std::max(0.05f, params.decaySeconds);
            for (std::size_t i = 0; i < monoFrames; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(params.sampleRate);
                const float freq = params.baseFrequency + params.frequencySweep * t;
                const float phase = twoPi * freq * t;
                float s = 0.0f;
                const int harm = std::max(1, params.harmonics);
                for (int h = 1; h <= harm; ++h) {
                    const float amp = std::pow(params.harmonicDecay, static_cast<float>(h - 1));
                    s += amp * std::sin(phase * static_cast<float>(h));
                }
                s /= static_cast<float>(harm);
                const float env = std::exp(-t / decay);
                const float sample = s * env;
                for (unsigned c = 0; c < params.channels; ++c) {
                    out.samples[i * params.channels + c] = sample;
                }
            }
            break;
        }

        case GeneratorType::Noise: {
            const std::size_t monoFrames = totalSamples / params.channels;
            for (std::size_t i = 0; i < monoFrames; ++i) {
                const float n = rng.nextSigned();
                for (unsigned c = 0; c < params.channels; ++c) {
                    out.samples[i * params.channels + c] = n;
                }
            }
            applyLowpass(out.samples.data(), monoFrames, params.sampleRate,
                         params.noiseLowpass);
            if (params.channels == 2) {
                applyLowpass(out.samples.data() + 1, monoFrames, params.sampleRate,
                             params.noiseLowpass);
            }
            break;
        }

        case GeneratorType::Melody: {
            const std::size_t monoFrames = totalSamples / params.channels;
            const float beatSeconds = 60.0f / params.tempoBpm;
            const int* scale = scalePatterns[params.scalePattern % 3];
            for (std::size_t i = 0; i < monoFrames; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(params.sampleRate);
                const int noteIndex = static_cast<int>(t / beatSeconds);
                const float noteTime = t - static_cast<float>(noteIndex) * beatSeconds;
                const int scaleStep = scale[noteIndex % 8] + 12 * (noteIndex / 8);
                const int midi = params.scaleRoot + scaleStep;
                const float freq = midiToHz(midi);
                const float phase = twoPi * freq * noteTime;
                float s = std::sin(phase) * 0.6f + std::sin(phase * 2.0f) * 0.3f +
                          std::sin(phase * 3.0f) * 0.1f;
                const float env = std::exp(-noteTime / (beatSeconds * 0.8f));
                const float sample = s * env * 0.5f;
                for (unsigned c = 0; c < params.channels; ++c) {
                    out.samples[i * params.channels + c] = sample;
                }
            }
            break;
        }

        case GeneratorType::Ambience: {
            const std::size_t monoFrames = totalSamples / params.channels;
            for (std::size_t i = 0; i < monoFrames; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(params.sampleRate);
                float n = rng.nextSigned() * 0.3f;
                if (rng.nextFloat() < params.eventProbability / params.sampleRate) {
                    const float freq = 800.0f + rng.nextFloat() * 2000.0f;
                    n += std::sin(twoPi * freq * t) * 0.4f;
                }
                for (unsigned c = 0; c < params.channels; ++c) {
                    out.samples[i * params.channels + c] = n;
                }
            }
            applyLowpass(out.samples.data(), monoFrames, params.sampleRate,
                         params.noiseLowpass);
            if (params.channels == 2) {
                applyLowpass(out.samples.data() + 1, monoFrames, params.sampleRate,
                             params.noiseLowpass);
            }
            break;
        }

        case GeneratorType::Rain:
        case GeneratorType::Wind:
        case GeneratorType::Fire:
        case GeneratorType::Water:
        case GeneratorType::Thunder:
        case GeneratorType::Birds:
        case GeneratorType::Crickets:
            if (!detail::synthesizeWorldSound(params, out.samples)) return false;
            break;
    }

    if (params.normalizePeak > 0.0f) {
        float peak = 0.0f;
        for (float s : out.samples) peak = std::max(peak, std::abs(s));
        if (peak > 0.0f) {
            const float norm = params.normalizePeak / peak;
            for (float& s : out.samples) s *= norm;
        }
    }

    return true;
}

Sound SoundGenerator::impact(float durationSeconds, float lowpassHz, uint64_t seed,
                            unsigned sampleRate) {
    GeneratorParams p;
    p.type = GeneratorType::Impact;
    p.durationSeconds = durationSeconds;
    p.decaySeconds = durationSeconds * 0.5f;
    p.noiseLowpass = lowpassHz;
    p.seed = seed;
    p.sampleRate = sampleRate;
    Sound s;
    generate(p, s);
    return s;
}

Sound SoundGenerator::tone(float frequencyHz, float durationSeconds, int harmonics,
                          unsigned sampleRate) {
    GeneratorParams p;
    p.type = GeneratorType::Tone;
    p.durationSeconds = durationSeconds;
    p.baseFrequency = frequencyHz;
    p.harmonics = harmonics;
    p.decaySeconds = durationSeconds;
    p.sampleRate = sampleRate;
    Sound s;
    generate(p, s);
    return s;
}

Sound SoundGenerator::noise(float durationSeconds, float lowpassHz, uint64_t seed,
                            unsigned sampleRate) {
    GeneratorParams p;
    p.type = GeneratorType::Noise;
    p.durationSeconds = durationSeconds;
    p.noiseLowpass = lowpassHz;
    p.seed = seed;
    p.sampleRate = sampleRate;
    Sound s;
    generate(p, s);
    return s;
}

Sound SoundGenerator::melody(float bpm, int bars, int rootMidi, unsigned sampleRate) {
    GeneratorParams p;
    p.type = GeneratorType::Melody;
    p.tempoBpm = bpm;
    p.scaleRoot = rootMidi;
    p.durationSeconds = (60.0f / bpm) * p.notesPerBar * static_cast<float>(bars);
    p.sampleRate = sampleRate;
    Sound s;
    generate(p, s);
    return s;
}

Sound SoundGenerator::ambience(float durationSeconds, uint64_t seed, unsigned sampleRate) {
    GeneratorParams p;
    p.type = GeneratorType::Ambience;
    p.durationSeconds = durationSeconds;
    p.noiseLowpass = 1200.0f;
    p.seed = seed;
    p.eventProbability = 2.0f;
    p.sampleRate = sampleRate;
    Sound s;
    generate(p, s);
    return s;
}

namespace {

Sound makeWorld(GeneratorType type, float intensity, float seconds, std::uint64_t seed, unsigned sampleRate,
                unsigned channels, float distanceMeters = 500.0f) {
    GeneratorParams p;
    p.type = type;
    p.intensity = intensity;
    p.durationSeconds = seconds;
    p.seed = seed;
    p.sampleRate = sampleRate;
    p.channels = channels;
    p.distanceMeters = distanceMeters;
    Sound s;
    SoundGenerator::generate(p, s);
    return s;
}

} // namespace

Sound SoundGenerator::rain(float intensity, float durationSeconds, uint64_t seed, unsigned sampleRate) {
    return makeWorld(GeneratorType::Rain, intensity, durationSeconds, seed, sampleRate, 2);
}
Sound SoundGenerator::wind(float intensity, float durationSeconds, uint64_t seed, unsigned sampleRate) {
    return makeWorld(GeneratorType::Wind, intensity, durationSeconds, seed, sampleRate, 2);
}
Sound SoundGenerator::fire(float intensity, float durationSeconds, uint64_t seed, unsigned sampleRate) {
    return makeWorld(GeneratorType::Fire, intensity, durationSeconds, seed, sampleRate, 1);
}
Sound SoundGenerator::water(float intensity, float durationSeconds, uint64_t seed, unsigned sampleRate) {
    return makeWorld(GeneratorType::Water, intensity, durationSeconds, seed, sampleRate, 1);
}
Sound SoundGenerator::thunder(float distanceMeters, float durationSeconds, uint64_t seed, unsigned sampleRate) {
    return makeWorld(GeneratorType::Thunder, 0.5f, durationSeconds, seed, sampleRate, 1, distanceMeters);
}
Sound SoundGenerator::birds(float intensity, float durationSeconds, uint64_t seed, unsigned sampleRate) {
    return makeWorld(GeneratorType::Birds, intensity, durationSeconds, seed, sampleRate, 1);
}
Sound SoundGenerator::crickets(float intensity, float durationSeconds, uint64_t seed, unsigned sampleRate) {
    return makeWorld(GeneratorType::Crickets, intensity, durationSeconds, seed, sampleRate, 1);
}


} // namespace fuhgame::audio

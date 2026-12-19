#include "world_sounds.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace fuhgame::audio::detail {

namespace {

constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kPi = 3.14159265358979323846f;

using Buf = std::vector<float>;

/// splitmix64: good low bits, tiny state, identical on every platform.
struct Rng {
    std::uint64_t s;
    explicit Rng(std::uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ULL + 0xD1B54A32D192ED03ULL) {}
    std::uint64_t next() {
        std::uint64_t z = (s += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }
    float uni() { return static_cast<float>(next() >> 40) / 16777216.0f; } ///< [0, 1)
    float sgn() { return uni() * 2.0f - 1.0f; }                           ///< [-1, 1)
    float range(float a, float b) { return a + (b - a) * uni(); }
};

float clamp01(float v) { return std::min(1.0f, std::max(0.0f, v)); }
float smooth(float a, float b, float v) {
    const float t = clamp01((v - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}

Buf whiteNoise(std::size_t n, Rng& rng) {
    Buf b(n);
    for (float& v : b) v = rng.sgn();
    return b;
}

/// One-pole low-pass over a ring: the first lap primes the filter state, the second lap is the
/// output, so the end of the buffer flows into its start (no seam when looped).
void ringLowpass(Buf& x, float sr, float fc) {
    if (x.empty()) return;
    const float a = 1.0f - std::exp(-kTwoPi * std::min(fc, 0.45f * sr) / sr);
    float y = 0.0f;
    for (int lap = 0; lap < 2; ++lap)
        for (float& v : x) {
            y += a * (v - y);
            if (lap == 1) v = y;
        }
}

void ringHighpass(Buf& x, float sr, float fc) {
    Buf low = x;
    ringLowpass(low, sr, fc);
    for (std::size_t i = 0; i < x.size(); ++i) x[i] -= low[i];
}

/// Scales `x` to the given RMS (so mixing weights mean the same for every component).
void rmsNormalize(Buf& x, float target) {
    double sum = 0.0;
    for (float v : x) sum += static_cast<double>(v) * v;
    if (x.empty() || sum < 1e-18) return;
    const float k = target / static_cast<float>(std::sqrt(sum / static_cast<double>(x.size())));
    for (float& v : x) v *= k;
}

void addScaled(Buf& dst, const Buf& src, float k) {
    for (std::size_t i = 0; i < dst.size(); ++i) dst[i] += src[i] * k;
}

/// Adds `value(k)` for k in [0, len) starting at `start`, wrapping around the end of the ring.
template <class F>
void addWrapped(Buf& b, std::size_t start, std::size_t len, F value) {
    const std::size_t n = b.size();
    for (std::size_t k = 0; k < len; ++k) b[(start + k) % n] += value(k);
}

// --------------------------------------------------------------------------------------
// Rain: hiss bed + (heavy) roar + random droplets. i = 0 light drizzle .. 1 downpour.
Buf rainChannel(const GeneratorParams& p, std::size_t n, std::uint64_t seed) {
    const float sr = static_cast<float>(p.sampleRate);
    const float i = clamp01(p.intensity);
    Rng rng(seed);

    Buf bed = whiteNoise(n, rng);
    ringHighpass(bed, sr, 1500.0f);
    ringLowpass(bed, sr, 7000.0f);
    rmsNormalize(bed, 1.0f);

    Buf roar = whiteNoise(n, rng);
    ringLowpass(roar, sr, 500.0f);
    ringLowpass(roar, sr, 700.0f);
    rmsNormalize(roar, 1.0f);

    Buf drops(n, 0.0f);
    const float seconds = static_cast<float>(n) / sr;
    const int count = static_cast<int>(seconds * (25.0f + 700.0f * std::pow(i, 1.3f)));
    for (int d = 0; d < count; ++d) {
        const std::size_t start = static_cast<std::size_t>(rng.uni() * static_cast<float>(n));
        const float freq = std::min(rng.range(2200.0f, 6200.0f), 0.42f * sr);
        const float tau = rng.range(0.0015f, 0.008f);
        const float u = rng.uni();
        const float amp = 0.12f + 0.88f * u * u * u;
        const float ph = rng.uni() * kTwoPi;
        const std::size_t len = static_cast<std::size_t>(tau * 6.0f * sr);
        addWrapped(drops, start, len, [&](std::size_t k) {
            const float t = static_cast<float>(k) / sr;
            return amp * std::sin(kTwoPi * freq * t + ph) * std::exp(-t / tau);
        });
    }
    rmsNormalize(drops, 1.0f);

    Buf out(n, 0.0f);
    addScaled(out, bed, 0.10f + 0.34f * i);
    addScaled(out, roar, 0.34f * smooth(0.35f, 1.0f, i));
    addScaled(out, drops, 0.20f + 0.30f * i);
    return out;
}

// --------------------------------------------------------------------------------------
// Wind: gusting low rumble + a slowly wandering resonant whistle. i = 0 breeze .. 1 gale.
Buf windChannel(const GeneratorParams& p, std::size_t n, std::uint64_t seed) {
    const float sr = static_cast<float>(p.sampleRate);
    const float i = clamp01(p.intensity);
    Rng rng(seed);
    const float T = static_cast<float>(n) / sr;
    const float ph1 = rng.uni() * kTwoPi, ph2 = rng.uni() * kTwoPi, ph3 = rng.uni() * kTwoPi;

    Buf base = whiteNoise(n, rng);
    const float fc = 180.0f + 420.0f * i;
    ringLowpass(base, sr, fc);
    ringLowpass(base, sr, fc * 1.6f);
    rmsNormalize(base, 1.0f);

    // Chamberlin state-variable band-pass whose centre wanders with whole cycles per loop.
    Buf white = whiteNoise(n, rng);
    Buf whistle(n, 0.0f);
    const float centre = 520.0f + 900.0f * i;
    const float damping = 0.09f;
    float low = 0.0f, band = 0.0f;
    for (int lap = 0; lap < 2; ++lap)
        for (std::size_t k = 0; k < n; ++k) {
            const float t = static_cast<float>(k) / sr;
            const float fcT = centre * (1.0f + 0.35f * std::sin(kTwoPi * 2.0f * t / T + ph1) +
                                        0.15f * std::sin(kTwoPi * 5.0f * t / T + ph2));
            const float f = 2.0f * std::sin(kPi * std::min(fcT, 0.2f * sr) / sr);
            const float high = white[k] - low - damping * band;
            band += f * high;
            low += f * band;
            if (lap == 1) whistle[k] = band;
        }
    rmsNormalize(whistle, 1.0f);

    Buf out(n, 0.0f);
    for (std::size_t k = 0; k < n; ++k) {
        const float t = static_cast<float>(k) / sr;
        const float g = 0.5f + 0.35f * std::sin(kTwoPi * 1.0f * t / T + ph1) +
                        0.20f * std::sin(kTwoPi * 2.0f * t / T + ph2) +
                        0.10f * std::sin(kTwoPi * 3.0f * t / T + ph3);
        const float gust = 0.35f + 0.65f * clamp01(g); // periodic: same value at t = 0 and t = T
        out[k] = (base[k] * (0.55f + 0.25f * i) + whistle[k] * (0.05f + 0.30f * i) * gust) * gust;
    }
    return out;
}

// --------------------------------------------------------------------------------------
// Fire: flickering rumble + hiss + random crackles and pops. i = 0 embers .. 1 bonfire.
Buf fireSound(const GeneratorParams& p, std::size_t n, std::uint64_t seed) {
    const float sr = static_cast<float>(p.sampleRate);
    const float i = clamp01(p.intensity);
    Rng rng(seed);
    const float T = static_cast<float>(n) / sr;
    const float ph1 = rng.uni() * kTwoPi, ph2 = rng.uni() * kTwoPi, ph3 = rng.uni() * kTwoPi;

    Buf rumble = whiteNoise(n, rng);
    ringLowpass(rumble, sr, 220.0f);
    ringLowpass(rumble, sr, 320.0f);
    rmsNormalize(rumble, 1.0f);
    Buf hiss = whiteNoise(n, rng);
    ringHighpass(hiss, sr, 3000.0f);
    rmsNormalize(hiss, 1.0f);

    Buf crackle(n, 0.0f);
    const int count = static_cast<int>(T * (6.0f + 30.0f * i));
    for (int c = 0; c < count; ++c) {
        const std::size_t start = static_cast<std::size_t>(rng.uni() * static_cast<float>(n));
        const float u = rng.uni();
        const float amp = 0.10f + 0.90f * u * u;
        if (rng.uni() < 0.05f) { // a pop: short low tone burst
            const float freq = rng.range(250.0f, 900.0f);
            const float tau = rng.range(0.004f, 0.010f);
            addWrapped(crackle, start, static_cast<std::size_t>(tau * 6.0f * sr), [&](std::size_t k) {
                const float t = static_cast<float>(k) / sr;
                return 1.3f * amp * std::sin(kTwoPi * freq * t) * std::exp(-t / tau);
            });
        } else { // a crackle: very short noise click
            const float tau = rng.range(0.0004f, 0.003f);
            Rng click(rng.next());
            addWrapped(crackle, start, static_cast<std::size_t>(tau * 6.0f * sr) + 1, [&](std::size_t k) {
                const float t = static_cast<float>(k) / sr;
                return amp * click.sgn() * std::exp(-t / tau);
            });
        }
    }
    rmsNormalize(crackle, 1.0f);
    for (float& v : crackle) v = 3.0f * std::tanh(v / 3.0f); // soft-limit the loudest pops

    Buf out(n, 0.0f);
    for (std::size_t k = 0; k < n; ++k) {
        const float t = static_cast<float>(k) / sr;
        const float flick = 0.55f + 0.45f * (0.5f * std::sin(kTwoPi * 3.0f * t / T + ph1) +
                                              0.3f * std::sin(kTwoPi * 7.0f * t / T + ph2) +
                                              0.2f * std::sin(kTwoPi * 13.0f * t / T + ph3));
        out[k] = rumble[k] * (0.30f + 0.40f * i) * flick + hiss[k] * (0.06f + 0.08f * i) * flick +
                 crackle[k] * (0.16f + 0.10f * i);
    }
    return out;
}

// --------------------------------------------------------------------------------------
// Water: murmuring bed + rising bubbles. i = 0 brook .. 1 waterfall (adds a low roar).
Buf waterSound(const GeneratorParams& p, std::size_t n, std::uint64_t seed) {
    const float sr = static_cast<float>(p.sampleRate);
    const float i = clamp01(p.intensity);
    Rng rng(seed);
    const float T = static_cast<float>(n) / sr;
    const float ph1 = rng.uni() * kTwoPi;

    Buf bed = whiteNoise(n, rng);
    ringHighpass(bed, sr, 120.0f);
    ringLowpass(bed, sr, 3600.0f - 1500.0f * i);
    rmsNormalize(bed, 1.0f);
    Buf roar = whiteNoise(n, rng);
    ringLowpass(roar, sr, 420.0f);
    ringLowpass(roar, sr, 600.0f);
    rmsNormalize(roar, 1.0f);

    Buf bubbles(n, 0.0f);
    const int count = static_cast<int>(T * (30.0f + 260.0f * i));
    for (int b = 0; b < count; ++b) {
        const std::size_t start = static_cast<std::size_t>(rng.uni() * static_cast<float>(n));
        const float u = rng.uni();
        const float f0 = 300.0f + 1600.0f * u * u;
        const float dur = 0.02f + 0.05f * (1.0f - f0 / 1900.0f);
        const float amp = 0.05f + 0.40f * rng.uni() * rng.uni();
        const std::size_t len = static_cast<std::size_t>(dur * 3.0f * sr);
        float phase = 0.0f;
        addWrapped(bubbles, start, len, [&](std::size_t k) {
            const float t = static_cast<float>(k) / sr;
            phase += kTwoPi * f0 * (1.0f + 0.35f * std::min(1.0f, t / dur)) / sr; // Minnaert: pitch rises
            return amp * std::sin(phase) * std::exp(-t / (dur * 0.35f));
        });
    }
    rmsNormalize(bubbles, 1.0f);

    Buf out(n, 0.0f);
    for (std::size_t k = 0; k < n; ++k) {
        const float t = static_cast<float>(k) / sr;
        const float swell = 0.88f + 0.12f * std::sin(kTwoPi * 2.0f * t / T + ph1);
        out[k] = bed[k] * 0.42f * swell + roar[k] * 0.55f * smooth(0.2f, 1.0f, i) * swell +
                 bubbles[k] * (0.12f + 0.16f * i);
    }
    return out;
}

// --------------------------------------------------------------------------------------
// Thunder: crack (near strikes) + rolling rumble made of overlapping swells. Darker, longer and
// quieter the farther away: air absorbs the highs first.
Buf thunderSound(const GeneratorParams& p, std::size_t n, std::uint64_t seed) {
    const float sr = static_cast<float>(p.sampleRate);
    const float d = std::max(0.0f, p.distanceMeters);
    const float air = 1.0f / (1.0f + d / 2500.0f);
    const float T = static_cast<float>(n) / sr;
    Rng rng(seed);

    // Crack: bright noise with a fast decay plus a few ripping after-crackles.
    Buf crack = whiteNoise(n, rng);
    ringHighpass(crack, sr, 700.0f);
    ringLowpass(crack, sr, 1500.0f + 8000.0f * air);
    rmsNormalize(crack, 1.0f);
    Buf crackEnv(n, 0.0f);
    {
        const float tau0 = rng.range(0.012f, 0.032f);
        for (std::size_t k = 0; k < n; ++k) crackEnv[k] = std::exp(-static_cast<float>(k) / sr / tau0);
        const int ripples = 3 + static_cast<int>(rng.uni() * 3.0f);
        for (int r = 0; r < ripples; ++r) {
            const float t0 = rng.range(0.05f, 0.35f);
            const float tau = rng.range(0.015f, 0.05f);
            const float a = rng.range(0.15f, 0.4f);
            const std::size_t s0 = static_cast<std::size_t>(t0 * sr);
            for (std::size_t k = s0; k < n && k < s0 + static_cast<std::size_t>(tau * 6.0f * sr); ++k)
                crackEnv[k] += a * std::exp(-static_cast<float>(k - s0) / sr / tau);
        }
    }
    const float crackAmp = std::exp(-d / 1200.0f);

    // Rumble: low noise shaped by a sum of attack/decay swells spread over the strike length.
    Buf rumble = whiteNoise(n, rng);
    const float fc = 70.0f + 360.0f * air;
    ringLowpass(rumble, sr, fc);
    ringLowpass(rumble, sr, fc * 1.5f);
    rmsNormalize(rumble, 1.0f);
    Buf env(n, 0.0f);
    const int swells = 5 + static_cast<int>(rng.uni() * 7.0f);
    const float spread = std::min(0.6f * T, 0.5f + d / 1400.0f);
    for (int s = 0; s < swells; ++s) {
        const float t0 = spread * std::pow(rng.uni(), 1.3f);
        const float att = rng.range(0.03f, 0.15f);
        const float dec = rng.range(0.5f, 1.9f);
        const float a = rng.range(0.4f, 1.0f);
        const float xp = std::log(dec / att) * att * dec / (dec - att); // time of the peak
        const float norm = std::exp(-xp / dec) - std::exp(-xp / att);
        const std::size_t s0 = static_cast<std::size_t>(t0 * sr);
        for (std::size_t k = s0; k < n; ++k) {
            const float x = static_cast<float>(k - s0) / sr;
            if (x > dec * 7.0f) break;
            env[k] += a * (std::exp(-x / dec) - std::exp(-x / att)) / norm;
        }
    }
    const float envPeak = *std::max_element(env.begin(), env.end());
    if (envPeak > 0.0f)
        for (float& v : env) v /= envPeak; // swells overlap: keep the rumble below the crack of a near strike
    const float rollHz = rng.range(6.0f, 12.0f), rollPh = rng.uni() * kTwoPi;
    const float rumbleAmp = 0.55f + 0.45f * air;

    Buf out(n, 0.0f);
    for (std::size_t k = 0; k < n; ++k) {
        const float t = static_cast<float>(k) / sr;
        const float roll = 1.0f + 0.25f * std::sin(kTwoPi * rollHz * t + rollPh);
        const float fadeOut = clamp01((T - t) / 0.5f);
        out[k] = (crack[k] * crackEnv[k] * crackAmp * 3.4f + rumble[k] * env[k] * rumbleAmp * roll) * fadeOut;
    }
    return out;
}

// --------------------------------------------------------------------------------------
// Birds: sparse phrases of chirp syllables with vibrato. Silent at both ends, so it loops cleanly.
Buf birdSound(const GeneratorParams& p, std::size_t n, std::uint64_t seed) {
    const float sr = static_cast<float>(p.sampleRate);
    const float i = clamp01(p.intensity);
    Rng rng(seed);
    const float T = static_cast<float>(n) / sr;
    Buf out(n, 0.0f);

    float t = rng.range(0.3f, 1.0f);
    while (t < T - 1.0f) {
        const float f0 = rng.range(2200.0f, 4800.0f);
        const int syllables = 2 + static_cast<int>(rng.uni() * 5.0f);
        const float sylDur = rng.range(0.04f, 0.12f);
        const float gap = rng.range(0.05f, 0.12f);
        const float glide = rng.range(0.2f, 0.6f) * (rng.uni() < 0.5f ? -1.0f : 1.0f);
        const float vibHz = rng.range(20.0f, 50.0f), vib = rng.range(0.015f, 0.05f);
        const float amp = rng.range(0.35f, 0.9f);
        float st = t;
        for (int s = 0; s < syllables; ++s) {
            if (st + sylDur >= T - 0.05f) break; // never clip a syllable at the loop end
            const std::size_t s0 = static_cast<std::size_t>(st * sr);
            const std::size_t len = static_cast<std::size_t>(sylDur * sr);
            float phase = 0.0f;
            for (std::size_t k = 0; k < len && s0 + k < n; ++k) {
                const float x = static_cast<float>(k) / sr;
                const float u = x / sylDur;
                const float f = f0 * (1.0f + glide * (u - 0.5f)) * (1.0f + vib * std::sin(kTwoPi * vibHz * x));
                phase += kTwoPi * std::min(f, 0.2f * sr) / sr;
                const float w = std::sin(kPi * u);
                out[s0 + k] += amp * w * w * (std::sin(phase) + 0.25f * std::sin(2.0f * phase));
            }
            st += sylDur + gap;
        }
        t = st + (2.0f + 6.0f * rng.uni()) / (0.4f + 1.2f * i);
    }
    return out;
}

// --------------------------------------------------------------------------------------
// Crickets: several insects, each a train of short pulsed chirps on its own carrier.
Buf cricketSound(const GeneratorParams& p, std::size_t n, std::uint64_t seed) {
    const float sr = static_cast<float>(p.sampleRate);
    const float i = clamp01(p.intensity);
    Rng rng(seed);
    const float T = static_cast<float>(n) / sr;
    Buf out(n, 0.0f);

    const int insects = 4 + static_cast<int>(4.0f * i);
    for (int m = 0; m < insects; ++m) {
        const float carrier = std::min(rng.range(3800.0f, 5200.0f), 0.42f * sr);
        const int pulses = 3 + static_cast<int>(rng.uni() * 2.0f);
        const float pulseRate = rng.range(26.0f, 36.0f);
        const int chirps = std::max(1, static_cast<int>(std::lround(T * rng.range(1.2f, 2.0f))));
        const float period = T / static_cast<float>(chirps); // whole chirps per loop -> seamless
        const float offset = rng.uni() * period;
        const float amp = rng.range(0.15f, 0.35f);
        const float pulseLen = rng.range(0.007f, 0.011f);
        for (int c = 0; c < chirps; ++c)
            for (int q = 0; q < pulses; ++q) {
                const float t0 = offset + static_cast<float>(c) * period + static_cast<float>(q) / pulseRate;
                const std::size_t s0 = static_cast<std::size_t>(t0 * sr);
                addWrapped(out, s0, static_cast<std::size_t>(pulseLen * sr), [&](std::size_t k) {
                    const float x = static_cast<float>(k) / sr;
                    const float w = std::sin(kPi * x / pulseLen);
                    return amp * w * w * std::sin(kTwoPi * carrier * x);
                });
            }
    }
    return out;
}

} // namespace

bool synthesizeWorldSound(const GeneratorParams& p, std::vector<float>& out) {
    const std::size_t n = out.size() / p.channels;
    if (n == 0) return false;

    Buf mono[2];
    auto channelFor = [&](unsigned c, auto&& fn) {
        const bool decorrelate = c > 0;
        return fn(p, n, p.seed + (decorrelate ? 0x5A17ULL * c : 0ULL));
    };

    switch (p.type) {
        case GeneratorType::Rain:
        case GeneratorType::Wind:
            // Stereo bed: independent noise per channel gives width.
            for (unsigned c = 0; c < std::min(p.channels, 2u); ++c)
                mono[c] = p.type == GeneratorType::Rain ? channelFor(c, rainChannel) : channelFor(c, windChannel);
            break;
        case GeneratorType::Fire:     mono[0] = fireSound(p, n, p.seed); break;
        case GeneratorType::Water:    mono[0] = waterSound(p, n, p.seed); break;
        case GeneratorType::Thunder:  mono[0] = thunderSound(p, n, p.seed); break;
        case GeneratorType::Birds:    mono[0] = birdSound(p, n, p.seed); break;
        case GeneratorType::Crickets: mono[0] = cricketSound(p, n, p.seed); break;
        default: return false;
    }

    for (std::size_t f = 0; f < n; ++f)
        for (unsigned c = 0; c < p.channels; ++c) {
            const Buf& src = mono[c < 2 && !mono[c].empty() ? c : 0];
            out[f * p.channels + c] = src[f];
        }
    return true;
}

} // namespace fuhgame::audio::detail

#include <fuhgame/audio/synth.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <map>

namespace fuhgame::audio {
namespace {
using fuhglgraphics::io::Json;
constexpr float kTau = 6.28318530718f;

struct Random {
    std::uint64_t state;
    explicit Random(std::uint64_t seed) : state(seed * 0x9E3779B97F4A7C15ull + 0x1234567ull) {}
    float unit() { // 0..1
        std::uint64_t z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return float((z ^ (z >> 31)) >> 40) / float(1u << 24);
    }
    float both() { return 2.f * unit() - 1.f; }
};

/// State variable filter; the cutoff may move all the time.
struct Filter {
    float a = 0.f, b = 0.f, g = 0.f, k = 1.4142f;
    void set(float hertz, float rate, float q = 0.7071f) {
        g = std::tan(kTau * 0.5f * std::clamp(hertz, 15.f, rate * 0.45f) / rate);
        k = 1.f / q;
    }
    float low = 0.f, band = 0.f, high = 0.f;
    void step(float x) {
        const float h = (x - (k + g) * a - b) / (1.f + g * (g + k));
        band = a + g * h;
        low = b + g * band;
        a = band + g * h;
        b = low + g * band;
        high = h;
    }
};

using Samples = std::vector<float>;
std::size_t frames(float seconds, float rate) { return std::size_t(std::max(0.f, seconds) * rate + 0.5f); }

/// Struck body: modes as (share of the pitch, level, share of the decay).
void modes(Samples& out, float rate, float hertz, float life, std::initializer_list<std::array<float, 3>> list, Random& random, float spread) {
    for (const auto& mode : list) {
        const float f = hertz * mode[0] * (1.f + spread * random.both());
        if (f > rate * 0.45f) continue;
        const float step = kTau * f / rate, fade = std::exp(-1.f / (life * mode[2] * rate));
        float phase = kTau * random.unit(), level = mode[1];
        for (auto& sample : out) { sample += level * std::sin(phase); phase += step; level *= fade; if (phase > kTau) phase -= kTau; }
    }
}

struct Vowel { float f[3]; };
Vowel vowelOf(char c) {
    switch (c) {
        case 'e': return {{430.f, 1900.f, 2550.f}};
        case 'i': return {{300.f, 2250.f, 3000.f}};
        case 'o': return {{500.f, 850.f, 2400.f}};
        case 'u': return {{330.f, 700.f, 2300.f}};
        default:  return {{730.f, 1150.f, 2500.f}};
    }
}

/// The bare tone of a layer, before envelope and filters.
Samples source(const SynthLayer& layer, float rate, float pitch, Random& random) {
    Samples out(frames(layer.seconds, rate), 0.f);
    const auto n = out.size();
    const float life = layer.decay > 0.f ? layer.decay : layer.seconds * 0.35f;
    const float first = layer.frequency.at(0.f) * pitch;
    switch (layer.wave) {
    case SynthWave::Noise:
        for (auto& sample : out) sample = random.both();
        return out;
    case SynthWave::Bell:
        modes(out, rate, first, life, {{0.5f, 0.5f, 1.4f}, {1.f, 1.f, 1.f}, {1.19f, 0.6f, 0.8f}, {1.5f, 0.35f, 0.7f}, {2.f, 0.8f, 0.55f}, {2.52f, 0.3f, 0.4f},
                                       {3.01f, 0.28f, 0.3f}, {4.1f, 0.2f, 0.2f}, {5.4f, 0.12f, 0.12f}}, random, 0.0005f);
        return out;
    case SynthWave::Metal:
        modes(out, rate, first, life, {{1.f, 1.f, 1.f}, {1.47f, 0.7f, 0.75f}, {2.09f, 0.5f, 0.55f}, {2.76f, 0.4f, 0.42f}, {3.9f, 0.33f, 0.33f}, {5.3f, 0.28f, 0.26f},
                                       {6.9f, 0.25f, 0.2f}, {8.7f, 0.2f, 0.16f}}, random, 0.015f);
        return out;
    case SynthWave::Wood:
        modes(out, rate, first, life, {{1.f, 1.f, 1.f}, {2.2f, 0.7f, 0.65f}, {4.f, 0.5f, 0.42f}, {6.9f, 0.3f, 0.26f}, {11.3f, 0.15f, 0.14f}}, random, 0.03f);
        for (std::size_t i = 0; i < n; ++i) out[i] += 0.5f * random.both() * std::exp(-float(i) / (0.004f * rate));
        return out;
    case SynthWave::Drum: {
        float phase = 0.f;
        Filter skin;
        skin.set(1800.f, rate);
        for (std::size_t i = 0; i < n; ++i) {
            const float t = float(i) / rate;
            phase += layer.frequency.at(t) * pitch * (1.f + 0.7f * std::exp(-t / 0.03f)) / rate;
            skin.step(random.both());
            out[i] = std::sin(kTau * phase) + 0.35f * std::sin(kTau * phase * 1.59f) * std::exp(-t / (0.5f * life)) + 0.5f * skin.low * std::exp(-t / 0.018f);
        }
        return out;
    }
    case SynthWave::Pluck: { // Karplus-Strong
        const std::size_t period = std::max<std::size_t>(2, std::size_t(rate / std::max(20.f, first)));
        const float part = rate / std::max(20.f, first) - 0.5f - float(period - 1);
        Samples line(period + 2, 0.f);
        float smooth = 0.f;
        for (std::size_t i = 0; i < period; ++i) { smooth += 0.5f * (random.both() - smooth); line[i] = smooth; }
        const std::size_t bridge = std::max<std::size_t>(1, period / 5);
        for (std::size_t i = period; i-- > bridge;) line[i] -= 0.7f * line[i - bridge];
        const float keep = std::pow(0.001f, 1.f / (std::max(0.05f, life * 5.f) * first)); // about silent after five times the decay
        Samples ring(period + 2, 0.f);
        const std::size_t size = ring.size();
        for (std::size_t i = 0; i < n; ++i) {
            const auto past = [&](std::size_t back) { return i >= back ? ring[(i - back) % size] : 0.f; };
            const float a = past(period - 1), b = past(period), c = past(period + 1);
            const float echo = 0.5f * ((1.f - part) * (a + b) + part * (b + c));
            const float value = (i < period ? line[i] : 0.f) + keep * echo;
            ring[i % size] = value;
            out[i] = value * 1.6f;
        }
        return out;
    }
    case SynthWave::Grains:
        for (int g = 0; g < layer.count; ++g) { // dense at first, then single ones
            const float u = random.unit(), at = layer.seconds * u * u, level = (0.2f + 0.8f * random.unit()) * (1.f - 0.6f * u * u);
            const float f = first * std::exp(1.1f * random.both()), step = kTau * f / rate, fade = std::exp(-1.f / (0.016f * rate));
            float phase = 0.f, now = level;
            for (std::size_t i = frames(at, rate), end = std::min(n, i + frames(0.09f, rate)); i < end; ++i) {
                out[i] += now * (std::sin(phase) + 0.5f * std::sin(phase * 1.7f) + 0.25f * random.both());
                phase += step;
                now *= fade;
            }
        }
        return out;
    case SynthWave::Voice: {
        float phase = random.unit(), jitter = 0.f, wanted = 0.f;
        bool odd = false;
        Filter throat[3], air, dark;
        air.set(1500.f, rate, 0.4f);
        dark.set(2600.f, rate);
        const auto count = float(layer.vowels.size());
        for (std::size_t i = 0; i < n; ++i) {
            const float t = float(i) / rate;
            if (i % 1200 == 0) wanted = random.both();
            jitter += (wanted - jitter) * 0.002f;
            if (i % 32 == 0) {
                const float along = std::clamp(t / layer.seconds * count - 0.5f, 0.f, count - 1.f);
                const auto now = std::size_t(along);
                const Vowel a = vowelOf(layer.vowels[now]), b = vowelOf(layer.vowels[std::min(now + 1, layer.vowels.size() - 1)]);
                for (int k = 0; k < 3; ++k) throat[k].set(a.f[k] + (b.f[k] - a.f[k]) * (along - float(now)), rate, k == 0 ? 4.f : 7.f);
            }
            const float sway = layer.vibrato * std::sin(kTau * layer.vibratoHz * t) * std::min(1.f, t / 0.3f);
            phase += layer.frequency.at(t) * pitch * (1.f + 0.06f * layer.rough * jitter + sway) / rate;
            if (phase >= 1.f) { phase -= 1.f; odd = !odd; }
            air.step(random.both());
            dark.step((1.f - 2.f * phase) * (odd ? 1.f - 0.75f * layer.rough : 1.f));
            const float raw = dark.low + 1.5f * layer.breath * air.band;
            float sum = 0.05f * raw;
            for (int k = 0; k < 3; ++k) { throat[k].step(raw); sum += throat[k].band * (k == 0 ? 0.5f : k == 1 ? 0.22f : 0.1f); }
            out[i] = sum;
        }
        return out;
    }
    default: break;
    }
    // Pitched waves, band-limited by polyBLEP (saw, square) or by leaving out partials (sine).
    const float detuned = layer.voices > 1 ? layer.detune : 0.f;
    for (int voice = 0; voice < layer.voices; ++voice) {
        const float off = 1.f + detuned * (layer.voices > 1 ? 2.f * float(voice) / float(layer.voices - 1) - 1.f : 0.f);
        const float swing = kTau * random.unit();
        double phase = random.unit();
        if (layer.voices == 1) phase = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            const float t = float(i) / rate;
            const float sway = layer.vibrato > 0.f ? layer.vibrato * std::sin(kTau * layer.vibratoHz * t + swing) * std::min(1.f, t / 0.35f) : 0.f;
            const float f = layer.frequency.at(t) * pitch * off * (1.f + sway), step = f / rate;
            const float p = float(phase);
            const auto blep = [step](float x) {
                if (x < step) { x /= step; return x + x - x * x - 1.f; }
                if (x > 1.f - step) { x = (x - 1.f) / step; return x * x + x + x + 1.f; }
                return 0.f;
            };
            float value = 0.f;
            if (layer.wave == SynthWave::Saw) value = 2.f * p - 1.f - blep(p);
            else if (layer.wave == SynthWave::Square) { const float half = p < 0.5f ? p + 0.5f : p - 0.5f; value = (p < 0.5f ? 1.f : -1.f) + blep(p) - blep(half); }
            else if (layer.wave == SynthWave::Triangle) value = 4.f * std::fabs(p - 0.5f) - 1.f;
            else if (layer.harmonics.empty()) value = std::sin(kTau * p);
            else for (std::size_t k = 0; k < layer.harmonics.size() && f * float(k + 1) < rate * 0.45f; ++k) value += layer.harmonics[k] * std::sin(kTau * float(std::fmod(phase * double(k + 1), 1.0)));
            out[i] += value / std::sqrt(float(layer.voices));
            phase += step;
            phase -= std::floor(phase);
        }
    }
    return out;
}

Samples play(const SynthLayer& layer, float rate, float pitch, Random& random) {
    auto out = source(layer, rate, pitch, random);
    const bool struck = layer.wave == SynthWave::Bell || layer.wave == SynthWave::Metal || layer.wave == SynthWave::Wood || layer.wave == SynthWave::Pluck || layer.wave == SynthWave::Grains;
    Filter low[2], high;
    const float total = float(out.size()) / rate;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = float(i) / rate;
        if (i % 32 == 0) {
            if (!layer.lowpass.empty()) for (auto& filter : low) filter.set(layer.lowpass.at(t), rate, 0.6f);
            if (!layer.highpass.empty()) high.set(layer.highpass.at(t), rate);
        }
        float value = out[i];
        if (!layer.lowpass.empty()) { low[0].step(value); low[1].step(low[0].low); value = low[1].low; }
        if (!layer.highpass.empty()) { high.step(value); value = high.high; }
        float level = layer.gain * std::min(1.f, layer.attack > 0.f ? t / layer.attack : 1.f) * std::min(1.f, (total - t) / std::max(0.002f, layer.release));
        if (layer.decay > 0.f && !struck) level *= std::exp(-t / layer.decay);
        if (!layer.envelope.empty()) level *= layer.envelope.at(t);
        if (layer.tremolo > 0.f) level *= 1.f - layer.tremolo * (0.5f - 0.5f * std::cos(kTau * layer.tremoloHz * t));
        value = layer.drive > 0.f ? std::tanh(value * (1.f + layer.drive)) / std::tanh(1.f + layer.drive) : value;
        out[i] = value * level;
    }
    return out;
}

void add(Samples& stereo, const Samples& sound, float start, float rate, float gain, float pan) {
    const auto at = frames(start, rate);
    const float left = gain * std::min(1.f, 1.f - pan), right = gain * std::min(1.f, 1.f + pan);
    for (std::size_t i = 0; i < sound.size() && 2 * (at + i) + 1 < stereo.size(); ++i) {
        stereo[2 * (at + i)] += sound[i] * left;
        stereo[2 * (at + i) + 1] += sound[i] * right;
    }
}

/// Eight combs and four allpasses per side (Schroeder/Moorer).
void addReverb(const Samples& send, Samples& output, const SynthReverb& settings, float rate) {
    static constexpr int combs[8] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617}, passes[4] = {556, 441, 341, 225};
    const float smooth = 1.f - std::exp(-kTau * std::min(settings.damp, rate * 0.45f) / rate);
    for (std::size_t side = 0; side < 2; ++side) {
        Samples wet(send.size() / 2, 0.f);
        for (const int length : combs) {
            const auto size = std::size_t(float(length + int(side) * 23) * rate / 44100.f);
            const float keep = std::pow(0.001f, float(size) / (settings.seconds * rate));
            Samples line(size, 0.f);
            float dull = 0.f;
            for (std::size_t i = 0; i < wet.size(); ++i) {
                float& slot = line[i % size];
                wet[i] += slot;
                dull += smooth * (slot - dull);
                slot = send[2 * i + side] * 0.7f + send[2 * i + 1 - side] * 0.3f + dull * keep;
            }
        }
        for (const int length : passes) {
            const auto size = std::size_t(float(length + int(side) * 23) * rate / 44100.f);
            Samples line(size, 0.f);
            for (std::size_t i = 0; i < wet.size(); ++i) {
                float& slot = line[i % size];
                const float out = slot - wet[i];
                slot = wet[i] + 0.5f * slot;
                wet[i] = out;
            }
        }
        for (std::size_t i = 0; i < wet.size(); ++i) output[2 * i + side] += wet[i] * 0.11f * settings.wet;
    }
}

/// Brings the loudest sample to `peak`; a silent sound stays silent.
void normalize(Samples& samples, float peak) {
    float top = 0.f;
    for (const float v : samples) top = std::max(top, std::fabs(v));
    if (top > 1e-6f) for (auto& v : samples) v *= peak / top;
}

/// Folds everything past `length` frames back to the start, so that the loop has no gap.
void wrap(Samples& stereo, std::size_t length) {
    for (std::size_t i = 2 * length; i < stereo.size(); ++i) stereo[i % (2 * length)] += stereo[i];
    stereo.resize(2 * length);
}

// ---- Reading recipes ----
bool fail(std::string& error, const std::string& message) { error = message; return false; }

struct Reader {
    const Json& json;
    std::string where;
    std::string& error;
    bool ok = true;
    void stop(const std::string& message) { if (ok) error = where + ": " + message; ok = false; }
    void known(std::initializer_list<const char*> names) {
        if (json.type != Json::Type::Object) { stop("must be an object"); return; }
        for (const auto& field : json.obj)
            if (std::none_of(names.begin(), names.end(), [&](const char* name) { return field.first == name; })) {
                std::string all;
                for (const char* name : names) all += std::string(all.empty() ? "" : ", ") + name;
                stop("unknown field " + field.first + " (known: " + all + ")");
                return;
            }
    }
    template <class T> void number(const char* name, T& value, double low, double high) {
        if (!ok || !json.contains(name)) return;
        const auto& field = json.at(name);
        if (!field.isNumber() || !(field.number >= low && field.number <= high)) {
            const auto text = [](double v) { std::string s = std::to_string(v); s.erase(s.find_last_not_of('0') + 1); if (s.back() == '.') s.pop_back(); return s; };
            stop(std::string(name) + " must be " + text(low) + " .. " + text(high));
        } else value = T(field.number);
    }
    void curve(const char* name, SynthCurve& value, double low, double high) {
        if (!ok || !json.contains(name)) return;
        const auto& field = json.at(name);
        const auto good = [&](const Json& v) { return v.isNumber() && v.number >= low && v.number <= high; };
        SynthCurve read;
        if (good(field)) read.points = {{0.f, float(field.number)}};
        else if (field.isArray() && !field.arr.empty() && field.arr.size() <= 32)
            for (const auto& point : field.arr) {
                if (!point.isArray() || point.arr.size() != 2 || !point.arr[0].isNumber() || point.arr[0].number < 0.0 || !good(point.arr[1]) ||
                    (!read.points.empty() && float(point.arr[0].number) < read.points.back().first)) { read.points.clear(); break; }
                read.points.emplace_back(float(point.arr[0].number), float(point.arr[1].number));
            }
        if (read.empty()) stop(std::string(name) + " must be a number " + std::to_string(int(low)) + " .. " + std::to_string(int(high)) + " or a list of [seconds, value] in order of time");
        else value = std::move(read);
    }
    /// "vibrato": [hertz, depth]
    void sway(const char* name, float& hertz, float& depth, double most) {
        if (!ok || !json.contains(name)) return;
        const auto& field = json.at(name);
        if (!field.isArray() || field.arr.size() != 2 || !field.arr[0].isNumber() || !field.arr[1].isNumber() || !(field.arr[0].number > 0.0 && field.arr[0].number <= 100.0) ||
            !(field.arr[1].number >= 0.0 && field.arr[1].number <= most)) { stop(std::string(name) + " must be [hertz up to 100, depth up to " + std::to_string(most) + "]"); return; }
        hertz = float(field.arr[0].number);
        depth = float(field.arr[1].number);
    }
    std::string text(const char* name, std::string fallback) {
        if (!ok || !json.contains(name)) return fallback;
        if (!json.at(name).isString()) { stop(std::string(name) + " must be text"); return fallback; }
        return json.at(name).str;
    }
    void reverb(SynthReverb& value) {
        if (!ok || !json.contains("reverb")) return;
        Reader inner{json.at("reverb"), where + ", reverb", error};
        inner.known({"wet", "seconds", "damp"});
        inner.number("wet", value.wet, 0.0, 2.0);
        inner.number("seconds", value.seconds, 0.1, 8.0);
        inner.number("damp", value.damp, 200.0, 16000.0);
        ok = ok && inner.ok;
    }
};

const std::map<std::string, SynthWave>& waveNames() {
    static const std::map<std::string, SynthWave> names{{"sine", SynthWave::Sine}, {"triangle", SynthWave::Triangle}, {"saw", SynthWave::Saw}, {"square", SynthWave::Square},
        {"noise", SynthWave::Noise}, {"pluck", SynthWave::Pluck}, {"bell", SynthWave::Bell}, {"metal", SynthWave::Metal}, {"wood", SynthWave::Wood},
        {"drum", SynthWave::Drum}, {"voice", SynthWave::Voice}, {"grains", SynthWave::Grains}};
    return names;
}

/// "d4", "bb3", "f#5" as a MIDI number; false for anything else.
bool pitchOf(const std::string& name, int& pitch) {
    static constexpr int steps[7] = {9, 11, 0, 2, 4, 5, 7}; // a .. g
    if (name.size() < 2 || name.size() > 4 || name[0] < 'a' || name[0] > 'g') return false;
    int value = steps[name[0] - 'a'];
    std::size_t i = 1;
    for (; i + 1 < name.size(); ++i) {
        if (name[i] == '#') ++value;
        else if (name[i] == 'b') --value;
        else return false;
    }
    if (name[i] < '0' || name[i] > '8') return false;
    pitch = value + 12 * (name[i] - '0' + 1);
    return true;
}

/// The layers of one note of an instrument; the caller sets pitch and length.
struct Instrument { std::vector<SynthLayer> layers; float ring = 0.f; bool drum = false; }; ///< ring: seconds it sounds on

SynthLayer layerOf(SynthWave wave, float gain, float attack, float decay, float release) {
    SynthLayer layer;
    layer.wave = wave; layer.gain = gain; layer.attack = attack; layer.decay = decay; layer.release = release;
    return layer;
}

const std::map<std::string, Instrument>& instruments() {
    static const std::map<std::string, Instrument> all = [] {
        std::map<std::string, Instrument> made;
        const auto curve = [](float value) { return SynthCurve{{{0.f, value}}}; };
        made["lute"] = {{layerOf(SynthWave::Pluck, 0.9f, 0.f, 0.5f, 0.15f)}, 1.6f};
        made["harp"] = {{layerOf(SynthWave::Pluck, 0.8f, 0.f, 0.9f, 0.3f)}, 2.5f};
        made["bass"] = {{layerOf(SynthWave::Pluck, 1.2f, 0.f, 0.45f, 0.1f)}, 0.8f};
        made["bass"].layers[0].lowpass = curve(700.f);
        auto flute = layerOf(SynthWave::Sine, 0.45f, 0.04f, 0.f, 0.09f);
        flute.harmonics = {1.f, 0.18f, 0.1f, 0.03f};
        flute.vibrato = 0.005f;
        auto breath = layerOf(SynthWave::Noise, 0.12f, 0.01f, 0.05f, 0.05f);
        breath.highpass = curve(1200.f); breath.lowpass = curve(5000.f);
        made["flute"] = {{flute, breath}, 0.05f};
        auto strings = layerOf(SynthWave::Saw, 0.32f, 0.18f, 0.f, 0.35f);
        strings.voices = 5; strings.detune = 0.004f; strings.vibrato = 0.003f; strings.lowpass = curve(2200.f);
        made["strings"] = {{strings}, 0.3f};
        auto bow = strings;
        bow.attack = 0.02f; bow.release = 0.07f; bow.voices = 3; bow.lowpass = curve(1600.f);
        made["bow"] = {{bow}, 0.f}; // short, for driving figures
        auto choir = layerOf(SynthWave::Voice, 0.9f, 0.35f, 0.f, 0.5f);
        choir.vowels = "o"; choir.rough = 0.05f; choir.breath = 0.12f; choir.vibrato = 0.006f; choir.vibratoHz = 5.2f;
        made["choir"] = {{choir, choir}, 0.4f};
        made["choir"].layers[1].vowels = "a"; made["choir"].layers[1].vibratoHz = 4.7f; made["choir"].layers[1].gain = 0.5f;
        auto horn = layerOf(SynthWave::Saw, 0.5f, 0.06f, 0.f, 0.12f);
        horn.voices = 2; horn.detune = 0.0015f; horn.lowpass = SynthCurve{{{0.f, 400.f}, {0.12f, 1700.f}, {0.6f, 1300.f}}}; horn.drive = 0.5f;
        made["horn"] = {{horn}, 0.06f};
        auto organ = layerOf(SynthWave::Sine, 0.35f, 0.02f, 0.f, 0.06f);
        organ.harmonics = {1.f, 0.6f, 0.4f, 0.3f, 0.1f, 0.12f, 0.05f, 0.1f};
        made["organ"] = {{organ}, 0.03f};
        auto lead = layerOf(SynthWave::Square, 0.3f, 0.005f, 0.f, 0.04f);
        lead.lowpass = curve(3500.f); lead.vibrato = 0.004f;
        made["lead"] = {{lead}, 0.02f};
        made["bell"] = {{layerOf(SynthWave::Bell, 0.35f, 0.f, 1.2f, 0.3f)}, 3.f};
        auto drum = layerOf(SynthWave::Drum, 1.f, 0.f, 0.2f, 0.1f);
        drum.drive = 0.4f;
        made["drum"] = {{drum}, 0.7f, true};
        auto snare = layerOf(SynthWave::Noise, 0.6f, 0.f, 0.07f, 0.03f);
        snare.highpass = curve(900.f);
        made["snare"] = {{snare, layerOf(SynthWave::Drum, 0.5f, 0.f, 0.06f, 0.05f)}, 0.3f, true};
        auto shaker = layerOf(SynthWave::Noise, 0.3f, 0.012f, 0.03f, 0.02f);
        shaker.highpass = curve(4000.f);
        made["shaker"] = {{shaker}, 0.12f, true};
        made["tick"] = {{layerOf(SynthWave::Wood, 0.6f, 0.f, 0.03f, 0.02f)}, 0.15f, true};
        return made;
    }();
    return all;
}

/// "d4:1 f4+a4:2 r:1 x": pitches joined by + sound together, r rests, x is a drum's own pitch; the number is the length in beats.
bool parseNotes(const std::string& text, int own, std::vector<MusicNote>& output, float& end, std::string& problem) {
    float beat = 0.f;
    std::size_t at = 0;
    while (at < text.size()) {
        if (text[at] == ' ' || text[at] == '\n' || text[at] == '|') { ++at; continue; }
        std::size_t stop = text.find_first_of(" \n|", at);
        if (stop == std::string::npos) stop = text.size();
        const std::string word = text.substr(at, stop - at);
        at = stop;
        const auto colon = word.find(':');
        float beats = 1.f;
        if (colon != std::string::npos) {
            char* rest = nullptr;
            const std::string length = word.substr(colon + 1);
            beats = std::strtof(length.c_str(), &rest);
            if (length.empty() || *rest != '\0' || !(beats >= 0.05f && beats <= 64.f)) { problem = "length of " + word + " must be 0.05 .. 64 beats"; return false; }
        }
        std::string names = word.substr(0, colon);
        while (names != "r") {
            const auto plus = names.find('+');
            MusicNote note{beat, beats, own};
            const auto name = names.substr(0, plus);
            if (name != "x" && !pitchOf(name, note.pitch)) { problem = "note " + word + " must be like d4:1, bb3:0.5, f4+a4:2, x:1 or r:1"; return false; }
            output.push_back(note);
            if (plus == std::string::npos) break;
            names = names.substr(plus + 1);
        }
        beat += beats;
    }
    end = beat;
    return true;
}
} // namespace

float SynthCurve::at(float seconds) const noexcept {
    if (points.empty()) return 0.f;
    if (seconds <= points.front().first) return points.front().second;
    for (std::size_t i = 1; i < points.size(); ++i)
        if (seconds < points[i].first) {
            const auto &a = points[i - 1], &b = points[i];
            return a.second + (b.second - a.second) * (seconds - a.first) / (b.first - a.first);
        }
    return points.back().second;
}

float SynthCurve::highest() const noexcept {
    float top = 0.f;
    for (const auto& point : points) top = std::max(top, point.second);
    return top;
}

const std::vector<std::string>& musicInstruments() {
    static const std::vector<std::string> names = [] {
        std::vector<std::string> all;
        for (const auto& entry : instruments()) all.push_back(entry.first);
        return all;
    }();
    return names;
}

bool parseSynth(const Json& recipe, SynthRecipe& output, std::string& error) {
    SynthRecipe read;
    Reader top{recipe, "recipe", error};
    top.known({"type", "about", "seconds", "peak", "loop", "seed", "reverb", "layers"});
    top.number("seconds", read.seconds, 0.02, 30.0);
    top.number("peak", read.peak, 0.01, 1.0);
    top.number("seed", read.seed, 0.0, 4294967295.0);
    top.reverb(read.reverb);
    if (top.ok && recipe.contains("loop")) {
        if (recipe.at("loop").type != Json::Type::Bool) top.stop("loop must be true or false");
        else read.loop = recipe.at("loop").boolean;
    }
    if (top.ok && (!recipe.contains("layers") || !recipe.at("layers").isArray() || recipe.at("layers").arr.empty() || recipe.at("layers").arr.size() > 32))
        top.stop("layers must be a list of 1 .. 32 layers");
    if (!top.ok) return false;
    double work = 0.0;
    for (std::size_t i = 0; i < recipe.at("layers").arr.size(); ++i) {
        const auto& json = recipe.at("layers").arr[i];
        SynthLayer layer;
        Reader in{json, "layer " + std::to_string(i + 1), error};
        in.known({"wave", "at", "seconds", "gain", "pan", "frequency", "envelope", "lowpass", "highpass", "attack", "decay", "release", "harmonics", "vibrato", "tremolo",
                  "voices", "detune", "drive", "repeat", "every", "vary", "vowels", "rough", "breath", "count"});
        const auto wave = in.text("wave", "sine");
        if (in.ok && !waveNames().count(wave)) in.stop("wave must be sine, triangle, saw, square, noise, pluck, bell, metal, wood, drum, voice or grains");
        if (!in.ok) return false;
        layer.wave = waveNames().at(wave);
        layer.seconds = std::max(0.02f, read.seconds);
        in.number("at", layer.start, 0.0, 30.0);
        if (in.ok) layer.seconds = std::max(0.02f, read.seconds - layer.start);
        in.number("seconds", layer.seconds, 0.005, 30.0);
        in.number("gain", layer.gain, 0.0, 4.0);
        in.number("pan", layer.pan, -1.0, 1.0);
        in.curve("frequency", layer.frequency, 10.0, 16000.0);
        in.curve("envelope", layer.envelope, 0.0, 4.0);
        in.curve("lowpass", layer.lowpass, 20.0, 20000.0);
        in.curve("highpass", layer.highpass, 20.0, 20000.0);
        in.number("attack", layer.attack, 0.0, 10.0);
        in.number("decay", layer.decay, 0.0, 20.0);
        in.number("release", layer.release, 0.0, 10.0);
        in.sway("vibrato", layer.vibratoHz, layer.vibrato, 0.5);
        in.sway("tremolo", layer.tremoloHz, layer.tremolo, 1.0);
        in.number("voices", layer.voices, 1.0, 8.0);
        in.number("detune", layer.detune, 0.0, 0.2);
        in.number("drive", layer.drive, 0.0, 10.0);
        in.number("repeat", layer.repeat, 1.0, 64.0);
        in.number("every", layer.every, 0.01, 10.0);
        in.number("vary", layer.vary, 0.0, 1.0);
        in.number("rough", layer.rough, 0.0, 1.0);
        in.number("breath", layer.breath, 0.0, 2.0);
        in.number("count", layer.count, 1.0, 500.0);
        layer.vowels = in.text("vowels", layer.vowels);
        if (in.ok && (layer.vowels.empty() || layer.vowels.size() > 12 || layer.vowels.find_first_not_of("aeiou") != std::string::npos)) in.stop("vowels must be 1 .. 12 of the letters a e i o u");
        if (in.ok && json.contains("harmonics")) {
            const auto& list = json.at("harmonics");
            if (!list.isArray() || list.arr.empty() || list.arr.size() > 32) in.stop("harmonics must be a list of 1 .. 32 levels");
            else for (const auto& level : list.arr) {
                if (!level.isNumber() || !(std::fabs(level.number) <= 4.0)) { in.stop("harmonics must be levels -4 .. 4"); break; }
                layer.harmonics.push_back(float(level.number));
            }
        }
        if (!in.ok) return false;
        work += double(layer.seconds) * layer.repeat * layer.voices;
        read.layers.push_back(std::move(layer));
    }
    if (work > 600.0) return fail(error, "recipe: too much to render (seconds x repeat x voices over all layers is above 600)");
    output = std::move(read);
    error.clear();
    return true;
}

bool parseMusic(const Json& recipe, MusicRecipe& output, std::string& error) {
    MusicRecipe read;
    Reader top{recipe, "recipe", error};
    top.known({"type", "about", "bpm", "beats", "peak", "seed", "reverb", "tracks"});
    top.number("bpm", read.bpm, 20.0, 300.0);
    top.number("beats", read.beats, 1.0, 1024.0);
    top.number("peak", read.peak, 0.01, 1.0);
    top.number("seed", read.seed, 0.0, 4294967295.0);
    top.reverb(read.reverb);
    if (top.ok && read.beats * 60.f / read.bpm > 180.f) top.stop("at most 180 seconds (beats x 60 / bpm)");
    if (top.ok && (!recipe.contains("tracks") || !recipe.at("tracks").isArray() || recipe.at("tracks").arr.empty() || recipe.at("tracks").arr.size() > 16))
        top.stop("tracks must be a list of 1 .. 16 tracks");
    if (!top.ok) return false;
    std::size_t total = 0;
    for (std::size_t i = 0; i < recipe.at("tracks").arr.size(); ++i) {
        const auto& json = recipe.at("tracks").arr[i];
        MusicTrack track;
        Reader in{json, "track " + std::to_string(i + 1), error};
        in.known({"instrument", "notes", "at", "repeat", "transpose", "gain", "pan", "reverb", "lowpass"});
        track.instrument = in.text("instrument", track.instrument);
        const auto found = instruments().find(track.instrument);
        if (in.ok && found == instruments().end()) {
            std::string all;
            for (const auto& name : musicInstruments()) all += (all.empty() ? "" : ", ") + name;
            in.stop("instrument must be one of " + all);
        }
        float at = 0.f;
        int repeat = 1, transpose = 0;
        in.number("at", at, 0.0, 1024.0);
        in.number("repeat", repeat, 1.0, 256.0);
        in.number("transpose", transpose, -48.0, 48.0);
        in.number("gain", track.gain, 0.0, 4.0);
        in.number("pan", track.pan, -1.0, 1.0);
        in.number("reverb", track.reverb, 0.0, 2.0);
        in.curve("lowpass", track.lowpass, 20.0, 20000.0);
        const auto text = in.text("notes", "");
        if (!in.ok) return false;
        std::vector<MusicNote> once;
        float length = 0.f;
        std::string problem;
        const int own = track.instrument == "drum" ? 38 : track.instrument == "snare" ? 55 : 72; // x
        if (!parseNotes(text, own, once, length, problem)) { in.stop(problem); return false; }
        if (once.empty()) { in.stop("notes is empty"); return false; }
        for (int r = 0; r < repeat; ++r)
            for (auto note : once) {
                note.beat += at + float(r) * length;
                note.pitch = std::clamp(note.pitch + transpose, 12, 120);
                if (note.beat >= read.beats - 1e-3f) continue;
                track.notes.push_back(note);
            }
        total += track.notes.size();
        if (total > 6000) { in.stop("more than 6000 notes in all"); return false; }
        read.tracks.push_back(std::move(track));
    }
    output = std::move(read);
    error.clear();
    return true;
}

Sound renderSynth(const SynthRecipe& recipe, unsigned sampleRate) {
    const float rate = float(sampleRate);
    const auto length = std::max<std::size_t>(1, frames(recipe.seconds, rate));
    const float tail = recipe.reverb.wet > 0.f ? recipe.reverb.seconds : 0.f;
    Samples stereo(2 * (length + frames(recipe.loop ? recipe.seconds : 0.f, rate) + frames(tail, rate)), 0.f);
    Random random(recipe.seed);
    bool sided = recipe.reverb.wet > 0.f;
    for (const auto& layer : recipe.layers) {
        sided = sided || layer.pan != 0.f;
        for (int r = 0; r < layer.repeat; ++r) {
            const float pitch = 1.f + 0.25f * layer.vary * random.both(), level = 1.f - 0.6f * layer.vary * random.unit();
            const float at = layer.start + float(r) * layer.every * (1.f + (r ? 0.3f * layer.vary * random.both() : 0.f));
            add(stereo, play(layer, rate, pitch, random), at, rate, level, layer.pan);
        }
    }
    if (recipe.reverb.wet > 0.f) addReverb(Samples(stereo), stereo, recipe.reverb, rate);
    if (recipe.loop) wrap(stereo, length);
    normalize(stereo, recipe.peak);
    if (!recipe.loop && tail > 0.f) { // no silence behind the reverb
        std::size_t end = stereo.size() / 2;
        while (end > length && std::fabs(stereo[2 * end - 2]) < 0.002f && std::fabs(stereo[2 * end - 1]) < 0.002f) --end;
        stereo.resize(2 * end);
    }
    Sound sound;
    sound.sampleRate = sampleRate;
    if (sided) { sound.channels = 2; sound.samples = std::move(stereo); return sound; }
    sound.channels = 1;
    sound.samples.resize(stereo.size() / 2);
    for (std::size_t i = 0; i < sound.samples.size(); ++i) sound.samples[i] = stereo[2 * i];
    return sound;
}

Sound renderMusic(const MusicRecipe& recipe, unsigned sampleRate) {
    const float rate = float(sampleRate), beat = 60.f / recipe.bpm;
    const auto length = std::max<std::size_t>(1, frames(recipe.beats * beat, rate));
    Samples dry(2 * (length + frames(std::max(4.f, recipe.reverb.seconds * 1.2f) + 4.f, rate)), 0.f), send(dry.size(), 0.f);
    Random random(recipe.seed);
    for (const auto& track : recipe.tracks) {
        const auto& instrument = instruments().at(track.instrument);
        for (const auto& note : track.notes) {
            const float hertz = 440.f * std::pow(2.f, float(note.pitch - 69) / 12.f);
            const float level = track.gain * (0.88f + 0.12f * random.unit()), at = std::max(0.f, note.beat * beat + 0.008f * random.both());
            for (auto layer : instrument.layers) {
                layer.seconds = instrument.drum ? instrument.ring : std::min(20.f, note.beats * beat + instrument.ring);
                layer.frequency.points = {{0.f, hertz}};
                if (!track.lowpass.empty()) layer.lowpass = track.lowpass;
                const auto sound = play(layer, rate, 1.f, random);
                add(dry, sound, at, rate, level, track.pan);
                if (recipe.reverb.wet > 0.f && track.reverb > 0.f) add(send, sound, at, rate, level * track.reverb, track.pan);
            }
        }
    }
    if (recipe.reverb.wet > 0.f) addReverb(send, dry, recipe.reverb, rate);
    wrap(dry, length);
    normalize(dry, 1.1f);
    for (auto& v : dry) v = std::tanh(v);
    normalize(dry, recipe.peak);
    Sound sound;
    sound.sampleRate = sampleRate;
    sound.channels = 2;
    sound.samples = std::move(dry);
    return sound;
}

SoundReport measureSound(const Sound& sound) {
    SoundReport report;
    if (sound.samples.empty() || sound.channels == 0 || sound.sampleRate == 0) return report;
    const auto n = sound.samples.size() / sound.channels;
    const float rate = float(sound.sampleRate);
    Samples mono(n, 0.f);
    for (std::size_t i = 0; i < n; ++i) {
        for (unsigned c = 0; c < sound.channels; ++c) {
            const float v = sound.samples[i * sound.channels + c];
            mono[i] += v / float(sound.channels);
            report.peak = std::max(report.peak, std::fabs(v));
        }
    }
    report.seconds = float(n) / rate;
    double energy = 1e-12, slope = 0.0, bands[3] = {1e-12, 0.0, 0.0};
    Filter low, high;
    low.set(250.f, rate);
    high.set(2500.f, rate);
    std::vector<double> parts(10, 0.0), sizes(10, 0.0);
    const float quiet = report.peak * 0.01f;
    std::size_t first = n, last = 0;
    double window = 0.0, loudest = 0.0;
    const std::size_t span = std::min(n, frames(0.4f, rate));
    for (std::size_t i = 0; i < n; ++i) {
        const double v = mono[i], d = i ? double(mono[i]) - mono[i - 1] : 0.0;
        energy += v * v;
        slope += d * d;
        low.step(mono[i]);
        high.step(mono[i]);
        const float middle = mono[i] - low.low - high.high;
        bands[0] += double(low.low) * low.low;
        bands[1] += double(middle) * middle;
        bands[2] += double(high.high) * high.high;
        const auto part = std::min<std::size_t>(9, i * 10 / n);
        parts[part] += v * v;
        sizes[part] += 1.0;
        if (std::fabs(mono[i]) > quiet) { first = std::min(first, i); last = i; }
        window += v * v - (i >= span ? double(mono[i - span]) * mono[i - span] : 0.0);
        loudest = std::max(loudest, window);
    }
    report.loudness = 10.f * float(std::log10(loudest / double(std::max<std::size_t>(1, span)) + 1e-10));
    report.brightness = rate / 3.14159265f * std::asin(std::min(1.f, 0.5f * float(std::sqrt(slope / energy))));
    const double sum = bands[0] + bands[1] + bands[2];
    report.low = float(bands[0] / sum);
    report.middle = float(bands[1] / sum);
    report.high = float(bands[2] / sum);
    report.silentStart = first < n ? float(first) / rate : report.seconds;
    report.silentEnd = first < n ? float(n - 1 - last) / rate : 0.f;
    report.seam = std::fabs(mono.front() - mono.back());
    double top = 1e-12;
    for (std::size_t i = 0; i < 10; ++i) { parts[i] = std::sqrt(parts[i] / std::max(1.0, sizes[i])); top = std::max(top, parts[i]); }
    for (const double part : parts) report.course.push_back(float(part / top));
    return report;
}

} // namespace fuhgame::audio

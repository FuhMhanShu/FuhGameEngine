#include <fuhgame/audio/world_soundscape.hpp>

#include <fuhgame/audio/sound_generator.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::audio {

namespace {

constexpr float kHalfPi = 1.57079632679489661923f;
constexpr std::size_t kMaxPendingThunder = 8;

float clamp01(float v) { return std::min(1.0f, std::max(0.0f, v)); }
float smooth(float a, float b, float v) {
    const float t = clamp01((v - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}

/// splitmix64 finaliser: a stable [0, 1) value per input, identical on every platform.
float hash01(std::uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    x ^= x >> 31;
    return static_cast<float>(x >> 40) / 16777216.0f;
}

float rmsOf(const Sound& s) {
    if (s.samples.empty()) return 0.0f;
    double sum = 0.0;
    for (float v : s.samples) sum += static_cast<double>(v) * v;
    return static_cast<float>(std::sqrt(sum / static_cast<double>(s.samples.size())));
}

float distance(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

} // namespace

WorldSoundscape::WorldSoundscape(AudioEngine& engine, const WorldSoundscapeConfig& config)
    : engine_(engine), cfg_(config) {}

WorldSoundscape::~WorldSoundscape() {
    if (built_) stopAll();
}

AudioEngine::SoundId WorldSoundscape::addSound(Sound sound, float& baseGain) {
    const float rms = rmsOf(sound);
    // Match every sound to the same perceived level; peaks are normalised to 0.8, so at most x1.25.
    baseGain = rms > 1e-6f ? std::min(1.25f, cfg_.targetRms / rms) : 1.0f;
    return engine_.addSound(std::move(sound));
}

bool WorldSoundscape::build() {
    if (built_) return false;
    const unsigned sr = cfg_.sampleRate;
    const std::uint64_t seed = cfg_.seed;

    rainLight_.id = addSound(SoundGenerator::rain(0.30f, 4.0f, seed + 1, sr), rainLight_.base);
    rainHeavy_.id = addSound(SoundGenerator::rain(1.00f, 4.0f, seed + 2, sr), rainHeavy_.base);
    wind_.id = addSound(SoundGenerator::wind(0.60f, 6.0f, seed + 3, sr), wind_.base);
    fireIds_[0] = addSound(SoundGenerator::fire(0.25f, 4.0f, seed + 4, sr), fireBase_[0]);
    fireIds_[1] = addSound(SoundGenerator::fire(0.90f, 4.0f, seed + 5, sr), fireBase_[1]);
    waterIds_[0] = addSound(SoundGenerator::water(0.20f, 4.0f, seed + 6, sr), waterBase_[0]);
    waterIds_[1] = addSound(SoundGenerator::water(1.00f, 4.0f, seed + 7, sr), waterBase_[1]);
    for (int i = 0; i < 4; ++i)
        thunderIds_[i] = addSound(SoundGenerator::thunder(kThunderDistances[i], 6.0f, seed + 8 + i, sr), thunderBase_[i]);
    birds_.id = addSound(SoundGenerator::birds(0.7f, 10.0f, seed + 12, sr), birds_.base);
    crickets_.id = addSound(SoundGenerator::crickets(0.7f, 8.0f, seed + 13, sr), crickets_.base);

    built_ = true;
    return true;
}

void WorldSoundscape::setWeather(const WeatherAudioInput& weather) {
    weather_ = weather;
    if (weather.lightningFlash >= 0.5f && prevFlash_ < 0.5f) {
        // No position known: place the strike deterministically; stronger storms strike closer.
        const float u = hash01(cfg_.seed * 0x2545F4914F6CDD1DULL + strikes_);
        const float closer = std::max(0.3f, 1.1f - 0.5f * clamp01(weather.storm));
        const float span = cfg_.thunderMaxDistance - cfg_.thunderMinDistance;
        strike(std::min(cfg_.thunderMaxDistance, cfg_.thunderMinDistance + span * std::pow(u, 1.5f) * closer));
    }
    prevFlash_ = weather.lightningFlash;
}

void WorldSoundscape::setFires(const std::vector<FireEmitter>& fires) { wantedFires_ = fires; }
void WorldSoundscape::setWaters(const std::vector<WaterEmitter>& waters) { wantedWaters_ = waters; }

void WorldSoundscape::strike(float distanceMeters) {
    ++strikes_;
    lastStrikeDistance_ = std::max(0.0f, distanceMeters);
    if (thunder_.size() >= kMaxPendingThunder) return; // a flurry of flashes: the oldest rumbles cover it
    PendingThunder t;
    t.distance = lastStrikeDistance_;
    t.remaining = thunderDelaySeconds(t.distance, cfg_.speedOfSound);
    t.salt = strikes_;
    thunder_.push_back(t);
}

WorldSoundscape::Levels WorldSoundscape::levels() const {
    Levels l;
    l.rain = std::max(rainLight_.level, rainHeavy_.level);
    l.wind = wind_.level;
    l.birds = birds_.level;
    l.crickets = crickets_.level;
    return l;
}

void WorldSoundscape::stopLoop(Loop& loop) {
    if (loop.handle.valid()) engine_.stop(loop.handle);
    loop.handle = {};
    loop.lastGain = loop.lastPitch = -1.0f;
}

void WorldSoundscape::driveLoop(Loop& loop, float target, float smoothing, float gainScale, float pitch, float dt) {
    if (!loop.id) return;
    const float a = smoothing > 0.0f ? 1.0f - std::exp(-dt / smoothing) : 1.0f;
    loop.level += (clamp01(target) - loop.level) * a;
    const float gain = loop.level * gainScale * loop.base * cfg_.masterGain;

    if (loop.handle.valid() && !engine_.isPlaying(loop.handle)) { // ended or stolen by the voice limit
        loop.handle = {};
        loop.lastGain = loop.lastPitch = -1.0f;
    }
    if (gain > 0.003f) {
        if (!loop.handle.valid()) {
            PlaySettings ps;
            ps.gain = gain;
            ps.pitch = pitch;
            ps.loop = true;
            ps.bus = cfg_.bus;
            loop.handle = engine_.play(loop.id, ps);
            loop.lastGain = gain;
            loop.lastPitch = pitch;
        } else {
            if (std::fabs(gain - loop.lastGain) > 0.002f) {
                engine_.setGain(loop.handle, gain);
                loop.lastGain = gain;
            }
            if (std::fabs(pitch - loop.lastPitch) > 0.004f) {
                engine_.setPitch(loop.handle, pitch);
                loop.lastPitch = pitch;
            }
        }
    } else if (gain < 0.0015f && loop.handle.valid()) {
        stopLoop(loop); // silent: do not keep a voice mixing zeros
    }
}

void WorldSoundscape::playThunder(const PendingThunder& t) {
    int best = 0;
    float bestDiff = 1e9f;
    for (int i = 0; i < 4; ++i) {
        const float diff = std::fabs(std::log(std::max(1.0f, t.distance) / kThunderDistances[i]));
        if (diff < bestDiff) {
            bestDiff = diff;
            best = i;
        }
    }
    PlaySettings ps;
    // Near strikes are loud, far ones a distant mutter; a little pitch variation per strike.
    ps.gain = cfg_.thunderGain * thunderBase_[best] * cfg_.masterGain * (0.25f + 0.75f / (1.0f + t.distance / 700.0f));
    ps.pitch = 0.94f + 0.12f * hash01(cfg_.seed + t.salt * 7919ULL);
    ps.bus = cfg_.bus;
    if (engine_.play(thunderIds_[best], ps).valid()) ++thunderPlayed_;
}

template <class Emitter, class VariantFn, class SettingsFn>
void WorldSoundscape::reconcile(std::vector<Active>& active, const std::vector<Emitter>& wanted,
                                std::size_t maxCount, const AudioEngine::SoundId* ids, VariantFn variantFor,
                                SettingsFn settingsFor) {
    const Vec3 listener = engine_.listener().position;
    struct Candidate {
        const Emitter* e;
        float dist;
        PlaySettings ps;
    };
    std::vector<Candidate> cands;
    for (const Emitter& e : wanted) {
        if (e.loudness < 0.01f) continue;
        Candidate c{&e, distance(e.position, listener), settingsFor(e)};
        if (c.dist >= c.ps.maxDistance) continue; // inaudible: no voice (AUD-6 culling)
        cands.push_back(c);
    }
    std::sort(cands.begin(), cands.end(), [](const Candidate& a, const Candidate& b) {
        return a.dist != b.dist ? a.dist < b.dist : a.e->id < b.e->id;
    });
    if (cands.size() > maxCount) cands.resize(maxCount);

    std::vector<Active> next;
    next.reserve(cands.size());
    for (const Candidate& c : cands) {
        Active a;
        for (const Active& old : active)
            if (old.id == c.e->id) {
                a = old;
                break;
            }
        const int variant = variantFor(*c.e);
        const bool alive = a.handle.valid() && engine_.isPlaying(a.handle);
        if (alive && a.variant == variant) {
            if (std::fabs(c.ps.gain - a.lastGain) > 0.002f) {
                engine_.setGain(a.handle, c.ps.gain);
                a.lastGain = c.ps.gain;
            }
            if (distance(c.ps.position, a.lastPos) > 0.01f) {
                engine_.setPosition(a.handle, c.ps.position);
                a.lastPos = c.ps.position;
            }
        } else {
            if (alive) engine_.stop(a.handle); // loudness crossed over to the other sound
            a.id = c.e->id;
            a.variant = variant;
            a.handle = engine_.play(ids[variant], c.ps);
            a.lastGain = c.ps.gain;
            a.lastPos = c.ps.position;
            if (!a.handle.valid()) continue;
        }
        next.push_back(a);
    }
    for (const Active& old : active) { // emitters that vanished, got too far or lost the budget
        bool kept = false;
        for (const Active& a : next) kept = kept || a.id == old.id;
        if (!kept && old.handle.valid()) engine_.stop(old.handle);
    }
    active.swap(next);
}

void WorldSoundscape::update(float deltaSeconds) {
    if (!built_) return;
    const float dt = std::min(0.25f, std::max(0.0f, deltaSeconds));
    const WeatherAudioInput& w = weather_;
    const float rain = clamp01(w.rain);
    const float wind = clamp01(w.windSpeed / 20.0f);
    const float storm = clamp01(w.storm);
    const float night = clamp01(w.nightFactor);
    const float life = clamp01(w.biomeLife);

    // Rain: a light and a heavy loop, equal-power crossfade; even a drizzle is clearly audible.
    const float overall = std::pow(rain, 0.7f);
    const float heavy = smooth(0.15f, 0.75f, rain);
    driveLoop(rainLight_, overall * std::cos(heavy * kHalfPi), cfg_.rainSmoothing, cfg_.rainGain, 1.0f, dt);
    driveLoop(rainHeavy_, overall * std::sin(heavy * kHalfPi), cfg_.rainSmoothing, cfg_.rainGain, 1.0f, dt);

    // Wind: louder and a little higher with the speed; storms add to it.
    driveLoop(wind_, std::pow(wind, 1.2f) * (1.0f + 0.3f * storm), cfg_.windSmoothing, cfg_.windGain,
              0.85f + 0.4f * wind, dt);

    // Life: birds by day, crickets by night; both fall silent in rain, storm and strong wind.
    const float day = 1.0f - smooth(0.15f, 0.65f, night);
    const float birdCalm = (1.0f - smooth(0.05f, 0.5f, rain)) * (1.0f - smooth(0.2f, 0.8f, storm)) * (1.0f - 0.7f * wind);
    driveLoop(birds_, day * birdCalm * life, cfg_.ambienceSmoothing, cfg_.birdGain, 1.0f, dt);
    const float cricketCalm = (1.0f - smooth(0.02f, 0.35f, rain)) * (1.0f - 0.6f * wind);
    driveLoop(crickets_, smooth(0.45f, 0.9f, night) * cricketCalm * life, cfg_.ambienceSmoothing, cfg_.cricketGain,
              1.0f, dt);

    // Thunder follows its flash with the speed of sound.
    for (std::size_t i = 0; i < thunder_.size();) {
        thunder_[i].remaining -= dt;
        if (thunder_[i].remaining <= 0.0f) {
            playThunder(thunder_[i]);
            thunder_.erase(thunder_.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }

    // Fire and water: 3D loops at the nearest emitters.
    reconcile(
        fires_, wantedFires_, cfg_.maxFires, fireIds_,
        [](const FireEmitter& e) { return e.loudness >= 0.45f ? 1 : 0; },
        [&](const FireEmitter& e) {
            PlaySettings ps;
            const int v = e.loudness >= 0.45f ? 1 : 0;
            ps.gain = clamp01(e.loudness) * cfg_.fireGain * fireBase_[v] * cfg_.masterGain;
            ps.pitch = 0.94f + 0.12f * hash01(cfg_.seed ^ (0xF1ULL << 32 | e.id)); // decorrelate neighbours
            ps.loop = true;
            ps.is3D = true;
            ps.bus = cfg_.bus;
            ps.position = e.position;
            ps.minDistance = 1.5f;
            ps.maxDistance = 18.0f + 25.0f * clamp01(e.loudness);
            ps.rolloff = 0.5f; // ~1/r: the engine attenuates linearly in (d - min)/(max - min)
            return ps;
        });
    reconcile(
        waters_, wantedWaters_, cfg_.maxWaters, waterIds_,
        [](const WaterEmitter& e) { return e.loudness >= 0.6f ? 1 : 0; },
        [&](const WaterEmitter& e) {
            PlaySettings ps;
            const int v = e.loudness >= 0.6f ? 1 : 0;
            ps.gain = clamp01(e.loudness) * cfg_.waterGain * waterBase_[v] * cfg_.masterGain;
            ps.pitch = 0.95f + 0.10f * hash01(cfg_.seed ^ (0xA7ULL << 32 | e.id));
            ps.loop = true;
            ps.is3D = true;
            ps.bus = cfg_.bus;
            ps.position = e.position;
            ps.minDistance = std::max(0.5f, e.minDistance);
            ps.maxDistance = std::max(ps.minDistance + 1.0f, e.maxDistance);
            ps.rolloff = 0.5f;
            return ps;
        });
}

void WorldSoundscape::stopAll() {
    for (Loop* l : {&rainLight_, &rainHeavy_, &wind_, &birds_, &crickets_}) {
        stopLoop(*l);
        l->level = 0.0f;
    }
    for (const Active& a : fires_) if (a.handle.valid()) engine_.stop(a.handle);
    for (const Active& a : waters_) if (a.handle.valid()) engine_.stop(a.handle);
    fires_.clear();
    waters_.clear();
    thunder_.clear();
}

} // namespace fuhgame::audio

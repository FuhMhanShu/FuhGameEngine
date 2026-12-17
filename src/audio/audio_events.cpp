#include <fuhgame/audio/audio_events.hpp>

#include <algorithm>
#include <cmath>

namespace fuhgame::audio {

namespace {

/// Deterministic xorshift64 RNG so event playback is reproducible per seed.
uint64_t nextRand(uint64_t& state) {
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    return state;
}

float randRange(uint64_t& state, float lo, float hi) {
    if (hi <= lo) return lo;
    const float t = static_cast<float>(nextRand(state) >> 40) / static_cast<float>(1u << 24);
    return lo + t * (hi - lo);
}

} // namespace

bool AudioBank::add(AudioEvent event) {
    if (event.variants.empty() || event.name.empty()) return false;
    events_[event.name] = std::move(event);
    return true;
}

bool AudioBank::remove(const std::string& name) {
    auto it = events_.find(name);
    if (it == events_.end()) return false;
    events_.erase(it);
    cooldowns_.erase(name);
    return true;
}

const AudioEvent* AudioBank::event(const std::string& name) const {
    auto it = events_.find(name);
    return it != events_.end() ? &it->second : nullptr;
}

SoundHandle AudioBank::play(AudioEngine& engine, const std::string& name, uint64_t seed) {
    const AudioEvent* ev = event(name);
    if (!ev || ev->variants.empty()) return {};

    // Cooldown check:
    auto cdIt = cooldowns_.find(name);
    if (cdIt != cooldowns_.end() && cdIt->second.remaining > 0.0f) {
        return {};
    }

    // Pick a variant (deterministic per seed):
    uint64_t state = seed ? seed : 0x9E3779B97F4A7C15ull;
    const std::size_t idx = nextRand(state) % ev->variants.size();
    const EventVariant& var = ev->variants[idx];

    PlaySettings ps;
    ps.gain = randRange(state, var.gainMin, var.gainMax);
    ps.pitch = randRange(state, var.pitchMin, var.pitchMax);
    ps.bus = ev->bus;
    ps.is3D = ev->is3D;
    ps.position = ev->position;
    ps.minDistance = ev->minDistance;
    ps.maxDistance = ev->maxDistance;

    SoundHandle handle = engine.play(var.soundId, ps);
    if (handle.valid() && ev->cooldownSeconds > 0.0f) {
        cooldowns_[name].remaining = ev->cooldownSeconds;
    }
    return handle;
}

SoundHandle AudioBank::playAt(AudioEngine& engine, const std::string& name,
                               Vec3 position, uint64_t seed) {
    const AudioEvent* ev = event(name);
    if (!ev || ev->variants.empty()) return {};

    auto cdIt = cooldowns_.find(name);
    if (cdIt != cooldowns_.end() && cdIt->second.remaining > 0.0f) {
        return {};
    }

    uint64_t state = seed ? seed : 0x9E3779B97F4A7C15ull;
    const std::size_t idx = nextRand(state) % ev->variants.size();
    const EventVariant& var = ev->variants[idx];

    PlaySettings ps;
    ps.gain = randRange(state, var.gainMin, var.gainMax);
    ps.pitch = randRange(state, var.pitchMin, var.pitchMax);
    ps.bus = ev->bus;
    ps.is3D = true;
    ps.position = position;
    ps.minDistance = ev->minDistance;
    ps.maxDistance = ev->maxDistance;

    SoundHandle handle = engine.play(var.soundId, ps);
    if (handle.valid() && ev->cooldownSeconds > 0.0f) {
        cooldowns_[name].remaining = ev->cooldownSeconds;
    }
    return handle;
}

void AudioBank::resetCooldowns() {
    for (auto& [name, cd] : cooldowns_) cd.remaining = 0.0f;
}

void AudioBank::update(float deltaSeconds) {
    for (auto& [name, cd] : cooldowns_) {
        if (cd.remaining > 0.0f) {
            cd.remaining = std::max(0.0f, cd.remaining - deltaSeconds);
        }
    }
}

std::vector<std::string> AudioBank::names() const {
    std::vector<std::string> result;
    result.reserve(events_.size());
    for (const auto& [name, ev] : events_) result.push_back(name);
    return result;
}

} // namespace fuhgame::audio

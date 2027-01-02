#include <fuhgame/audio/sound.hpp>
#include <fuhgame/audio/wav_decoder.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace fuhgame::audio {

namespace {
class LoopMusic final : public MusicStream {
public:
    LoopMusic(std::vector<float> samples, unsigned channels, unsigned rate) : samples_(std::move(samples)), channels_(channels), rate_(rate) {}
    void read(float* stereo, std::size_t frames, unsigned sampleRate) override {
        const std::size_t size = samples_.size() / channels_;
        const double step = double(rate_) / double(sampleRate ? sampleRate : rate_);
        for (std::size_t i = 0; i < frames; ++i) {
            const auto a = std::size_t(at_), b = (a + 1) % size;
            const float f = float(at_ - double(a));
            for (unsigned c = 0; c < 2; ++c) {
                const float x = samples_[a * channels_ + c % channels_], y = samples_[b * channels_ + c % channels_];
                stereo[2 * i + c] = x + (y - x) * f;
            }
            at_ += step;
            while (at_ >= double(size)) at_ -= double(size);
        }
    }
    void rewind() override { at_ = 0.0; }

private:
    std::vector<float> samples_;
    unsigned channels_, rate_;
    double at_ = 0.0;
};
} // namespace

std::unique_ptr<MusicStream> loopMusic(std::vector<float> samples, unsigned channels, unsigned sampleRate) {
    if (channels == 0 || channels > 2 || sampleRate == 0 || samples.size() < channels) return nullptr;
    return std::make_unique<LoopMusic>(std::move(samples), channels, sampleRate);
}

StoredSound::StoredSound(const Sound& sound) : sampleRate(sound.sampleRate), channels(sound.channels) {
    float peak = 0.0f;
    for (const float v : sound.samples)
        if (std::isfinite(v)) peak = std::max(peak, std::fabs(v));
    samples.reserve(sound.samples.size());
    if (peak > 0.0f) scale = peak;
    for (const float v : sound.samples)
        samples.push_back(static_cast<std::int16_t>(std::isfinite(v) ? std::lround(v / scale * 32767.0f) : 0));
}

AudioEngine::AudioEngine() = default;

AudioEngine::~AudioEngine() {
    stop();
}

bool AudioEngine::start(Device* device, unsigned sampleRate, unsigned channels) {
    sampleRate_ = sampleRate;
    if (device) {
        device_ = device;
    } else {
        ownedDevice_ = createMiniaudioDevice();
        if (ownedDevice_) {
            device_ = ownedDevice_.get();
        } else {
            ownedDevice_ = std::make_unique<NullDevice>();
            device_ = ownedDevice_.get();
        }
    }
    device_->setMixCallback(
        [](float* output, std::size_t frames, unsigned ch, void* user) {
            static_cast<AudioEngine*>(user)->audioCallback(output, frames, ch);
        },
        this);
    return device_->start(sampleRate, channels, SampleFormat::Float32, 0);
}

void AudioEngine::stop() {
    if (device_) device_->stop();
}

bool AudioEngine::isRunning() const {
    return device_ && device_->isRunning();
}

bool AudioEngine::loadWav(const std::string& path, Sound& out) {
    return decodeWavFile(path, sampleRate_, out);
}

void AudioEngine::setBus(Bus bus, float gain, bool muted) {
    std::lock_guard<std::mutex> lock(mutex_);
    mixer_.setBus(bus, gain, muted);
}

void AudioEngine::setBusEffects(Bus bus, const BusEffects& effects) {
    std::lock_guard<std::mutex> lock(mutex_);
    mixer_.setBusEffects(bus, effects);
}

AudioEngine::MusicId AudioEngine::addMusic(std::unique_ptr<MusicStream> stream) {
    if (!stream) return 0;
    std::lock_guard<std::mutex> lock(mutex_);
    tracks_.emplace_back();
    tracks_.back().stream = std::move(stream);
    return static_cast<MusicId>(tracks_.size());
}

void AudioEngine::playMusic(MusicId id, float gain, float fadeSeconds) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (id > tracks_.size()) id = 0;
    for (std::size_t i = 0; i < tracks_.size(); ++i) {
        auto& track = tracks_[i];
        const bool wanted = i + 1 == id;
        if (wanted && id != music_ && track.level <= 0.0f) track.stream->rewind();
        track.target = wanted ? std::max(0.0f, gain) : 0.0f;
        track.perSecond = std::max(track.target, track.level) / std::max(0.01f, fadeSeconds);
    }
    music_ = id;
}

AudioEngine::SoundId AudioEngine::addSound(Sound sound) {
    StoredSound stored(sound); // before the lock: the audio thread must not wait for it
    std::lock_guard<std::mutex> lock(mutex_);
    sounds_.push_back(std::move(stored));
    return static_cast<SoundId>(sounds_.size()); // 1-based
}

bool AudioEngine::replaceSound(SoundId id, Sound replacement) {
    if (id == 0 || id > sounds_.size() || replacement.samples.empty() || replacement.channels == 0) return false;
    StoredSound stored(replacement);
    std::lock_guard<std::mutex> lock(mutex_);
    sounds_[id - 1] = std::move(stored);
    return true;
}

std::size_t AudioEngine::soundBytes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::size_t bytes = 0;
    for (const auto& sound : sounds_) bytes += sound.samples.size() * sizeof(std::int16_t);
    return bytes;
}

const StoredSound* AudioEngine::sound(SoundId id) const {
    if (id == 0 || id > sounds_.size()) return nullptr;
    return &sounds_[id - 1];
}

SoundHandle AudioEngine::play(SoundId id, const PlaySettings& settings) {
    if (!sound(id)) return {};

    Command cmd;
    cmd.type = Command::Type::Play;
    cmd.soundId = id;
    cmd.settings = settings;
    cmd.handle = {nextHandleId_++, nextGeneration_};
    pendingCommands_.push_back(cmd);
    return cmd.handle;
}

bool AudioEngine::stop(SoundHandle handle) {
    if (!handle.valid()) return false;
    Command cmd;
    cmd.type = Command::Type::Stop;
    cmd.handle = handle;
    pendingCommands_.push_back(cmd);
    return true;
}

bool AudioEngine::isPlaying(SoundHandle handle) const {
    if (!handle.valid()) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& v : voices_)
        if (v.active && v.handle == handle) return true;
    for (const auto& c : pendingCommands_)
        if (c.type == Command::Type::Play && c.handle == handle) return true;
    return false;
}

bool AudioEngine::setGain(SoundHandle handle, float gain) {
    Command cmd;
    cmd.type = Command::Type::SetGain;
    cmd.handle = handle;
    cmd.floatValue = gain;
    pendingCommands_.push_back(cmd);
    return true;
}

bool AudioEngine::setPitch(SoundHandle handle, float pitch) {
    Command cmd;
    cmd.type = Command::Type::SetPitch;
    cmd.handle = handle;
    cmd.floatValue = pitch;
    pendingCommands_.push_back(cmd);
    return true;
}

bool AudioEngine::setPosition(SoundHandle handle, Vec3 position) {
    Command cmd;
    cmd.type = Command::Type::SetPosition;
    cmd.handle = handle;
    cmd.vecValue = position;
    pendingCommands_.push_back(cmd);
    return true;
}

bool AudioEngine::setLoop(SoundHandle handle, bool loop) {
    Command cmd;
    cmd.type = Command::Type::SetLoop;
    cmd.handle = handle;
    cmd.boolValue = loop;
    pendingCommands_.push_back(cmd);
    return true;
}

bool AudioEngine::setPaused(SoundHandle handle, bool paused) {
    Command cmd;
    cmd.type = Command::Type::SetPaused;
    cmd.handle = handle;
    cmd.boolValue = paused;
    pendingCommands_.push_back(cmd);
    return true;
}

double AudioEngine::seconds(SoundHandle handle) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& v : voices_)
        if (v.active && v.handle == handle)
            if (const auto* kept = sound(v.soundId); kept && kept->sampleRate > 0) return v.position / static_cast<double>(kept->sampleRate);
    return -1.0;
}

void AudioEngine::setDucking(Bus bus, float amount, float attack, float release) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto effects = mixer_.busEffects(bus);
    effects.duckingEnabled = amount > 0.0f;
    effects.duckTarget = Bus::Voice;
    effects.duckAmount = std::clamp(amount, 0.0f, 1.0f);
    effects.duckAttack = attack;
    effects.duckRelease = release;
    mixer_.setBusEffects(bus, effects);
}

bool AudioEngine::setOcclusion(SoundHandle handle, float occlusion) {
    Command cmd;
    cmd.type = Command::Type::SetOcclusion;
    cmd.handle = handle;
    cmd.floatValue = std::clamp(occlusion, 0.0f, 1.0f);
    pendingCommands_.push_back(cmd);
    return true;
}

bool AudioEngine::measureLatency() {
    if (!isRunning()) return false;
    latencyPending_ = true;
    latencyStartFrame_ = audioFrameCounter_;
    return true;
}

void AudioEngine::setListener(const Listener& listener) {
    listener_ = listener;
}

void AudioEngine::update(float /*deltaSeconds*/) {
    executingCommands_.clear();
    executingCommands_.swap(pendingCommands_);
    std::lock_guard<std::mutex> lock(mutex_);

    for (const auto& cmd : executingCommands_) {
        switch (cmd.type) {
            case Command::Type::Play: {
                Voice voice;
                voice.handle = cmd.handle;
                voice.soundId = cmd.soundId;
                voice.settings = cmd.settings;
                voice.active = true;
                voices_.push_back(voice);
                break;
            }
            case Command::Type::Stop:
                for (auto& v : voices_) {
                    if (v.handle == cmd.handle) v.active = false;
                }
                break;
            case Command::Type::SetGain:
                for (auto& v : voices_) {
                    if (v.handle == cmd.handle) v.settings.gain = cmd.floatValue;
                }
                break;
            case Command::Type::SetPitch:
                for (auto& v : voices_) {
                    if (v.handle == cmd.handle) v.settings.pitch = cmd.floatValue;
                }
                break;
            case Command::Type::SetPosition:
                for (auto& v : voices_) {
                    if (v.handle == cmd.handle) v.settings.position = cmd.vecValue;
                }
                break;
            case Command::Type::SetLoop:
                for (auto& v : voices_) {
                    if (v.handle == cmd.handle) v.settings.loop = cmd.boolValue;
                }
                break;
            case Command::Type::SetPaused:
                for (auto& v : voices_) {
                    if (v.handle == cmd.handle) v.paused = cmd.boolValue;
                }
                break;
            case Command::Type::SetOcclusion:
                for (auto& v : voices_) {
                    if (v.handle == cmd.handle) v.settings.occlusion = cmd.floatValue;
                }
                break;
        }
    }

    // Remove inactive voices:
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(),
                                [](const Voice& v) { return !v.active; }),
                  voices_.end());

    // Update 3D gains:
    for (auto& v : voices_) updateSpace(v);

    enforceVoiceLimits();
}

std::size_t AudioEngine::voiceCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::size_t count = 0;
    for (const auto& v : voices_) if (v.active) ++count;
    return count;
}

void AudioEngine::setVoiceLimits(const VoiceLimits& limits) {
    voiceLimits_ = limits;
}

void AudioEngine::audioCallback(float* output, std::size_t frameCount,
                               unsigned channels) {
    std::lock_guard<std::mutex> lock(mutex_);
    ++audioFrameCounter_;

    // Latency measurement (AUD-9): counted from the first callback after measureLatency().
    if (latencyPending_) {
        latencyPending_ = false;
        latencyStartFrame_ = audioFrameCounter_;
    }

    // Every voice and track gets a buffer of its own; the mixer reads them all at the end.
    std::size_t used = 0;
    std::vector<AudioBuffer> buffers;
    buffers.reserve(voices_.size() + 2);
    const auto nextBuffer = [&](unsigned ch) -> std::vector<float>& {
        if (used == buffers_.size()) buffers_.emplace_back();
        auto& buffer = buffers_[used++];
        buffer.resize(frameCount * ch);
        return buffer;
    };
    const auto submit = [&](const std::vector<float>& samples, unsigned ch, Bus bus) {
        AudioBuffer buffer;
        buffer.samples = samples.data();
        buffer.frames = frameCount;
        buffer.channels = ch;
        buffer.bus = bus;
        buffers.push_back(buffer);
    };

    for (auto& v : voices_) {
        if (!v.active || v.paused) continue;
        const StoredSound* snd = sound(v.soundId);
        if (!snd || snd->samples.empty() || snd->channels == 0) continue;

        const unsigned ch = snd->channels;
        const bool sided = v.settings.is3D && channels >= 2 && ch <= 2; // left and right differ
        const unsigned outCh = sided ? 2u : ch;
        const std::size_t totalFrames = snd->samples.size() / ch;
        auto& mix = nextBuffer(outCh);

        // Source frames per output frame: pitch, corrected for a sound that was not made at the device rate.
        const double step = static_cast<double>(std::clamp(v.settings.pitch, 0.25f, 4.0f)) *
                            static_cast<double>(snd->sampleRate) / static_cast<double>(sampleRate_);
        if (!v.started) {
            v.started = true;
            v.renderedGain = v.currentGain; // a new voice starts at its gain, not from silence
            v.renderedLeft = v.left;
            v.renderedRight = v.right;
        }
        const float unit = snd->scale / 32767.0f; // 16-bit steps back to the original level
        const float g0 = v.renderedGain, g1 = v.currentGain;
        const float perFrame = frameCount ? 1.0f / static_cast<float>(frameCount) : 0.0f; // ramp: no clicks on gain changes

        std::size_t produced = 0;
        for (; produced < frameCount; ++produced) {
            if (v.position >= static_cast<double>(totalFrames)) {
                if (!v.settings.loop) {
                    v.active = false;
                    break;
                }
                v.position = std::fmod(v.position, static_cast<double>(totalFrames)); // wrap, keep the fraction
            }
            const std::size_t i0 = static_cast<std::size_t>(v.position);
            const float frac = static_cast<float>(v.position - static_cast<double>(i0));
            std::size_t i1 = i0 + 1;
            if (i1 >= totalFrames) i1 = v.settings.loop ? 0 : totalFrames - 1; // loops blend into their start
            const float along = perFrame * static_cast<float>(produced);
            const float gain = (g0 + (g1 - g0) * along) * unit;
            const auto sample = [&](unsigned c) {
                const auto s0 = static_cast<float>(snd->samples[i0 * ch + c]);
                const auto s1 = static_cast<float>(snd->samples[i1 * ch + c]);
                return (s0 + (s1 - s0) * frac) * gain;
            };
            if (sided) {
                mix[produced * 2] = sample(0) * (v.renderedLeft + (v.left - v.renderedLeft) * along);
                mix[produced * 2 + 1] = sample(ch - 1) * (v.renderedRight + (v.right - v.renderedRight) * along);
            } else {
                for (unsigned c = 0; c < ch; ++c) mix[produced * ch + c] = sample(c);
            }
            v.position += step;
        }
        std::fill(mix.begin() + static_cast<std::ptrdiff_t>(produced * outCh), mix.end(), 0.0f);
        v.renderedGain = g1;
        v.renderedLeft = v.left;
        v.renderedRight = v.right;
        submit(mix, outCh, v.settings.bus);
    }

    for (auto& track : tracks_) {
        if (track.level <= 0.0f && track.target <= 0.0f) continue;
        auto& mix = nextBuffer(2);
        track.stream->read(mix.data(), frameCount, sampleRate_);
        const float step = track.perSecond / static_cast<float>(sampleRate_);
        for (std::size_t f = 0; f < frameCount; ++f) {
            track.level += std::clamp(track.target - track.level, -step, step);
            mix[2 * f] *= track.level;
            mix[2 * f + 1] *= track.level;
        }
        submit(mix, 2, Bus::Music);
    }

    outputPeak_ = mixer_.mix(buffers.data(), buffers.size(), output, frameCount, channels, sampleRate_);
    // Many voices at once: bend the loudest peaks instead of letting the sound card cut them off.
    constexpr float knee = 0.8f;
    if (outputPeak_ > knee)
        for (std::size_t i = 0; i < frameCount * channels; ++i) {
            const float size = std::fabs(output[i]);
            if (size > knee) output[i] = std::copysign(knee + (1.0f - knee) * std::tanh((size - knee) / (1.0f - knee)), output[i]);
        }

    // If a latency impulse was injected this callback, compute the elapsed
    // time from the measureLatency() call to this audio callback. This
    // approximates the input→output buffer latency (AUD-9).
    if (latencyStartFrame_ > 0 && audioFrameCounter_ > latencyStartFrame_) {
        const std::uint64_t framesElapsed = audioFrameCounter_ - latencyStartFrame_;
        latencyMs_ = (static_cast<float>(framesElapsed) * 1000.0f) /
                     static_cast<float>(sampleRate_);
        latencyStartFrame_ = 0;
    }
}

void AudioEngine::updateSpace(Voice& voice) const {
    voice.left = voice.right = 1.0f;
    if (!voice.settings.is3D) { voice.currentGain = voice.settings.gain; return; }
    voice.currentGain = compute3DDistanceGain(voice);
    const auto &f = listener_.forward, &u = listener_.up;
    const Vec3 right{f.y * u.z - f.z * u.y, f.z * u.x - f.x * u.z, f.x * u.y - f.y * u.x};
    const Vec3 to{voice.settings.position.x - listener_.position.x, voice.settings.position.y - listener_.position.y,
                  voice.settings.position.z - listener_.position.z};
    const float size = std::sqrt(right.x * right.x + right.y * right.y + right.z * right.z);
    const float distance = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
    if (size < 1e-5f || distance < 1e-5f) return;
    // -1 = left .. 1 = right; softer within the first metres, and never silent on the far side.
    const float side = (to.x * right.x + to.y * right.y + to.z * right.z) / (size * distance) *
                       std::min(1.0f, distance / std::max(0.1f, voice.settings.minDistance));
    voice.left = 1.0f - 0.7f * std::max(0.0f, side);
    voice.right = 1.0f - 0.7f * std::max(0.0f, -side);
}

float AudioEngine::compute3DDistanceGain(const Voice& voice) const {
    const float dx = voice.settings.position.x - listener_.position.x;
    const float dy = voice.settings.position.y - listener_.position.y;
    const float dz = voice.settings.position.z - listener_.position.z;
    const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);

    const float minD = std::max(0.1f, voice.settings.minDistance);
    const float maxD = std::max(minD + 0.1f, voice.settings.maxDistance);

    float distanceGain = voice.settings.gain;
    if (dist <= minD) {
        distanceGain = voice.settings.gain;
    } else if (dist >= maxD) {
        distanceGain = 0.0f;
    } else {
        const float normalized = (dist - minD) / (maxD - minD);
        const float attenuation = std::pow(normalized, voice.settings.rolloff);
        distanceGain = voice.settings.gain * (1.0f - attenuation);
    }

    // Occlusion (AUD-4): linearly damp high frequencies by reducing gain.
    // occlusion 0 = clear, 1 = fully blocked (here: -24 dB ≈ 0.063 gain).
    const float occ = std::clamp(voice.settings.occlusion, 0.0f, 1.0f);
    const float occlusionGain = 1.0f - occ * 0.937f; // 0..1 → 1.0..0.063
    return distanceGain * occlusionGain;
}

void AudioEngine::enforceVoiceLimits() {
    std::size_t active = 0;
    for (const auto& v : voices_) if (v.active) ++active;
    if (active <= voiceLimits_.maxVoices) return;

    // Steal the quietest voices:
    std::vector<Voice*> sorted;
    for (auto& v : voices_) if (v.active) sorted.push_back(&v);
    std::sort(sorted.begin(), sorted.end(), [](const Voice* a, const Voice* b) {
        return a->currentGain < b->currentGain;
    });
    const std::size_t toSteal = active - voiceLimits_.maxVoices;
    for (std::size_t i = 0; i < toSteal && i < sorted.size(); ++i) {
        sorted[i]->active = false;
    }
}

} // namespace fuhgame::audio

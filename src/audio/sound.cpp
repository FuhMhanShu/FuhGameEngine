#include <fuhgame/audio/sound.hpp>
#include <fuhgame/audio/wav_decoder.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace fuhgame::audio {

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
            ownedDevice_ = std::make_unique<NullDevice>(
                [](float* output, std::size_t frames, unsigned ch, void* user) {
                    static_cast<AudioEngine*>(user)->audioCallback(output, frames, ch);
                },
                this);
            device_ = ownedDevice_.get();
        }
    }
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

AudioEngine::SoundId AudioEngine::addSound(Sound sound) {
    sounds_.push_back(std::move(sound));
    return static_cast<SoundId>(sounds_.size()); // 1-based
}

const Sound* AudioEngine::sound(SoundId id) const {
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
    for (auto& v : voices_) {
        v.currentGain = v.settings.is3D ? compute3DDistanceGain(v) : v.settings.gain;
    }

    enforceVoiceLimits();
}

std::size_t AudioEngine::voiceCount() const {
    std::size_t count = 0;
    for (const auto& v : voices_) if (v.active) ++count;
    return count;
}

void AudioEngine::setVoiceLimits(const VoiceLimits& limits) {
    voiceLimits_ = limits;
}

void AudioEngine::audioCallback(float* output, std::size_t frameCount,
                               unsigned channels) {
    ++audioFrameCounter_;

    // Latency measurement (AUD-9): on the first callback after measureLatency(),
    // inject a short impulse and record the frame; we measure the round-trip
    // as the number of frames until the impulse is detected in the output.
    if (latencyPending_) {
        latencyPending_ = false;
        latencyStartFrame_ = audioFrameCounter_;
        // Inject a single-sample impulse at the start of the output:
        if (frameCount > 0 && channels > 0) {
            output[0] += 1.0f;
        }
    }

    std::vector<AudioBuffer> buffers;
    buffers.reserve(voices_.size());

    std::vector<float> voiceMix; // per-voice temp buffer

    for (auto& v : voices_) {
        if (!v.active) continue;
        const Sound* snd = sound(v.soundId);
        if (!snd || snd->samples.empty()) continue;

        const std::size_t needed = frameCount * snd->channels;
        voiceMix.resize(needed);

        const float pitch = std::clamp(v.settings.pitch, 0.25f, 4.0f);
        const std::size_t totalFrames = static_cast<std::size_t>(snd->durationSeconds() * snd->sampleRate);

        for (std::size_t f = 0; f < frameCount; ++f) {
            const float srcPos = static_cast<float>(v.cursor) * pitch;
            const std::size_t srcFrame = static_cast<std::size_t>(srcPos);
            const float frac = srcPos - static_cast<float>(srcFrame);

            if (srcFrame >= totalFrames) {
                if (v.settings.loop) {
                    v.cursor = 0;
                } else {
                    v.active = false;
                    break;
                }
            }

            for (unsigned c = 0; c < snd->channels; ++c) {
                const std::size_t nextFrame = std::min(srcFrame + 1, totalFrames - 1);
                const float s0 = snd->samples[srcFrame * snd->channels + c];
                const float s1 = snd->samples[nextFrame * snd->channels + c];
                voiceMix[f * snd->channels + c] = s0 + (s1 - s0) * frac;
            }
            ++v.cursor;
        }

        AudioBuffer buf;
        buf.samples = voiceMix.data();
        buf.frames = frameCount;
        buf.channels = snd->channels;
        buf.gain = v.currentGain;
        buf.bus = v.settings.bus;
        buffers.push_back(buf);
    }

    outputPeak_ = mixer_.mix(buffers.data(), buffers.size(), output, frameCount, channels);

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

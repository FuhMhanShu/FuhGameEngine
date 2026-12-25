#include <fuhgame/audio/device.hpp>

// This translation unit is only compiled when FUHGAME_HAS_MINIAUDIO is
// defined (CMake: header present under third_party/miniaudio/). It provides
// the real miniaudio-backed Device implementation. Without the macro,
// device.cpp's createMiniaudioDevice() returns nullptr and the engine falls
// back to NullDevice.

#ifdef FUHGAME_HAS_MINIAUDIO

#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

#include <algorithm>
#include <cstring>
#include <mutex>
#include <vector>

namespace fuhgame::audio {

class MiniaudioDevice : public Device {
public:
    MiniaudioDevice() = default;
    ~MiniaudioDevice() override { stop(); }

    MiniaudioDevice(const MiniaudioDevice&) = delete;
    MiniaudioDevice& operator=(const MiniaudioDevice&) = delete;

    void setMixCallback(MixCallback cb, void* userData) override {
        std::lock_guard<std::mutex> lock(mutex_);
        if (running_) return; // the audio thread reads both without a lock
        callback_ = cb;
        userData_ = userData;
    }

    bool start(unsigned sampleRate, unsigned channels, SampleFormat format,
               unsigned bufferFrames) override {
        std::lock_guard<std::mutex> lock(mutex_);
        if (running_) return true;

        sampleRate_ = sampleRate;
        channels_ = channels;
        format_ = format;

        ma_device_config config = ma_device_config_init(ma_device_type_playback);
        config.playback.pDeviceID = nullptr; // default
        config.playback.format = (format == SampleFormat::Float32) ? ma_format_f32 : ma_format_s16;
        config.playback.channels = channels;
        config.sampleRate = sampleRate;
        config.dataCallback = &MiniaudioDevice::dataCallback;
        config.pUserData = this;
        if (bufferFrames > 0) {
            config.periodSizeInFrames = bufferFrames;
            config.periods = 2;
        }

        if (ma_device_init(nullptr, &config, &device_) != MA_SUCCESS) {
            return false;
        }
        if (ma_device_start(&device_) != MA_SUCCESS) {
            ma_device_uninit(&device_);
            return false;
        }
        running_ = true;
        return true;
    }

    void stop() override {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!running_) return;
        ma_device_stop(&device_);
        ma_device_uninit(&device_);
        running_ = false;
    }

    bool isRunning() const override { return running_; }

    DeviceInfo info() const override {
        std::lock_guard<std::mutex> lock(mutex_);
        DeviceInfo di;
        di.name = running_ ? device_.playback.name : "miniaudio (stopped)";
        di.sampleRate = sampleRate_;
        di.channels = channels_;
        di.backend = "miniaudio";
        return di;
    }

    unsigned sampleRate() const override { return sampleRate_; }
    unsigned channels() const override { return channels_; }
    SampleFormat format() const override { return format_; }

    std::vector<DeviceInfo> enumerateDevices() const override {
        std::vector<DeviceInfo> result;
        ma_context context;
        if (ma_context_init(nullptr, 0, nullptr, &context) != MA_SUCCESS) {
            result.push_back(info());
            return result;
        }
        ma_device_info* infos = nullptr;
        ma_uint32 count = 0;
        if (ma_context_get_devices(&context, &infos, &count, nullptr, nullptr) == MA_SUCCESS) {
            for (ma_uint32 i = 0; i < count; ++i) {
                DeviceInfo di;
                di.name = infos[i].name;
                di.sampleRate = infos[i].nativeDataFormatCount ? infos[i].nativeDataFormats[0].sampleRate : 0;
                di.channels = infos[i].nativeDataFormatCount ? infos[i].nativeDataFormats[0].channels : 0;
                di.backend = "miniaudio";
                result.push_back(di);
            }
        }
        ma_context_uninit(&context);
        if (result.empty()) result.push_back(info());
        return result;
    }

    bool switchDevice(std::size_t deviceIndex) override {
        // Re-initialise with a specific device ID. Simplified: stop, re-init
        // with enumerated device. Full implementation would cache device list.
        auto devices = enumerateDevices();
        if (deviceIndex >= devices.size()) return false;
        stop();
        // Note: full device switch would set pDeviceID from enumeration.
        // For now we restart on default; miniaudio handles default switching.
        return start(sampleRate_, channels_, format_, 0);
    }

private:
    static void dataCallback(ma_device* dev, void* output, const void* /*input*/,
                             ma_uint32 frameCount) {
        // No lock: start() and stop() hold it while they wait for this very thread.
        auto* self = static_cast<MiniaudioDevice*>(dev->pUserData);
        if (self->callback_) {
            self->callback_(static_cast<float*>(output), frameCount,
                            self->channels_, self->userData_);
        } else {
            std::memset(output, 0, frameCount * self->channels_ * sizeof(float));
        }
    }

    mutable std::mutex mutex_;
    ma_device device_{};
    MixCallback callback_ = nullptr;
    void* userData_ = nullptr;
    unsigned sampleRate_ = 44100;
    unsigned channels_ = 2;
    SampleFormat format_ = SampleFormat::Float32;
    bool running_ = false;
};

std::unique_ptr<Device> createMiniaudioDevice() {
    return std::make_unique<MiniaudioDevice>();
}

} // namespace fuhgame::audio

#endif // FUHGAME_HAS_MINIAUDIO

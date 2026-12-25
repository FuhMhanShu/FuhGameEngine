#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace fuhgame::audio {

/// Sample format used throughout the audio pipeline.
enum class SampleFormat { Float32, Int16 };

/// Information about the active output device.
struct DeviceInfo {
    std::string name;
    unsigned sampleRate = 0;
    unsigned channels = 0;
    std::string backend; ///< e.g. "miniaudio/wasapi", "miniaudio/alsa", "null"
};

/// Abstract audio output device. Implementations: MiniaudioDevice (real
/// output) and NullDevice (headless tests). All methods are called from the
/// audio thread or while the device is stopped; the caller serialises.
class Device {
public:
    /// Fills one interleaved block; runs on the audio thread of a real device.
    using MixCallback = void (*)(float* output, std::size_t frameCount, unsigned channels, void* userData);

    virtual ~Device() = default;

    /// Where the samples come from. Set before start(); a running device keeps its old one.
    virtual void setMixCallback(MixCallback callback, void* userData) = 0;

    /// Opens the default output device with the given format. Returns false
    /// if no audio hardware is available. `bufferFrames` is the desired
    /// callback buffer size (0 = backend default).
    virtual bool start(unsigned sampleRate, unsigned channels,
                       SampleFormat format, unsigned bufferFrames) = 0;
    virtual void stop() = 0;
    virtual bool isRunning() const = 0;

    virtual DeviceInfo info() const = 0;
    virtual unsigned sampleRate() const = 0;
    virtual unsigned channels() const = 0;
    virtual SampleFormat format() const = 0;

    /// Enumerate available output devices. The first entry is the default.
    virtual std::vector<DeviceInfo> enumerateDevices() const = 0;

    /// Switch to a different output device at runtime (AUD-1). Returns false
    /// if the device is unavailable; the current stream keeps running on
    /// failure.
    virtual bool switchDevice(std::size_t deviceIndex) = 0;
};

/// Headless device: no audio output, but tracks all calls for tests.
/// Mixing callbacks are still invoked so the mixer can be tested.
class NullDevice : public Device {
public:
    NullDevice() = default;
    explicit NullDevice(MixCallback callback, void* userData = nullptr);
    void setMixCallback(MixCallback callback, void* userData) override { callback_ = callback; userData_ = userData; }

    bool start(unsigned sampleRate, unsigned channels, SampleFormat format,
               unsigned bufferFrames) override;
    void stop() override;
    bool isRunning() const override { return running_; }

    DeviceInfo info() const override;
    unsigned sampleRate() const override { return sampleRate_; }
    unsigned channels() const override { return channels_; }
    SampleFormat format() const override { return format_; }

    std::vector<DeviceInfo> enumerateDevices() const override;
    bool switchDevice(std::size_t deviceIndex) override;

    /// In tests, call this to simulate one audio callback tick.
    void pump(std::size_t frameCount);

    unsigned startCount() const { return startCount_; }
    unsigned stopCount() const { return stopCount_; }

private:
    MixCallback callback_ = nullptr;
    void* userData_ = nullptr;
    unsigned sampleRate_ = 44100;
    unsigned channels_ = 2;
    SampleFormat format_ = SampleFormat::Float32;
    bool running_ = false;
    unsigned startCount_ = 0;
    unsigned stopCount_ = 0;
};

/// Factory: creates a real miniaudio-backed device. Returns nullptr if
/// miniaudio is unavailable at runtime. Defined in device.cpp; the engine
/// links miniaudio statically.
std::unique_ptr<Device> createMiniaudioDevice();

} // namespace fuhgame::audio

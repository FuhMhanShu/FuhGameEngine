#include <fuhgame/audio/device.hpp>

#include <algorithm>
#include <cstring>
#include <memory>

namespace fuhgame::audio {

NullDevice::NullDevice(MixCallback callback, void* userData)
    : callback_(callback), userData_(userData) {}

bool NullDevice::start(unsigned sampleRate, unsigned channels, SampleFormat format,
                        unsigned /*bufferFrames*/) {
    sampleRate_ = sampleRate;
    channels_ = channels;
    format_ = format;
    running_ = true;
    ++startCount_;
    return true;
}

void NullDevice::stop() {
    if (running_) {
        running_ = false;
        ++stopCount_;
    }
}

DeviceInfo NullDevice::info() const {
    return {"NullDevice", sampleRate_, channels_, "null"};
}

std::vector<DeviceInfo> NullDevice::enumerateDevices() const {
    return {info()};
}

bool NullDevice::switchDevice(std::size_t deviceIndex) {
    return deviceIndex == 0;
}

void NullDevice::pump(std::size_t frameCount) {
    if (!running_ || !callback_) return;
    std::vector<float> buffer(frameCount * channels_, 0.0f);
    callback_(buffer.data(), frameCount, channels_, userData_);
}

std::unique_ptr<Device> createMiniaudioDevice() {
    // Real miniaudio device would be created here. For now we return nullptr
    // so AudioEngine falls back to NullDevice. The miniaudio integration
    // is a separate step (vendoring the header + platform init).
    return nullptr;
}

} // namespace fuhgame::audio

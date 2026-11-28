#include "audio/AudioDevice.h"

#include "audio/Simulator.h"

#include <miniaudio.h>

#include <cstring>

namespace steam {

struct AudioDevice::Impl {
    ma_device device{};
    Simulator* sim = nullptr;
    bool initialised = false;
    char name[256] = "none";
};

namespace {
void dataCallback(ma_device* dev, void* output, const void* /*input*/, ma_uint32 frames) {
    auto* impl = static_cast<AudioDevice::Impl*>(dev->pUserData);
    impl->sim->process(static_cast<float*>(output), static_cast<int>(frames));
}
} // namespace

AudioDevice::AudioDevice() : impl_(std::make_unique<Impl>()) {}
AudioDevice::~AudioDevice() { stop(); }

bool AudioDevice::start(Simulator* sim, int sampleRate, int periodFrames) {
    stop();
    impl_->sim = sim;
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate = static_cast<ma_uint32>(sampleRate);
    cfg.periodSizeInFrames = static_cast<ma_uint32>(periodFrames);
    cfg.dataCallback = dataCallback;
    cfg.pUserData = impl_.get();
    if (ma_device_init(nullptr, &cfg, &impl_->device) != MA_SUCCESS) return false;
    impl_->initialised = true;
    std::strncpy(impl_->name, impl_->device.playback.name, sizeof(impl_->name) - 1);
    if (ma_device_start(&impl_->device) != MA_SUCCESS) {
        stop();
        return false;
    }
    running_ = true;
    return true;
}

void AudioDevice::stop() {
    if (impl_ && impl_->initialised) {
        ma_device_uninit(&impl_->device);
        impl_->initialised = false;
    }
    running_ = false;
}

const char* AudioDevice::deviceName() const { return impl_->name; }

} // namespace steam

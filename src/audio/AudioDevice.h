#pragma once
// Realtime audio output through miniaudio; the callback drives the Simulator.

#include <memory>

namespace steam {

class Simulator;

class AudioDevice {
public:
    AudioDevice();
    ~AudioDevice();
    bool start(Simulator* sim, int sampleRate = 48000, int periodFrames = 256);
    void stop();
    bool running() const { return running_; }
    const char* deviceName() const;

    struct Impl; // public so the C callback can reach it

private:
    std::unique_ptr<Impl> impl_;
    bool running_ = false;
};

} // namespace steam

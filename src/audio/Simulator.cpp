#include "audio/Simulator.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace steam {

Simulator::Simulator(const EngineConfig& cfg, float sampleRate, int substeps)
    : fs_(sampleRate), substeps_(substeps), dt_(1.0 / (static_cast<double>(sampleRate) * substeps)) {
    engine_ = std::make_unique<Engine>(cfg);
    sound_ = std::make_unique<SoundModel>();
    sound_->init(cfg, fs_);
    mixShared_.distance = static_cast<float>(cfg.acoustic.listenerDistance);
    sound_->setMix(mixShared_);
}

Simulator::~Simulator() {
    delete pending_.exchange(nullptr);
    delete retired_.exchange(nullptr);
}

void Simulator::requestEngine(const EngineConfig& cfg) {
    // free a bundle the audio thread has finished with
    delete retired_.exchange(nullptr);
    auto* b = new Bundle;
    b->engine = std::make_unique<Engine>(cfg);
    b->sound = std::make_unique<SoundModel>();
    b->sound->init(cfg, fs_);
    {
        std::lock_guard<std::mutex> lk(mixMutex_);
        mixShared_.distance = static_cast<float>(cfg.acoustic.listenerDistance);
        b->sound->setMix(mixShared_);
    }
    delete pending_.exchange(b);
}

void Simulator::setMix(const SoundMix& m) {
    std::lock_guard<std::mutex> lk(mixMutex_);
    mixShared_ = m;
    mixDirty_ = true;
}

SoundMix Simulator::mix() const {
    std::lock_guard<std::mutex> lk(mixMutex_);
    return mixShared_;
}

void Simulator::swapPending() {
    Bundle* b = pending_.exchange(nullptr);
    if (!b) return;
    // move current objects into the bundle and hand it back for deletion on the UI thread
    std::swap(engine_, b->engine);
    std::swap(sound_, b->sound);
    delete retired_.exchange(b); // rare: previous retired bundle not yet collected
}

bool Simulator::fetchSnapshot(Snapshot& out) {
    if (!snapshots_.update()) return false;
    out = snapshots_.front();
    return true;
}

void Simulator::renderFrame(const ControlState& c, float& l, float& r) {
    for (int s = 0; s < substeps_; ++s) engine_->step(dt_, c);
    sound_->process(engine_->frame(), l, r);
}

void Simulator::process(float* out, int frames) {
    swapPending();
    if (mixDirty_.exchange(false)) {
        std::unique_lock<std::mutex> lk(mixMutex_, std::try_to_lock);
        if (lk.owns_lock()) sound_->setMix(mixShared_);
        else mixDirty_ = true;
    }
    processWith(controls_.load(), out, frames);
}

void Simulator::processWith(const ControlState& c, float* out, int frames) {
    const int snapInterval = static_cast<int>(fs_ / 120.0f);   // ~120 Hz UI snapshots
    const int teleInterval = static_cast<int>(fs_ / 4000.0f);  // ~4 kHz telemetry
    for (int i = 0; i < frames; ++i) {
        float l, r;
        renderFrame(c, l, r);
        out[2 * i] = l;
        out[2 * i + 1] = r;
        scope_.push(0.5f * (l + r));
        rmsAcc_ += 0.5 * (l * l + r * r);
        ++rmsCount_;

        if (++teleCounter_ >= teleInterval) {
            teleCounter_ = 0;
            TelemetrySample t;
            engine_->fillTelemetry(t);
            telemetry_.push(t);
        }
        if (++snapCounter_ >= snapInterval) {
            snapCounter_ = 0;
            lastRms_ = static_cast<float>(std::sqrt(rmsAcc_ / std::max(1, rmsCount_)));
            rmsAcc_ = 0;
            rmsCount_ = 0;
            Snapshot& s = snapshots_.back();
            engine_->fillSnapshot(s);
            s.controls = c;
            s.audioRms = lastRms_;
            snapshots_.publish();
        }
    }
}

bool writeWav(const char* path, const float* data, size_t frames, int channels, int sampleRate) {
    FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    const uint32_t dataBytes = static_cast<uint32_t>(frames * channels * 2);
    auto w32 = [f](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto w16 = [f](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); w32(36 + dataBytes);
    std::fwrite("WAVEfmt ", 1, 8, f); w32(16); w16(1); w16(static_cast<uint16_t>(channels));
    w32(static_cast<uint32_t>(sampleRate)); w32(static_cast<uint32_t>(sampleRate * channels * 2));
    w16(static_cast<uint16_t>(channels * 2)); w16(16);
    std::fwrite("data", 1, 4, f); w32(dataBytes);
    for (size_t i = 0; i < frames * channels; ++i) {
        float v = data[i];
        v = v > 1.0f ? 1.0f : (v < -1.0f ? -1.0f : v);
        const int16_t s = static_cast<int16_t>(std::lrint(v * 32767.0f));
        std::fwrite(&s, 2, 1, f);
    }
    std::fclose(f);
    return true;
}

} // namespace steam

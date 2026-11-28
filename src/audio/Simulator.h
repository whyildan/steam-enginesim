#pragma once
// Simulator = Engine + SoundModel, advanced sample by sample from the audio
// callback (or offline for WAV rendering). Physics runs at
// sampleRate * substeps so the exhaust pulses are sample-accurate.
//
// Thread model (realtime use):
//   UI thread   -> AtomicControls, requestPreset(), setMix() [atomic swap]
//   audio thread-> process(): steps physics + sound, publishes Snapshot
//                  (TripleBuffer), TelemetrySample stream and audio scope
//                  samples (SPSC rings). Never blocks, never allocates
//                  (except when swapping in a new engine requested by the UI,
//                  which is constructed on the UI thread).

#include "audio/SoundModel.h"
#include "core/Concurrency.h"
#include "core/Controls.h"
#include "physics/Engine.h"

#include <atomic>
#include <memory>
#include <mutex>

namespace steam {

class Simulator {
public:
    Simulator(const EngineConfig& cfg, float sampleRate, int substeps = 2);
    ~Simulator();

    // Audio thread: interleaved stereo float output.
    void process(float* out, int frames);
    // Same, but with controls supplied directly (offline rendering).
    void processWith(const ControlState& c, float* out, int frames);

    // UI thread API
    AtomicControls& controls() { return controls_; }
    void requestEngine(const EngineConfig& cfg); // builds on caller thread, swaps in audio thread
    void setMix(const SoundMix& m);
    SoundMix mix() const;
    bool fetchSnapshot(Snapshot& out);           // true if new
    TripleBuffer<Snapshot>& snapshots() { return snapshots_; }
    SpscRing<TelemetrySample, 8192>& telemetry() { return telemetry_; }
    SpscRing<float, 32768>& scope() { return scope_; }
    float sampleRate() const { return fs_; }

    const Engine& engine() const { return *engine_; } // offline use only

private:
    struct Bundle {
        std::unique_ptr<Engine> engine;
        std::unique_ptr<SoundModel> sound;
    };
    void renderFrame(const ControlState& c, float& l, float& r);
    void swapPending();

    float fs_;
    int substeps_;
    double dt_;
    std::unique_ptr<Engine> engine_;
    std::unique_ptr<SoundModel> sound_;
    AtomicControls controls_;

    std::atomic<Bundle*> pending_{nullptr};
    std::atomic<Bundle*> retired_{nullptr};

    mutable std::mutex mixMutex_;
    SoundMix mixShared_;
    std::atomic<bool> mixDirty_{false};

    TripleBuffer<Snapshot> snapshots_;
    SpscRing<TelemetrySample, 8192> telemetry_;
    SpscRing<float, 32768> scope_;
    int snapCounter_ = 0, teleCounter_ = 0;
    double rmsAcc_ = 0;
    int rmsCount_ = 0;
    float lastRms_ = 0;
};

// Minimal 16-bit PCM WAV writer for offline renders.
bool writeWav(const char* path, const float* interleaved, size_t frames, int channels, int sampleRate);

} // namespace steam

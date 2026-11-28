#pragma once

#include "app/EngineView.h"
#include "app/Widgets.h"
#include "audio/Simulator.h"
#include "core/Controls.h"
#include "physics/EngineConfig.h"

#include <deque>
#include <vector>

namespace steam {

class AudioDevice;

class Ui {
public:
    Ui(Simulator& sim, AudioDevice& audio, const EngineConfig& cfg, bool demo = false);
    void frame(float dt);

private:
    void pollData();
    void handleKeys(float dt);
    void controlsPanel();
    void configPanel();
    void gaugesPanel();
    void plotsPanel();
    void audioPanel();
    void loadPreset(int idx);
    void applyControls();

    Simulator& sim_;
    AudioDevice& audio_;
    EngineConfig cfg_;
    EngineConfig editCfg_;
    ControlState ctl_;
    SoundMix mix_;
    Snapshot snap_;
    EngineView view_;
    int presetIdx_ = 0;
    bool whistleHeld_ = false;
    bool demo_ = false;          // scripted demo drives the controls until the user takes over
    double demoStart_ = 0;
    float whistleValve_ = 1.0f;

    // histories
    std::deque<TelemetrySample> tele_;          // high-rate, last ~2 s
    std::vector<float> scope_;                  // last audio samples
    size_t scopePos_ = 0;
    struct Slow { float t, pBoiler, pChest, level, speed, rpm, power, exhaust; };
    std::deque<Slow> slow_;                     // ~30 s at 20 Hz
    float slowTimer_ = 0;
};

} // namespace steam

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
    void setupPanel();
    void gaugesPanel();
    void energyPanel();
    void plotsPanel();
    void audioPanel();
    void loadPreset(int idx);
    void applyConfig(const EngineConfig& cfg);
    void applyControls();

    Simulator& sim_;
    AudioDevice& audio_;
    EngineConfig cfg_;
    EngineConfig editCfg_;   // the user's edits (before scaleHardware)
    EngineConfig refCfg_;    // design the edits started from (the preset)
    bool autoAlternator_ = true;
    ControlState ctl_;
    SoundMix mix_;
    Snapshot snap_;
    EngineView view_;
    int presetIdx_ = 0;
    bool whistleHeld_ = false;
    float whistleValve_ = 1.0f;
    bool demo_ = false;
    bool controlsChanged_ = false;
    double coalAvg_ = 0, steamAvg_ = 0, effAvg_ = 0;

    std::deque<TelemetrySample> tele_;
    std::vector<float> scope_;
    size_t scopePos_ = 0;
    struct Slow { float t, pBoiler, kw, hz, volt, rpm, level; };
    std::deque<Slow> slow_;
    float slowTimer_ = 0;
};

} // namespace steam

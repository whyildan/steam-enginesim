#pragma once
// Operator controls. ControlState is a plain value; AtomicControls lets the UI
// thread write individual fields while the audio thread reads a snapshot.

#include <atomic>

namespace steam {

struct ControlState {
    float regulator  = 0.0f;  // 0..1 throttle
    float reverser   = 0.75f; // -1..1 (cut-off / direction)
    float firing     = 0.35f; // 0..1 firing rate
    float blower     = 0.2f;  // 0..1 steam blower in the chimney (loco)
    float damper     = 1.0f;  // 0..1 ashpan / flue damper: throttles all combustion air
    float feedValve  = 0.6f;  // 0..1 water regulating valve of the injector / feed pump
    float whistle    = 0.0f;  // 0..1 whistle valve
    float brake      = 0.0f;  // 0..1 train brake (loco) / mill load (stationary)
    float grade      = 0.0f;  // % gradient (loco)
    bool  injector   = false;
    bool  drainCocks = true;
    bool  governor   = true;  // stationary only
    bool  wetRail    = false;
    bool  sanding    = false;
};

struct AtomicControls {
    std::atomic<float> regulator{0}, reverser{0.75f}, firing{0.35f}, blower{0.2f},
                       damper{1.0f}, feedValve{0.6f}, whistle{0}, brake{0}, grade{0};
    std::atomic<bool> injector{false}, drainCocks{true}, governor{true}, wetRail{false}, sanding{false};

    void store(const ControlState& c) {
        regulator = c.regulator; reverser = c.reverser; firing = c.firing; blower = c.blower;
        damper = c.damper; feedValve = c.feedValve;
        whistle = c.whistle; brake = c.brake; grade = c.grade;
        injector = c.injector; drainCocks = c.drainCocks; governor = c.governor;
        wetRail = c.wetRail; sanding = c.sanding;
    }
    ControlState load() const {
        ControlState c;
        c.regulator = regulator; c.reverser = reverser; c.firing = firing; c.blower = blower;
        c.damper = damper; c.feedValve = feedValve;
        c.whistle = whistle; c.brake = brake; c.grade = grade;
        c.injector = injector; c.drainCocks = drainCocks; c.governor = governor;
        c.wetRail = wetRail; c.sanding = sanding;
        return c;
    }
};

} // namespace steam

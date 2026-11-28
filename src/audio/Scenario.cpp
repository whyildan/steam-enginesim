#include "audio/Scenario.h"

#include <algorithm>

namespace steam {

namespace {
float ramp(double t, double t0, double t1, float a, float b) {
    if (t <= t0) return a;
    if (t >= t1) return b;
    return a + static_cast<float>((t - t0) / (t1 - t0)) * (b - a);
}
bool within(double t, double a, double b) { return t >= a && t < b; }
} // namespace

ControlState scenarioControls(const EngineConfig& cfg, double t) {
    ControlState c;
    c.autoFire = true;
    c.autoFeed = true;
    c.damper = 1.0f;
    c.governor = true;
    c.cutoff = 0.6f;
    c.cutoffLP = 0.6f;
    // start-up hooter, open the stop valve with the drain cocks open
    c.whistle = within(t, 1.0, 3.5) ? 1.0f : 0.0f;
    c.regulator = ramp(t, 4.0, 10.0, 0.0f, 1.0f);
    c.drainCocks = t < 14.0;
    // close the breaker: the operator retries every second until the set is in range
    // (closing an already closed breaker does nothing)
    c.breakerClose = t >= 22.0 ? 1 + static_cast<int>(std::min(t, 54.0) - 22.0) : 0;
    // load: lamps, then demand, motor start, heater
    c.lamps = t >= 40.0;
    c.demandKw = ramp(t, 44.0, 52.0, 0.0f, 60.0f);
    c.motor = t >= 56.0;
    c.heater = t >= 62.0;
    // overload: push demand past what the engine can give -> frequency falls, trip
    const float overload = static_cast<float>(cfg.alternator.ratedKVA) * 1.1f;
    if (t >= 68.0) c.demandKw = ramp(t, 68.0, 72.0, 60.0f, overload);
    // recovery: operator sheds load, resets and recloses
    if (t >= 84.0) {
        c.demandKw = 40.0f;
        c.heater = false;
        c.motor = false;
        c.resetTrips = 1;
        c.breakerClose = 40 + static_cast<int>(std::min(t, 94.0) - 84.0);
    }
    c.whistle = std::max(c.whistle, within(t, 96.0, 98.0) ? 1.0f : 0.0f);
    return c;
}

} // namespace steam

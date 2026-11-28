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

ControlState scenarioControls(EngineType type, double t) {
    ControlState c;
    if (type == EngineType::Locomotive) {
        // stand, two whistle blasts, start with drain cocks open in full gear,
        // close cocks, notch up as the train gathers speed, long whistle.
        c.firing = 0.55f;
        c.blower = t < 4.0 ? 0.6f : 0.15f;
        c.whistle = (within(t, 1.0, 1.6) || within(t, 2.0, 3.2)) ? 1.0f : 0.0f;
        c.reverser = t < 16.0 ? 1.0f : (t < 26.0 ? 0.45f : 0.30f);
        c.regulator = std::max(ramp(t, 3.5, 5.0, 0.0f, 0.35f), ramp(t, 9.0, 11.0, 0.35f, 0.75f));
        if (t < 3.5) c.regulator = 0.0f;
        c.drainCocks = t < 9.0;
        c.whistle = std::max(c.whistle, within(t, 30.0, 32.5) ? 1.0f : 0.0f);
        c.injector = within(t, 20.0, 27.0);
    } else {
        // mill: hooter, open the stop valve gradually with drain cocks open,
        // governor takes over, load steps.
        c.firing = 0.6f;
        c.blower = 0.0f;
        c.damper = 0.6f;
        c.whistle = within(t, 1.0, 4.0) ? 1.0f : 0.0f;
        c.regulator = ramp(t, 5.0, 12.0, 0.0f, 1.0f);
        c.reverser = 0.6f;
        c.drainCocks = t < 14.0;
        c.governor = true;
        c.brake = t < 25.0 ? 0.25f : 0.45f; // mill load
        c.injector = within(t, 30.0, 36.0);
    }
    return c;
}

} // namespace steam

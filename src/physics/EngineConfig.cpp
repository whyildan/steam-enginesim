#include "physics/EngineConfig.h"

#include "core/Constants.h"

namespace steam {

const char* layoutName(Layout l) {
    switch (l) {
        case Layout::Single: return "Single cylinder";
        case Layout::Twin: return "Twin (2 x simple, 90 deg)";
        case Layout::TandemCompound: return "Tandem compound (HP + LP)";
    }
    return "";
}

std::vector<double> EngineConfig::cylinderPhases() const {
    switch (layout) {
        case Layout::Single: return {0.0};
        case Layout::Twin: return {0.0, 0.5 * kPi};
        case Layout::TandemCompound: return {0.0, 0.0};
    }
    return {0.0};
}

namespace {
// Lancashire boiler + horizontal engine house shared by all presets.
EngineConfig base() {
    EngineConfig c;
    c.boiler.barrelRadius = 1.05;
    c.boiler.barrelLength = 8.0;
    c.boiler.metalMass = 24000;
    c.boiler.initialPressure = 8.6e5;
    c.boiler.initialLevel = 0.72;
    c.boiler.safetySetGauge = 8.5e5;
    c.boiler.safetyArea = 0.0025;
    c.boiler.crownSheetLevel = 0.55;   // top of the furnace flues

    CylinderConfig& h = c.hp;
    h.bore = 0.40;
    h.stroke = 0.90;
    h.rodLength = 2.25;
    h.pistonRodDiam = 0.07;
    h.clearanceFrac = 0.06;
    h.drainCockArea = 1.0e-4;
    h.valve.steamLap = 0.022;
    h.valve.lead = 0.004;
    h.valve.maxHalfTravel = 0.055;
    h.valve.portWidth = 0.033;
    h.valve.portLength = 0.34;
    c.lp = h;
    return c;
}
} // namespace

EngineConfig Presets::basic() {
    EngineConfig c = base();
    c.name = "Basic: single cylinder, non-condensing";
    c.layout = Layout::Single;
    return c;
}

EngineConfig Presets::improved() {
    EngineConfig c = base();
    c.name = "Improved: twin cylinders, superheater, feed heater";
    c.layout = Layout::Twin;
    c.hp.bore = 0.30;
    c.hp.valve.portLength = 0.26;
    c.lp = c.hp;
    c.firebox.superheater.enabled = true;
    c.feedHeater.enabled = true;
    return c;
}

EngineConfig Presets::best() {
    EngineConfig c = base();
    c.name = "Best: tandem compound, superheater, condenser";
    c.layout = Layout::TandemCompound;
    c.hp.bore = 0.34;
    c.hp.valve.portLength = 0.29;
    c.lp.bore = 0.56;                 // area ratio ~2.7
    c.lp.valve.portLength = 0.46;
    c.lp.valve.portWidth = 0.04;
    c.lp.valve.maxHalfTravel = 0.065;
    c.lp.valve.steamLap = 0.024;
    c.firebox.superheater.enabled = true;
    c.condenser.enabled = true;
    c.feedHeater.enabled = true;
    return c;
}

EngineConfig Presets::byName(const std::string& name) {
    if (name == "improved") return improved();
    if (name == "best") return best();
    return basic();
}

const std::vector<std::string>& Presets::names() {
    static const std::vector<std::string> n{"basic", "improved", "best"};
    return n;
}

} // namespace steam

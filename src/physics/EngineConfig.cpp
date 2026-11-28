#include "physics/EngineConfig.h"

#include "core/Constants.h"

#include <algorithm>
#include <cmath>

namespace steam {

const char* lubricationName(Lubrication l) {
    return l == Lubrication::Forced ? "Forced (oil pump)" : "Drip / sight-feed";
}

double EngineConfig::ratedEngineRpm() const {
    return 60.0 * alternator.ratedFreq / alternator.polePairs / alternator.beltRatio;
}

void setEngineRpm(EngineConfig& c, double rpm, bool direct) {
    rpm = std::clamp(rpm, 20.0, 1000.0);
    AlternatorConfig& a = c.alternator;
    if (direct) {
        a.polePairs = std::clamp(static_cast<int>(std::lround(60.0 * a.ratedFreq / rpm)), 1, 60);
        a.beltRatio = 1.0;
    } else {
        a.beltRatio = std::clamp(60.0 * a.ratedFreq / a.polePairs / rpm, 1.01, 80.0);
    }
}

EngineConfig scaleHardware(const EngineConfig& ref, const EngineConfig& e, bool autoAlternator) {
    EngineConfig c = e;
    // keeps an explicit edit, otherwise re-derives the value from the reference
    auto sc = [](double& out, double edited, double refV, double factor) {
        if (std::abs(edited - refV) <= 1e-9 * std::abs(refV)) out = refV * factor;
    };
    const double n = c.ratedEngineRpm() / ref.ratedEngineRpm();   // speed ratio

    auto scaleCyl = [&](CylinderConfig& o, const CylinderConfig& ed, const CylinderConfig& r) {
        const double b = ed.bore / r.bore, s = ed.stroke / r.stroke;
        // port area ~ piston area x piston speed; the port length follows the
        // bore, so the opening (and the whole valve motion with it) ~ s n.
        const double k = std::clamp(s * n, 0.25, 10.0);
        sc(o.valve.portLength, ed.valve.portLength, r.valve.portLength, b);
        sc(o.valve.portWidth, ed.valve.portWidth, r.valve.portWidth, k);
        sc(o.valve.maxHalfTravel, ed.valve.maxHalfTravel, r.valve.maxHalfTravel, k);
        sc(o.valve.steamLap, ed.valve.steamLap, r.valve.steamLap, k);
        sc(o.valve.exhaustLap, ed.valve.exhaustLap, r.valve.exhaustLap, k);
        sc(o.valve.lead, ed.valve.lead, r.valve.lead, k);
        sc(o.rodLength, ed.rodLength, r.rodLength, s);
        sc(o.pistonRodDiam, ed.pistonRodDiam, r.pistonRodDiam, b);
        sc(o.drainCockArea, ed.drainCockArea, r.drainCockArea, b * b);
        sc(o.wallCapacity, ed.wallCapacity, r.wallCapacity, std::pow(b * b * s, 2.0 / 3.0));
        return b * b * s;   // swept-volume ratio
    };
    const double vh = scaleCyl(c.hp, e.hp, ref.hp);
    const double vl = scaleCyl(c.lp, e.lp, ref.lp);
    const bool compound = c.layout == Layout::TandemCompound;
    const double vExh = compound ? vl : vh;
    // number of cylinders taking steam from the chest
    const double cylF = static_cast<double>(c.layout == Layout::Twin ? 2 : 1) / (ref.layout == Layout::Twin ? 2 : 1);

    sc(c.steamChestVolume, e.steamChestVolume, ref.steamChestVolume, vh * cylF);
    sc(c.receiverVolume, e.receiverVolume, ref.receiverVolume, vl);
    sc(c.exhaustVolume, e.exhaustVolume, ref.exhaustVolume, vExh * cylF);
    sc(c.regulatorArea, e.regulatorArea, ref.regulatorArea, vh * cylF * n);
    sc(c.exhaustPipeArea, e.exhaustPipeArea, ref.exhaustPipeArea, vExh * cylF * n);
    sc(c.condenser.pipeArea, e.condenser.pipeArea, ref.condenser.pipeArea, vExh * cylF * n);

    // --- boiler side: a battery of identical boilers ------------------------------
    const double f = e.firebox.maxFiringRate / ref.firebox.maxFiringRate;
    sc(c.firebox.fireboxArea, e.firebox.fireboxArea, ref.firebox.fireboxArea, f);
    sc(c.firebox.thermalCapacity, e.firebox.thermalCapacity, ref.firebox.thermalCapacity, f);
    sc(c.firebox.initialBurn, e.firebox.initialBurn, ref.firebox.initialBurn, f);
    sc(c.firebox.initialBed, e.firebox.initialBed, ref.firebox.initialBed, f);
    sc(c.firebox.maxBed, e.firebox.maxBed, ref.firebox.maxBed, f);
    sc(c.firebox.naturalAir, e.firebox.naturalAir, ref.firebox.naturalAir, f);
    sc(c.firebox.superheater.uaPerSize, e.firebox.superheater.uaPerSize, ref.firebox.superheater.uaPerSize, f);
    sc(c.boiler.barrelLength, e.boiler.barrelLength, ref.boiler.barrelLength, f);
    sc(c.boiler.metalMass, e.boiler.metalMass, ref.boiler.metalMass, f);
    sc(c.boiler.safetyArea, e.boiler.safetyArea, ref.boiler.safetyArea, f);
    sc(c.injectorFlow, e.injectorFlow, ref.injectorFlow, f);
    sc(c.condenser.UA, e.condenser.UA, ref.condenser.UA, f);
    sc(c.condenser.coolingFlowMax, e.condenser.coolingFlowMax, ref.condenser.coolingFlowMax, f);
    sc(c.condenser.shellVolume, e.condenser.shellVolume, ref.condenser.shellVolume, f);
    c.boilerCount = std::max(1, static_cast<int>(std::lround(ref.boilerCount * f)));

    // --- power scale: the smaller of what the engine can swallow and the boiler can raise
    const double pr = (e.boiler.safetySetGauge + kPatm) / (ref.boiler.safetySetGauge + kPatm);
    const double engineScale = vh * cylF * n * pr;
    const double powerScale = std::max(0.05, std::min(engineScale, f * std::sqrt(pr)));

    if (autoAlternator) {
        const double kva = ref.alternator.ratedKVA * powerScale;
        c.alternator.ratedKVA = std::clamp(std::round(kva / 5.0) * 5.0, 20.0, 5000.0);
    }
    const double kvaR = c.alternator.ratedKVA / ref.alternator.ratedKVA;
    const double ppR = static_cast<double>(c.alternator.polePairs) / ref.alternator.polePairs;
    // same inertia constant H: J ~ S / w_gen^2
    sc(c.alternator.rotorInertia, e.alternator.rotorInertia, ref.alternator.rotorInertia, kvaR * ppR * ppR);
    sc(c.load.maxDemandKw, e.load.maxDemandKw, ref.load.maxDemandKw, kvaR);
    // flywheel: same stored energy per kW of rating -> same governing behaviour
    sc(c.mech.flywheelInertia, e.mech.flywheelInertia, ref.mech.flywheelInertia, powerScale / (n * n));
    // friction: torque ~ engine force, viscous power ~ engine power
    sc(c.mech.frictionTorque, e.mech.frictionTorque, ref.mech.frictionTorque, engineScale / n);
    sc(c.mech.viscous, e.mech.viscous, ref.mech.viscous, engineScale / (n * n));
    return c;
}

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
    c.key = "basic";
    c.layout = Layout::Single;
    return c;
}

EngineConfig Presets::improved() {
    EngineConfig c = base();
    c.name = "Improved: twin cylinders, superheater, feed heater";
    c.key = "improved";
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
    c.key = "best";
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

EngineConfig Presets::highSpeed() {
    // Enclosed high-speed compound of the 1890s-1900s (Belliss & Morcom / Willans
    // type): short stroke, forced lubrication, coupled straight to a many-pole
    // alternator. Derived from the compound design with the same sizing rules
    // the sandbox uses.
    EngineConfig ref = best();
    ref.firebox.superheater.enabled = false;
    ref.condenser.enabled = false;
    EngineConfig e = ref;
    e.hp.bore = 0.26;
    e.lp.bore = 0.43;                 // area ratio ~2.7
    e.hp.stroke = e.lp.stroke = 0.25;
    setEngineRpm(e, 500.0, true);     // 6 pole pairs (12-pole alternator) at 500 rpm
    EngineConfig c = scaleHardware(ref, e, true);
    c.lubrication = Lubrication::Forced;
    c.feedHeater.enabled = true;
    c.name = "High-speed: enclosed compound, 500 rpm direct-coupled";
    c.key = "highspeed";
    c.acoustic.rodKnockFreq = 260.0;  // smaller, stiffer running gear
    c.acoustic.chimneyLength = 5.0;
    return c;
}

EngineConfig Presets::byName(const std::string& name) {
    if (name == "improved") return improved();
    if (name == "best") return best();
    if (name == "highspeed" || name == "high-speed") return highSpeed();
    return basic();
}

const std::vector<std::string>& Presets::names() {
    static const std::vector<std::string> n{"basic", "improved", "best", "highspeed"};
    return n;
}

} // namespace steam

#include "physics/EngineConfig.h"

#include "core/Constants.h"
#include "physics/IF97.h"
#include "physics/Orifice.h"
#include "physics/SteamTables.h"

#include <algorithm>
#include <cmath>

namespace steam {

const char* lubricationName(Lubrication l) {
    return l == Lubrication::Forced ? "Forced (oil pump)" : "Drip / sight-feed";
}

const char* boilerTypeName(BoilerType t) {
    switch (t) {
        case BoilerType::Lancashire: return "Lancashire";
        case BoilerType::Locomotive: return "Locomotive-type";
        case BoilerType::ScotchMarine: return "Scotch marine (3-pass)";
        case BoilerType::WaterTube: return "Water-tube (B&W)";
        case BoilerType::OnceThrough: return "Once-through (Benson)";
    }
    return "";
}

double unitFiringRate(BoilerType t) {
    switch (t) {
        case BoilerType::Lancashire: return 0.10;
        case BoilerType::Locomotive: return 0.15;
        case BoilerType::ScotchMarine: return 0.12;
        case BoilerType::WaterTube: return 0.35;
        case BoilerType::OnceThrough: return 1.5;
    }
    return 0.1;
}

void boilerEfficiencyRange(BoilerType t, double& lo, double& hi) {
    switch (t) {
        case BoilerType::Lancashire: lo = 0.65; hi = 0.75; return;
        case BoilerType::Locomotive: lo = 0.70; hi = 0.80; return;
        case BoilerType::ScotchMarine: lo = 0.80; hi = 0.88; return;
        case BoilerType::WaterTube: lo = 0.85; hi = 0.92; return;
        case BoilerType::OnceThrough: lo = 0.90; hi = 0.94; return;
    }
    lo = hi = 0;
}

double EngineConfig::maxSafetyGauge() const {
    const double engine = primeMover == PrimeMover::Reciprocating ? 60.0e5 : 1.0e9;
    return std::min(boiler.maxPressureGauge, engine);
}

void applyBoilerType(EngineConfig& c, BoilerType t) {
    const bool sh = c.firebox.superheater.enabled;
    const double shSize = c.firebox.superheater.size;
    const double setP = c.boiler.safetySetGauge;
    BoilerConfig b;                // per-unit boiler at 0.1 kg/s coal
    FireboxConfig f;               // per-unit furnace
    b.feedTemperature = c.boiler.feedTemperature;
    switch (t) {
        case BoilerType::Lancashire:
            // two internal flues in a 2.1 m x 8 m shell; huge water store, chimney draught,
            // hand firing (1911 Britannica; Green's economiser optional)
            b.barrelRadius = 1.05; b.barrelLength = 8.0; b.metalMass = 24000;
            b.initialLevel = 0.72; b.crownSheetLevel = 0.55; b.safetyArea = 0.0025;
            b.maxPressureGauge = 16.0e5;
            f.fireboxArea = 7.0; f.tubeNTU = 3.0; f.airFuelRatio = 14.0;
            f.combustionEff = 0.85; f.fryK = 0.03; f.draught = Draught::Chimney;
            f.thermalCapacity = 4.0e5;
            f.economizer.ua = 1500.0;
            break;
        case BoilerType::Locomotive:
            // firebox + barrel of small fire tubes; little water, crown sheet close to the
            // water line, blast-pipe draught; efficiency falls fast with firing (Fry)
            b.barrelRadius = 0.80; b.barrelLength = 5.0; b.extraWaterVolume = 1.2; b.metalMass = 16000;
            b.initialLevel = 0.80; b.crownSheetLevel = 0.64; b.safetyArea = 0.0025;
            b.bubbleResidence = 0.6; b.maxPressureGauge = 20.0e5;
            f.fireboxArea = 9.0; f.tubeNTU = 3.0; f.airFuelRatio = 13.0;
            f.combustionEff = 0.95; f.fryK = 0.12; f.draught = Draught::Blast; f.blastCoeff = 1.75;
            f.thermalCapacity = 2.5e5; f.ignitionTime = 6.0;
            f.economizer.ua = 1500.0;
            break;
        case BoilerType::ScotchMarine:
            // wide short shell, corrugated furnace, wet-back chamber, 3 gas passes,
            // forced draught (Spirax Sarco; Hurst >= 81 %)
            b.barrelRadius = 1.70; b.barrelLength = 3.6; b.metalMass = 20000;
            b.initialLevel = 0.76; b.crownSheetLevel = 0.64; b.safetyArea = 0.0025;
            b.maxPressureGauge = 25.0e5;
            f.fireboxArea = 10.0; f.tubeNTU = 4.2; f.airFuelRatio = 12.5;
            f.combustionEff = 0.96; f.fryK = 0.04; f.draught = Draught::Fan;
            f.thermalCapacity = 2.0e5;
            f.economizer.ua = 1500.0;
            break;
        case BoilerType::WaterTube:
            // steam drum over an inclined tube bank (B&W), chain-grate stoker, fans,
            // economizer as standard
            b.barrelRadius = 0.60; b.barrelLength = 5.0; b.extraWaterVolume = 3.0; b.metalMass = 18000;
            b.initialLevel = 0.50; b.crownSheetLevel = 0.25; b.safetyArea = 0.0025;
            b.bubbleResidence = 1.6; b.maxPressureGauge = 150.0e5;
            f.fireboxArea = 14.0; f.tubeNTU = 4.2; f.airFuelRatio = 12.5;
            f.combustionEff = 0.965; f.fryK = 0.02; f.draught = Draught::Fan;
            f.thermalCapacity = 6.0e5;
            f.economizer.enabled = true; f.economizer.ua = 2500.0;
            break;
        case BoilerType::OnceThrough:
            // drumless forced-flow boiler, pulverised coal, economizer + air heater (Phase D)
            b.barrelRadius = 0.30; b.barrelLength = 4.0; b.extraWaterVolume = 1.0; b.metalMass = 15000;
            b.initialLevel = 0.5; b.crownSheetLevel = 0.2; b.safetyArea = 0.0025;
            b.bubbleResidence = 1.0; b.maxPressureGauge = 250.0e5;
            f.fireboxArea = 16.0; f.tubeNTU = 5.0; f.airFuelRatio = 11.5;
            f.combustionEff = 0.97; f.fryK = 0.01; f.draught = Draught::Fan;
            f.thermalCapacity = 3.0e5; f.ignitionTime = 2.0;
            f.economizer.enabled = true; f.economizer.ua = 3000.0;
            break;
    }
    f.maxFiringRate = 0.10;
    f.naturalAir = f.maxFiringRate * (f.airFuelRatio + 1.0);
    f.superheater.enabled = sh;
    f.superheater.size = shSize;
    b.safetySetGauge = std::min(setP, std::min(b.maxPressureGauge, c.primeMover == PrimeMover::Reciprocating ? 60.0e5 : 1e9));
    b.initialPressure = std::min(c.boiler.initialPressure, b.safetySetGauge + kPatm);
    c.boiler = b;
    c.firebox = f;
    c.boilerType = t;
}

void fitTurbine(EngineConfig& c, double etaDesign) {
    c.primeMover = PrimeMover::Turbine;
    c.condenser.enabled = true;
    setEngineRpm(c, 3000.0, true);              // 2-pole alternator on the turbine shaft
    TurbineConfig& t = c.turbine;
    t.etaDesign = etaDesign;
    t.ratedRpm = 3000.0;
    const double p0 = c.boiler.safetySetGauge + kPatm - 0.4e5;   // automatic fireman target
    double lo, hi;
    boilerEfficiencyRange(c.boilerType, lo, hi);
    const bool ot = c.boilerType == BoilerType::OnceThrough;
    const double sh = c.firebox.superheater.enabled ? 60.0 + 90.0 * std::min(1.5, c.firebox.superheater.size) : 1.0;
    const double T0 = ot ? c.onceThrough.designTemp : SteamTables::tSat(std::min(p0, 16.5e6)) + sh;
    const double hSteam = IF97::props(p0, T0).h;
    const double steamMax = c.firebox.maxFiringRate * c.firebox.lhv * 0.5 * (lo + hi) / std::max(1.0e6, hSteam - 2.0e5);
    t.designFlow = 0.85 * steamMax;
    t.p1Design = 0.93 * p0;
    t.T1Design = T0;
    t.p2Design = 0.12e5;
    // valve: passes the design flow with a 7 % drop when fully open
    const IF97::State in = IF97::props(p0, T0);
    const double rho0 = 1.0 / in.v;
    const double unit = Orifice::massFlow(1.0, 0.9, {p0, rho0}, {t.p1Design, rho0 * 0.93}, 1.3);
    t.valveArea = t.designFlow / std::max(unit, 1e-9);
    // design power -> alternator rating, rotor inertia (H ~ 4 s with the alternator)
    const IF97::Expansion e = IF97::isentropic(t.p2Design, IF97::props(t.p1Design, T0).s);
    const double pKw = t.designFlow * etaDesign * (in.h - e.h) / 1000.0;
    c.alternator.ratedKVA = std::clamp(std::round(1.2 * pKw / 5.0) * 5.0, 50.0, 1.0e6);
    c.load.maxDemandKw = c.alternator.ratedKVA;
    const double S = c.alternator.ratedKVA * 1e3;
    const double w = 3000.0 * kTwoPi / 60.0;
    c.alternator.rotorInertia = 2.0 * 1.5 * S / (w * w);   // alternator H ~ 1.5 s
    c.mech.flywheelInertia = 2.0 * 2.5 * S / (w * w);      // turbine rotor H ~ 2.5 s
    c.mech.frictionTorque = 0.002 * S / w;                 // bearings + windage ~ 1 %
    c.mech.viscous = 0.008 * S / (w * w);
    c.protection.overspeedPu = 1.10;
    c.lubrication = Lubrication::Forced;
    // surface condenser sized for the turbine's exhaust (about 12 K terminal difference)
    c.condenser.UA = std::max(c.condenser.UA, t.designFlow * 2.3e6 / 12.0);
    c.condenser.coolingFlowMax = std::max(c.condenser.coolingFlowMax, t.designFlow * 2.3e6 / (4186.0 * 9.0));
    c.condenser.pipeArea = std::max(c.condenser.pipeArea, 0.3 * t.designFlow);
}

double EngineConfig::ratedEngineRpm() const {
    return 60.0 * alternator.ratedFreq / alternator.polePairs / alternator.beltRatio;
}

void setEngineRpm(EngineConfig& c, double rpm, bool direct) {
    rpm = std::clamp(rpm, 20.0, 3600.0);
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
    EngineConfig rebased;
    const EngineConfig* rb = &ref;
    if (e.boilerType != ref.boilerType) {   // compare against the new type's own design
        rebased = ref;
        applyBoilerType(rebased, e.boilerType);
        rb = &rebased;
    }
    const EngineConfig& r = *rb;
    const double f = e.firebox.maxFiringRate / r.firebox.maxFiringRate;
    sc(c.firebox.fireboxArea, e.firebox.fireboxArea, r.firebox.fireboxArea, f);
    sc(c.firebox.thermalCapacity, e.firebox.thermalCapacity, r.firebox.thermalCapacity, f);
    sc(c.firebox.initialBurn, e.firebox.initialBurn, r.firebox.initialBurn, f);
    sc(c.firebox.initialBed, e.firebox.initialBed, r.firebox.initialBed, f);
    sc(c.firebox.maxBed, e.firebox.maxBed, r.firebox.maxBed, f);
    sc(c.firebox.naturalAir, e.firebox.naturalAir, r.firebox.naturalAir, f);
    sc(c.firebox.economizer.ua, e.firebox.economizer.ua, r.firebox.economizer.ua, f);
    sc(c.firebox.superheater.uaPerSize, e.firebox.superheater.uaPerSize, r.firebox.superheater.uaPerSize, f);
    sc(c.boiler.barrelLength, e.boiler.barrelLength, r.boiler.barrelLength, f);
    sc(c.boiler.metalMass, e.boiler.metalMass, r.boiler.metalMass, f);
    sc(c.boiler.extraWaterVolume, e.boiler.extraWaterVolume, r.boiler.extraWaterVolume, f);
    sc(c.boiler.safetyArea, e.boiler.safetyArea, r.boiler.safetyArea, f);
    sc(c.injectorFlow, e.injectorFlow, r.injectorFlow, f);
    sc(c.condenser.UA, e.condenser.UA, r.condenser.UA, f);
    sc(c.condenser.coolingFlowMax, e.condenser.coolingFlowMax, r.condenser.coolingFlowMax, f);
    sc(c.condenser.shellVolume, e.condenser.shellVolume, r.condenser.shellVolume, f);
    c.boilerCount = std::max(1, static_cast<int>(std::ceil(e.firebox.maxFiringRate / unitFiringRate(e.boilerType) - 0.05)));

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
    c.boiler.safetySetGauge = 8.5e5;
    c.boiler.initialPressure = 8.6e5;
    applyBoilerType(c, BoilerType::Lancashire);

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

bool boilerTypeFromName(const std::string& n, BoilerType& t) {
    if (n == "lancashire") t = BoilerType::Lancashire;
    else if (n == "locomotive" || n == "loco") t = BoilerType::Locomotive;
    else if (n == "scotch" || n == "scotchmarine") t = BoilerType::ScotchMarine;
    else if (n == "watertube" || n == "bw") t = BoilerType::WaterTube;
    else if (n == "oncethrough" || n == "benson") t = BoilerType::OnceThrough;
    else return false;
    return true;
}

EngineConfig Presets::turbineEarly() {
    // Parsons condensing turbo-alternator of about 1900 on the Lancashire boilers
    // (moderate superheat; small, early blading -> eta ~ 0.6)
    EngineConfig c = base();
    c.boiler.safetySetGauge = 10.0e5;
    c.boiler.initialPressure = 10.6e5;
    c.firebox.superheater.enabled = true;
    c.firebox.superheater.size = 1.0;
    fitTurbine(c, 0.60);
    c.name = "Turbine: Lancashire boilers + early Parsons turbine";
    c.key = "turbine";
    return c;
}

EngineConfig Presets::turbineWaterTube() {
    EngineConfig c = base();
    c.boiler.safetySetGauge = 40.0e5;
    c.boiler.initialPressure = 39.0e5;
    c.primeMover = PrimeMover::Turbine;         // no piston-engine pressure cap
    c.firebox.superheater.enabled = true;
    c.firebox.superheater.size = 1.5;
    applyBoilerType(c, BoilerType::WaterTube);
    c.feedHeater.enabled = true;
    fitTurbine(c, 0.80);
    c.name = "Turbine: water-tube boiler 40 bar + multi-stage turbine";
    c.key = "turbinewt";
    return c;
}

EngineConfig Presets::supercritical() {
    // Benson-type once-through boiler at supercritical pressure feeding a modern
    // condensing turbine (cf. Philo 6, 1957: 310 bar / 621 C; here 250 bar / 540 C,
    // no reheat, no regenerative feed heating)
    EngineConfig ref = base();
    ref.primeMover = PrimeMover::Turbine;
    ref.boiler.safetySetGauge = 250.0e5;
    ref.boiler.initialPressure = 250.0e5;
    EngineConfig e = ref;
    applyBoilerType(e, BoilerType::OnceThrough);
    e.firebox.maxFiringRate = 0.30;              // 1.1 t/h of pulverised coal
    EngineConfig c = scaleHardware(ref, e, false);
    c.firebox.superheater.enabled = false;       // the once-through boiler superheats in its own pass
    c.feedHeater.enabled = true;
    c.onceThrough.designTemp = 813.15;
    fitTurbine(c, 0.86);
    c.injectorFlow = 1.8 * c.turbine.designFlow;
    c.name = "Supercritical: once-through boiler 250 bar + modern turbine";
    c.key = "supercritical";
    return c;
}

EngineConfig Presets::byName(const std::string& full) {
    // "preset:boiler" swaps the boiler type of a preset (same firing capacity)
    const auto colon = full.find(':');
    if (colon != std::string::npos) {
        const EngineConfig ref = byName(full.substr(0, colon));
        BoilerType t;
        if (!boilerTypeFromName(full.substr(colon + 1), t)) return ref;
        EngineConfig e = ref;
        const double firing = e.firebox.maxFiringRate;
        applyBoilerType(e, t);
        e.firebox.maxFiringRate = firing;
        EngineConfig c = scaleHardware(ref, e, false);
        c.name = ref.name + " / " + boilerTypeName(t);
        return c;
    }
    const std::string& name = full;
    if (name == "improved") return improved();
    if (name == "best") return best();
    if (name == "highspeed" || name == "high-speed") return highSpeed();
    if (name == "turbine") return turbineEarly();
    if (name == "turbinewt") return turbineWaterTube();
    if (name == "supercritical") return supercritical();
    return basic();
}

const std::vector<std::string>& Presets::names() {
    static const std::vector<std::string> n{"basic", "improved", "best", "highspeed", "turbine", "turbinewt", "supercritical"};
    return n;
}

} // namespace steam

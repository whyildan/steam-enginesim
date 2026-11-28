#include "physics/Bench.h"

#include "physics/Engine.h"
#include "physics/Firebox.h"
#include "physics/SteamTables.h"

#include <algorithm>
#include <cmath>

namespace steam {

namespace {
// Coal burn [kg/s] at which the furnace delivers `heatNeed` [W] to water + superheater
// in steady state. The boiler stores so much heat that a plant run of a few minutes
// never reaches thermal equilibrium, so the coal rate is evaluated from the steam
// actually used and the furnace model at equilibrium.
double steadyCoal(const FireboxConfig& fc, double heatNeed, double waterT, double steamFlow,
                  double feedTemp, double exhaustFlow) {
    auto heatAt = [&](double firing, double& burn) {
        Firebox f(fc);
        FireboxInputs in{firing, 1.0, waterT, steamFlow};
        in.exhaustFlow = exhaustFlow;
        in.feedFlow = steamFlow;
        in.feedTemp = feedTemp;
        in.feedMaxTemp = waterT - 15.0;
        double q = 0;
        for (int i = 0; i < 150000; ++i) q = f.step(0.01, in); // 1500 s (brickwork settles slowly)
        burn = f.burnRate();
        return q + f.superheatPower() + f.economizerPower();
    };
    double lo = 0.0, hi = 1.0, burn = 0.0;
    if (heatAt(hi, burn) < heatNeed) return -1.0; // beyond the furnace's capacity
    for (int it = 0; it < 18; ++it) {
        const double mid = 0.5 * (lo + hi);
        if (heatAt(mid, burn) < heatNeed) lo = mid; else hi = mid;
    }
    heatAt(hi, burn);
    return burn;
}
} // namespace

Bottleneck liveBottleneck(const Snapshot& s) {
    const double target = s.safetySetAbs - 0.4e5;
    const bool wideOpen = s.governorThrottle > 0.97 && s.controls.regulator > 0.98;
    if (s.bearingTrip)
        return {"Hot bearing: engine stopped", "Slow the engine down, or fit forced lubrication; reset once it cools", true};
    if (s.overspeedTrip)
        return {"Overspeed trip", "Load was lost with the governor out; reset the trip", true};
    if (s.speedRatio > 1.0)
        return {"Running gear: too fast for its lubrication", "Shorter stroke, lower rpm or forced lubrication", true};
    if (s.breakerClosed && s.genCurrentPu > 1.0)
        return {"Alternator rating (over-current)", "Fit a bigger alternator or shed load", true};
    if (s.level < s.crownLevel + 0.08 && s.feedValveActual > 0.98)
        return {"Feed pump cannot keep the water up", "Bigger feed pump / more boilers", true};
    if (wideOpen && s.pChest < 0.8 * s.pBoiler)
        return {"Steam pipe / stop valve throttling", "The engine draws more steam than the pipe passes", true};
    if (s.firingActual > 0.97 && s.pBoiler < target - 0.3e5)
        return {"Boiler: furnace flat out, pressure falling", "More firing capacity (boilers in battery)", true};
    if (wideOpen && s.breakerClosed && s.genFreq < 49.5)
        return {"Engine: governor wide open, speed sagging", "Longer cut-off, bigger cylinders or higher pressure", true};
    return {"None: governor has reserve", "", false};
}

BenchResult runBench(const EngineConfig& cfgIn, const BenchOptions& opt) {
    // start with the boiler at the automatic fireman's target pressure
    EngineConfig cfg = cfgIn;
    cfg.boiler.initialPressure = cfg.boiler.safetySetGauge + 101325.0 - 0.4e5;
    Engine e(cfg);
    ControlState c;
    c.regulator = 1.0f;
    c.cutoff = 0.6f;
    c.cutoffLP = 0.6f;
    c.governor = true;
    c.autoFire = true;
    c.autoFeed = true;
    c.damper = 1.0f;
    c.coolingWater = 1.0f;
    c.drainCocks = false;
    c.demandKw = static_cast<float>(opt.demandKw);
    c.demandPf = 0.9f;

    const double tClose = 25.0;
    const int n = static_cast<int>(opt.seconds / opt.dt);
    const int sampleEvery = static_cast<int>(0.1 / opt.dt);
    double sumP = 0, sumF = 0, sumSteam = 0, sumFuel = 0, sumInd = 0, sumHeat = 0, fMin = 1e9;
    int samples = 0;
    BenchResult r;
    r.demandKw = opt.demandKw;
    bool everClosed = false;
    for (int i = 0; i < n; ++i) {
        const double t = i * opt.dt;
        // operator keeps trying to close until the set is in range, then leaves it alone
        if (!everClosed && t >= tClose) c.breakerClose = 1 + static_cast<int>(t - tClose);
        e.step(opt.dt, c);
        everClosed = everClosed || e.electrical().closed();
        if (t > opt.seconds - opt.window && i % sampleEvery == 0) {
            sumP += e.alternator().powerW() - e.firebox().fanPower();
            sumF += e.alternator().frequency();
            fMin = std::min(fMin, e.alternator().frequency());
            sumSteam += e.steamToEngine();
            sumFuel += e.fuelPower();
            Snapshot s;
            e.fillSnapshot(s);
            sumInd += s.indicatedPower;
            // heat carried away by the steam: h_g + superheat - feed enthalpy
            const SatProps sp = SteamTables::sat(s.pBoiler);
            sumHeat += e.steamToEngine() * (sp.hg + 2050.0 * s.superheat - kCpWater * (s.feedTemp - 273.15));
            ++samples;
        }
    }
    Snapshot s;
    e.fillSnapshot(s);
    if (samples > 0) {
        r.kWe = sumP / samples / 1000.0;
        r.freq = sumF / samples;
        r.freqMin = fMin;
        const double steam = sumSteam / samples;
        (void)sumFuel;
        r.indicatedKw = sumInd / samples / 1000.0;
        Snapshot s0;
        e.fillSnapshot(s0);
        const double coal = steadyCoal(cfg.firebox, sumHeat / samples, s0.tBoiler, steam, s0.feedTemp,
                                       cfg.condenser.enabled ? -1.0 : steam);
        r.boilerLimited = coal < 0.0;
        if (r.kWe > 1.0) {
            r.steamRate = steam * 3600.0 / r.kWe;
            r.coalRate = coal > 0 ? coal * 3600.0 / r.kWe : 0.0;
        }
        r.overallEff = coal > 0 ? r.kWe * 1000.0 / (coal * cfg.firebox.lhv) : 0.0;
    }
    r.pBoilerBarG = (s.pBoiler - 101325.0) / 1e5;
    r.firing = s.firingActual;
    r.superheatK = s.superheat;
    r.pCondBar = s.pCondenser / 1e5;
    r.feedTempC = s.feedTemp - 273.15;
    r.tripped = !s.breakerClosed;
    r.sustainable = !r.tripped && r.freqMin >= 48.5 && !r.boilerLimited;
    return r;
}

BenchResult findMaxContinuous(const EngineConfig& cfg, double seconds, int iterations) {
    double lo = 10.0, hi = cfg.alternator.ratedKVA * 1.15;
    BenchOptions opt;
    opt.seconds = seconds;
    BenchResult best;
    opt.demandKw = lo;
    best = runBench(cfg, opt);
    const char* limit = "alternator rating";
    for (int it = 0; it < iterations; ++it) {
        opt.demandKw = 0.5 * (lo + hi);
        BenchResult r = runBench(cfg, opt);
        if (r.sustainable) { lo = opt.demandKw; best = r; }
        else {
            hi = opt.demandKw;
            limit = r.boilerLimited ? "boiler" : (r.tripped ? "engine (under-frequency trip)" : "engine/governor droop");
        }
    }
    best.limit = limit;
    return best;
}

} // namespace steam

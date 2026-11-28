#include <doctest.h>

#include "core/Constants.h"
#include "physics/EngineConfig.h"
#include "physics/Firebox.h"
#include "physics/SteamTables.h"

#include <cstdio>
#include <string>

using namespace steam;

namespace {
struct Eff { double eta, stack, etaC, fanFrac; };

// Steady furnace equilibrium for one boiler unit: heat into water + superheater +
// economizer over coal heat (the boiler efficiency of the literature).
Eff steadyEfficiency(BoilerType t, double firing, bool economizer, double pBar, double feedC) {
    EngineConfig c;
    c.boiler.safetySetGauge = (pBar - 1.0) * 1e5;
    c.primeMover = PrimeMover::Turbine;   // no piston-engine pressure cap here
    applyBoilerType(c, t);
    c.firebox.economizer.enabled = economizer;
    c.firebox.superheater.enabled = (t == BoilerType::WaterTube || t == BoilerType::OnceThrough);
    const double Tw = SteamTables::tSat(pBar * 1e5);
    const SatProps sp = SteamTables::sat(pBar * 1e5);
    double steam = 0.5;
    Firebox f(c.firebox);
    for (int pass = 0; pass < 3; ++pass) {
        f = Firebox(c.firebox);
        FireboxInputs in{firing, 1.0, Tw, steam};
        in.exhaustFlow = steam;              // blast pipe: non-condensing engine exhaust
        in.feedFlow = steam;
        in.feedTemp = 273.15 + feedC;
        in.feedMaxTemp = Tw - 15.0;
        double q = 0;
        for (int i = 0; i < 150000; ++i) q = f.step(0.01, in);
        const double heat = q + f.superheatPower() + f.economizerPower();
        steam = heat / (sp.hg - kCpWater * feedC + 2050.0 * f.superheatDelta());
    }
    const double heat = f.heatToWater() + f.superheatPower() + f.economizerPower();
    const double stackLoss = (f.airFlow() + f.burnRate()) * kCpFlueGas * (f.stackTemp() - kTamb);
    MESSAGE("  balance: release " << f.heatRelease() / 1e3 << " kW  heat " << heat / 1e3 << "  stack " << stackLoss / 1e3
            << "  burn " << f.burnRate() << "  air " << f.airFlow());
    return {heat / (f.burnRate() * c.firebox.lhv), f.stackTemp() - 273.15, f.combustionEff(),
            f.fanPower() / (f.burnRate() * c.firebox.lhv)};
}

double designPressureBar(BoilerType t) {
    switch (t) {
        case BoilerType::Lancashire: return 10.0;
        case BoilerType::Locomotive: return 15.0;
        case BoilerType::ScotchMarine: return 15.0;
        case BoilerType::WaterTube: return 40.0;
        case BoilerType::OnceThrough: return 160.0;
    }
    return 10.0;
}
} // namespace

TEST_CASE("Boiler types reach their literature efficiency at design load") {
    for (int i = 0; i < kBoilerTypeCount; ++i) {
        const BoilerType t = static_cast<BoilerType>(i);
        double lo, hi;
        boilerEfficiencyRange(t, lo, hi);
        const bool std = t == BoilerType::WaterTube || t == BoilerType::OnceThrough;   // economizer as standard
        const Eff e = steadyEfficiency(t, 0.75, std, designPressureBar(t), 40.0);
        const Eff ee = steadyEfficiency(t, 0.75, true, designPressureBar(t), 40.0);
        const Eff e50 = steadyEfficiency(t, 0.5, std, designPressureBar(t), 40.0);
        const Eff e100 = steadyEfficiency(t, 1.0, std, designPressureBar(t), 40.0);
        MESSAGE(std::string(boilerTypeName(t)) << ": eta " << e.eta * 100 << " % (range " << lo * 100 << "-" << hi * 100
                << ")  with economizer " << ee.eta * 100 << " %   50%: " << e50.eta * 100 << "  100%: " << e100.eta * 100
                << "   stack " << e.stack << " C  combustion " << e.etaC * 100 << " %  fans " << e.fanFrac * 100 << " %");
        CHECK(e.eta >= lo);
        CHECK(e.eta <= hi);
        CHECK(ee.eta >= e.eta - 1e-9);
        if (t == BoilerType::Lancashire) CHECK(ee.eta > e.eta + 0.04);   // Green's economiser: 8-20 % coal
    }
}

TEST_CASE("Locomotive boiler loses efficiency as the grate is forced (Fry)") {
    const Eff a = steadyEfficiency(BoilerType::Locomotive, 0.5, false, 15.0, 40.0);
    const Eff b = steadyEfficiency(BoilerType::Locomotive, 1.0, false, 15.0, 40.0);
    CHECK(b.eta < a.eta - 0.03);
}

TEST_CASE("Blast-pipe draught follows the exhaust steam") {
    EngineConfig c;
    applyBoilerType(c, BoilerType::Locomotive);
    Firebox f(c.firebox);
    FireboxInputs in{0.8, 1.0, 470.0, 0.3};
    in.exhaustFlow = 0.1;
    for (int i = 0; i < 1000; ++i) f.step(0.01, in);
    const double airLow = f.airFlow();
    in.exhaustFlow = 0.6;
    for (int i = 0; i < 1000; ++i) f.step(0.01, in);
    CHECK(f.airFlow() > 1.5 * airLow);
    CHECK(f.fanPower() == doctest::Approx(0.0));
    in.exhaustFlow = -1.0;   // condensing: blower / fan takes over
    for (int i = 0; i < 1000; ++i) f.step(0.01, in);
    CHECK(f.fanPower() > 0.0);
}

TEST_CASE("Safety-valve limits follow the boiler and the prime mover") {
    EngineConfig c;
    c.boiler.safetySetGauge = 100e5;
    applyBoilerType(c, BoilerType::Lancashire);
    CHECK(c.boiler.safetySetGauge == doctest::Approx(16e5));
    c.boiler.safetySetGauge = 100e5;
    applyBoilerType(c, BoilerType::WaterTube);
    CHECK(c.boiler.safetySetGauge == doctest::Approx(60e5));   // piston engine limit
    c.primeMover = PrimeMover::Turbine;
    c.boiler.safetySetGauge = 100e5;
    applyBoilerType(c, BoilerType::WaterTube);
    CHECK(c.boiler.safetySetGauge == doctest::Approx(100e5));
}

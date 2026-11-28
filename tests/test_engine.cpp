#include <doctest.h>

#include "core/Constants.h"
#include "physics/Bench.h"
#include "physics/Engine.h"

#include <cmath>

using namespace steam;

namespace {
constexpr double kDt = 1.0 / 48000.0;

void run(Engine& e, const ControlState& c, double seconds) {
    const int n = static_cast<int>(seconds / kDt);
    for (int i = 0; i < n; ++i) e.step(kDt, c);
}

ControlState plantControls() {
    ControlState c;
    c.regulator = 1.0f;
    c.cutoff = 0.6f;
    c.cutoffLP = 0.55f;
    c.governor = true;
    c.autoFire = true;
    c.autoFeed = true;
    c.damper = 1.0f;
    c.drainCocks = false;
    return c;
}
} // namespace

TEST_CASE("Valve timing: cut-off follows the valve travel") {
    const ValveGearConfig vg = Presets::basic().hp.valve;
    const auto full = Cylinder::timing(vg, 1.0, 0.9, 2.25);
    const auto mid = Cylinder::timing(vg, 0.35, 0.9, 2.25);
    CHECK(full.cutoff > 0.6);
    CHECK(full.cutoff < 0.85);
    CHECK(mid.cutoff < full.cutoff);
    CHECK(mid.cutoff > 0.05);
}

TEST_CASE("Basic plant: governor brings the alternator to ~50 Hz, breaker carries load") {
    Engine e(Presets::basic());
    ControlState c = plantControls();
    run(e, c, 40.0);
    MESSAGE("no-load: " << e.alternator().frequency() << " Hz, " << e.alternator().voltageLine() << " V");
    CHECK(e.alternator().frequency() > 47.5);
    CHECK(e.alternator().frequency() < 52.5);
    CHECK(e.alternator().voltagePu() == doctest::Approx(1.0).epsilon(0.05));

    c.breakerClose = 1;
    c.demandKw = 60.0f;
    run(e, c, 40.0);
    MESSAGE("60 kW demand: " << e.alternator().powerW() / 1e3 << " kW at " << e.alternator().frequency() << " Hz");
    CHECK(e.electrical().closed());
    CHECK(e.alternator().powerW() == doctest::Approx(60e3).epsilon(0.05)); // demand is defined at rated voltage
    CHECK(e.alternator().frequency() > 47.5);
}

TEST_CASE("Indicator diagram encloses positive work") {
    Engine e(Presets::basic());
    ControlState c = plantControls();
    run(e, c, 40.0);
    c.breakerClose = 1; // edge: close once at speed
    c.demandKw = 80.0f;
    run(e, c, 20.0);
    double work = 0;
    double vPrev = e.cylinders()[0].head().gas.V;
    double revs = 0, prevTh = e.crankAngle();
    while (revs < 1.0) {
        e.step(kDt, c);
        const auto& g = e.cylinders()[0].head().gas;
        work += g.p() * (g.V - vPrev);
        vPrev = g.V;
        double d = e.crankAngle() - prevTh;
        if (d < -kPi) d += kTwoPi;
        revs += d / kTwoPi;
        prevTh = e.crankAngle();
    }
    MESSAGE("indicated work per rev (head end): " << work / 1000.0 << " kJ");
    CHECK(work > 1000.0);
}

TEST_CASE("Overload: frequency collapses and the breaker trips") {
    Engine e(Presets::basic());
    ControlState c = plantControls();
    run(e, c, 30.0);
    c.breakerClose = 1;
    c.demandKw = 250.0f;
    c.motor = true;
    run(e, c, 40.0);
    MESSAGE("trip: " << e.electrical().message());
    CHECK_FALSE(e.electrical().closed());
    const auto r = e.electrical().lastTrip();
    CHECK((r == TripReason::UnderFrequency || r == TripReason::OverCurrent || r == TripReason::UnderVoltage));
}

TEST_CASE("Load rejection without governor trips the engine on overspeed") {
    Engine e(Presets::basic());
    ControlState c = plantControls();
    c.governor = false;
    c.regulator = 0.35f;
    run(e, c, 30.0);
    c.breakerClose = 1;
    c.demandKw = 100.0f;
    run(e, c, 10.0);
    c.breakerOpen = 1; // lose the load
    c.regulator = 1.0f;
    run(e, c, 30.0);
    Snapshot s;
    e.fillSnapshot(s);
    CHECK(s.overspeedTrip);
    CHECK(s.effectiveRegulator == doctest::Approx(0.0));
}

TEST_CASE("Upgrades lower the steam consumption per kWh") {
    BenchOptions opt;
    opt.demandKw = 90.0;
    opt.seconds = 110.0;
    opt.window = 20.0;

    const BenchResult basic = runBench(Presets::basic(), opt);
    EngineConfig cond = Presets::basic();
    cond.condenser.enabled = true;
    const BenchResult condensing = runBench(cond, opt);
    EngineConfig sh = Presets::basic();
    sh.firebox.superheater.enabled = true;
    const BenchResult superheated = runBench(sh, opt);
    EngineConfig cmp = Presets::best();
    cmp.condenser.enabled = false;
    cmp.firebox.superheater.enabled = false;
    cmp.feedHeater.enabled = false;
    const BenchResult compound = runBench(cmp, opt);
    const BenchResult best = runBench(Presets::best(), opt);

    MESSAGE("steam kg/kWh  basic " << basic.steamRate << "  condenser " << condensing.steamRate
            << " (" << condensing.pCondBar << " bar)  superheat " << superheated.steamRate
            << " (+" << superheated.superheatK << " K)  compound " << compound.steamRate << "  best " << best.steamRate);
    MESSAGE("coal kg/kWh   basic " << basic.coalRate << "  best " << best.coalRate
            << "   overall eff basic " << basic.overallEff * 100 << " %  best " << best.overallEff * 100 << " %");
    CHECK(basic.kWe == doctest::Approx(81.0).epsilon(0.15));
    CHECK_FALSE(basic.boilerLimited); // boiler keeps up at this load
    CHECK(condensing.pCondBar < 0.35);
    CHECK(condensing.steamRate < 0.9 * basic.steamRate);
    CHECK(superheated.steamRate < basic.steamRate);
    CHECK(compound.steamRate < basic.steamRate);
    CHECK(best.coalRate < 0.7 * basic.coalRate);
}

TEST_CASE("Feedwater heater warms the feed") {
    EngineConfig cfg = Presets::basic();
    cfg.feedHeater.enabled = true;
    Engine e(cfg);
    ControlState c = plantControls();
    c.breakerClose = 1;
    c.demandKw = 60.0f;
    run(e, c, 40.0);
    Snapshot s;
    e.fillSnapshot(s);
    MESSAGE("feed temperature " << s.feedTemp - 273.15 << " C");
    CHECK(s.feedTemp > 273.15 + 60.0);
}

TEST_CASE("Governor is geared for the rated engine speed at any belt ratio") {
    for (double rpm : {40.0, 77.3, 150.0, 500.0}) {
        EngineConfig cfg = Presets::basic();
        setEngineRpm(cfg, rpm, false);
        Engine e(cfg);
        const double mid = e.mechanics().governorMidSpeed(0.5) * 60.0 / kTwoPi;
        CHECK(mid == doctest::Approx(cfg.ratedEngineRpm()).epsilon(0.001));
    }
    EngineConfig d = Presets::basic();
    setEngineRpm(d, 500.0, true);
    CHECK(d.alternator.polePairs == 6);
    CHECK(d.ratedEngineRpm() == doctest::Approx(500.0));
}

TEST_CASE("Scaling a preset is the identity and grows the hardware with the engine") {
    const EngineConfig ref = Presets::basic();
    const EngineConfig same = scaleHardware(ref, ref, false);
    CHECK(same.regulatorArea == doctest::Approx(ref.regulatorArea));
    CHECK(same.hp.valve.portWidth == doctest::Approx(ref.hp.valve.portWidth));
    CHECK(same.mech.flywheelInertia == doctest::Approx(ref.mech.flywheelInertia));

    EngineConfig big = ref;
    big.hp.bore = 2.0 * ref.hp.bore;
    big.lp = big.hp;
    big.firebox.maxFiringRate = 4.0 * ref.firebox.maxFiringRate;
    const EngineConfig sc = scaleHardware(ref, big, true);
    const double portRatio = sc.hp.valve.portLength * sc.hp.valve.portWidth /
                             (ref.hp.valve.portLength * ref.hp.valve.portWidth);
    CHECK(portRatio == doctest::Approx(2.0).epsilon(0.01));            // follows the bore (same speed)
    CHECK(sc.regulatorArea == doctest::Approx(4.0 * ref.regulatorArea)); // follows the swept volume
    CHECK(sc.boilerCount == 4);
    CHECK(sc.alternator.ratedKVA == doctest::Approx(4.0 * ref.alternator.ratedKVA));
}

TEST_CASE("High-speed set runs at 500 rpm, 50 Hz, on load") {
    const EngineConfig cfg = Presets::highSpeed();
    BenchOptions opt;
    opt.demandKw = 90.0;
    opt.seconds = 90.0;
    opt.window = 15.0;
    const BenchResult r = runBench(cfg, opt);
    MESSAGE("high-speed: " << r.kWe << " kWe  " << r.freq << " Hz  steam " << r.steamRate << " kg/kWh  coal "
            << r.coalRate << " kg/kWh");
    CHECK_FALSE(r.tripped);
    CHECK(r.kWe == doctest::Approx(90.0).epsilon(0.1));
    CHECK(r.freqMin > 48.5);
    CHECK(r.freq < 51.5);
}

TEST_CASE("A long-stroke engine driven at 500 rpm runs its bearings hot") {
    const EngineConfig ref = Presets::basic();   // 0.9 m stroke, drip lubrication
    EngineConfig fast = ref;
    setEngineRpm(fast, 500.0, false);
    Engine e(scaleHardware(ref, fast, true));    // pipes and ports sized for the speed
    ControlState c = plantControls();
    run(e, c, 60.0);
    Snapshot s;
    e.fillSnapshot(s);
    MESSAGE("rpm " << s.rpm << "  piston " << s.pistonSpeed << " m/s  bearing " << s.bearingTemp - 273.15 << " C");
    CHECK(s.bearingTrip);
    CHECK(s.effectiveRegulator == doctest::Approx(0.0));
}

#include <doctest.h>

#include "physics/IF97.h"
#include "physics/SteamTables.h"

using namespace steam;

TEST_CASE("IF97 Region 1 verification values") {
    // IAPWS-IF97 Table 5
    const IF97::State a = IF97::region1(3e6, 300.0);
    CHECK(a.v == doctest::Approx(0.100215168e-2).epsilon(1e-8));
    CHECK(a.h == doctest::Approx(115.331273e3).epsilon(1e-8));
    CHECK(a.s == doctest::Approx(0.392294792e3).epsilon(1e-8));
    CHECK(a.cp == doctest::Approx(4.17301218e3).epsilon(1e-8));
    const IF97::State b = IF97::region1(80e6, 300.0);
    CHECK(b.v == doctest::Approx(0.971180894e-3).epsilon(1e-8));
    CHECK(b.h == doctest::Approx(184.142828e3).epsilon(1e-8));
    const IF97::State c = IF97::region1(3e6, 500.0);
    CHECK(c.h == doctest::Approx(975.542239e3).epsilon(1e-8));
    CHECK(c.s == doctest::Approx(2.58041912e3).epsilon(1e-8));
}

TEST_CASE("IF97 Region 2 verification values") {
    // IAPWS-IF97 Table 15
    const IF97::State a = IF97::region2(3500.0, 300.0);
    CHECK(a.v == doctest::Approx(39.4913866).epsilon(1e-8));
    CHECK(a.h == doctest::Approx(2549.91145e3).epsilon(1e-8));
    CHECK(a.s == doctest::Approx(8.52238967e3).epsilon(1e-8));
    CHECK(a.cp == doctest::Approx(1.91300162e3).epsilon(1e-8));
    const IF97::State b = IF97::region2(3500.0, 700.0);
    CHECK(b.h == doctest::Approx(3335.68375e3).epsilon(1e-8));
    CHECK(b.s == doctest::Approx(10.1749996e3).epsilon(1e-8));
    const IF97::State c = IF97::region2(30e6, 700.0);
    CHECK(c.v == doctest::Approx(0.542946619e-2).epsilon(1e-8));
    CHECK(c.h == doctest::Approx(2631.49474e3).epsilon(1e-8));
    CHECK(c.s == doctest::Approx(5.17540298e3).epsilon(1e-8));
}

TEST_CASE("IF97 inverse functions and isentropic expansion") {
    const IF97::State st = IF97::region2(10e6, 800.0);
    CHECK(IF97::T_ph(10e6, st.h) == doctest::Approx(800.0).epsilon(1e-6));
    CHECK(IF97::T_ps(10e6, st.s) == doctest::Approx(800.0).epsilon(1e-6));
    // 100 bar / 527 C expanded to 0.05 bar ends wet, x ~ 0.8
    const IF97::Expansion e = IF97::isentropic(5000.0, st.s);
    MESSAGE("x = " << e.x << "  dh = " << (st.h - e.h) / 1e3 << " kJ/kg");
    CHECK(e.x > 0.7);
    CHECK(e.x < 0.9);
    CHECK((st.h - e.h) > 1.1e6);
}

TEST_CASE("High-pressure saturation table matches IF97") {
    const SatProps s = SteamTables::sat(10e6);
    CHECK(s.T == doctest::Approx(584.15).epsilon(1e-3));
    CHECK(s.hg == doctest::Approx(2725.5e3).epsilon(3e-3));
    CHECK(s.hf == doctest::Approx(1408.1e3).epsilon(3e-3));
    CHECK(s.sg == doctest::Approx(5.6159e3).epsilon(3e-3));
}

#include "core/Constants.h"
#include "physics/Bench.h"
#include "physics/Engine.h"
#include "physics/Turbine.h"

namespace {
steam::TurbineConfig smallTurbine() {
    steam::TurbineConfig t;
    t.designFlow = 0.8;
    t.p1Design = 9.0e5;
    t.T1Design = 500.0;
    t.p2Design = 0.12e5;
    t.valveArea = 0.01;
    return t;
}
void settle(steam::Turbine& tb, double p0, double T0, double omega) {
    for (int i = 0; i < 4000; ++i) tb.step(0.001, p0, T0, 1.0, false, 0.5, 0.12e5, omega, false);
}
} // namespace

TEST_CASE("Turbine torque is twice the design torque at standstill") {
    steam::Turbine tb(smallTurbine());
    const double wd = tb.ratedOmega();
    settle(tb, 10e5, 500.0, wd);
    const double tRated = tb.torque(wd);
    const double tStall = tb.torque(0.0);
    MESSAGE("flow " << tb.flow() << " kg/s  dh_s " << tb.dhIsentropic() / 1e3 << " kJ/kg  P " << tRated * wd / 1e3 << " kW");
    CHECK(tStall == doctest::Approx(2.0 * tRated).epsilon(0.01));
    CHECK(tb.efficiency(wd) < tb.config().etaDesign);   // wet exhaust -> Baumann loss
    CHECK(tb.efficiency(wd) > 0.7 * tb.config().etaDesign);
}

TEST_CASE("Stodola: flow is nearly proportional to inlet pressure when the exhaust is a vacuum") {
    steam::Turbine a(smallTurbine()), b(smallTurbine());
    settle(a, 6e5, 500.0, a.ratedOmega());
    settle(b, 12e5, 500.0, b.ratedOmega());
    MESSAGE("6 bar: " << a.flow() << " kg/s   12 bar: " << b.flow() << " kg/s");
    CHECK(b.flow() / a.flow() == doctest::Approx(2.0).epsilon(0.05));
    CHECK(a.p1() < 6e5);
}

TEST_CASE("Turbo-alternator runs up, carries load at 50 Hz and holds it on the governor") {
    const steam::EngineConfig cfg = steam::Presets::turbineEarly();
    steam::BenchOptions opt;
    opt.demandKw = 0.5 * cfg.alternator.ratedKVA;
    opt.seconds = 90.0;
    opt.window = 20.0;
    const steam::BenchResult r = steam::runBench(cfg, opt);
    MESSAGE("turbine plant: rated " << cfg.alternator.ratedKVA << " kVA, design flow " << cfg.turbine.designFlow
            << " kg/s; " << r.kWe << " kWe at " << r.freq << " Hz (min " << r.freqMin << "), steam " << r.steamRate
            << " kg/kWh, coal " << r.coalRate << " kg/kWh, eff " << r.overallEff * 100 << " %");
    CHECK_FALSE(r.tripped);
    CHECK(r.freqMin > 48.5);
    CHECK(r.freq < 51.5);
    CHECK(r.kWe == doctest::Approx(opt.demandKw).epsilon(0.1));
}

TEST_CASE("Turbine overspeed trip on load rejection without the governor") {
    using namespace steam;
    Engine e(Presets::turbineEarly());
    ControlState c;
    c.regulator = 0.5f;
    c.governor = true;
    c.autoFire = c.autoFeed = true;
    c.damper = 1.0f;
    c.coolingWater = 1.0f;
    c.demandKw = static_cast<float>(0.6 * e.config().alternator.ratedKVA);
    const double dt = 1.0 / 48000.0;
    for (int i = 0; i < static_cast<int>(40.0 / dt); ++i) {
        if (i * dt > 25.0) c.breakerClose = 1 + static_cast<int>(i * dt - 25.0);
        e.step(dt, c);
    }
    CHECK(e.electrical().closed());
    c.governor = false;
    c.regulator = 1.0f;
    c.breakerOpen = 1;
    for (int i = 0; i < static_cast<int>(10.0 / dt); ++i) e.step(dt, c);
    Snapshot s;
    e.fillSnapshot(s);
    MESSAGE("rpm after rejection " << s.rpm);
    CHECK(s.overspeedTrip);
    CHECK(s.rpm < 3000.0 * 1.25);
}

TEST_CASE("Supercritical once-through plant holds 250 bar / 540 C on load") {
    using namespace steam;
    const EngineConfig cfg = Presets::supercritical();
    BenchOptions opt;
    opt.demandKw = 0.6 * cfg.alternator.ratedKVA;
    opt.seconds = 120.0;
    opt.window = 20.0;
    const BenchResult r = runBench(cfg, opt);
    Engine e(cfg);
    MESSAGE("supercritical: " << cfg.alternator.ratedKVA << " kVA, design flow " << cfg.turbine.designFlow << " kg/s; "
            << r.kWe << " kWe at " << r.freq << " Hz, " << r.pBoilerBarG << " bar g, steam " << r.steamRate
            << " kg/kWh, coal " << r.coalRate << " kg/kWh, eff " << r.overallEff * 100 << " %, cond " << r.pCondBar << " bar");
    CHECK_FALSE(r.tripped);
    CHECK(r.freqMin > 48.5);
    CHECK(r.pBoilerBarG > 230.0);
    // no reheat and no regenerative feed heating: well below a real ~40 % station
    CHECK(r.overallEff > 0.22);
}

TEST_CASE("Once-through boiler trips on tube overheat when the feed is lost") {
    using namespace steam;
    Engine e(Presets::supercritical());
    ControlState c;
    c.regulator = 1.0f; c.governor = true; c.autoFire = true; c.autoFeed = true; c.damper = 1.0f; c.coolingWater = 1.0f;
    const double dt = 1.0 / 48000.0;
    for (int i = 0; i < static_cast<int>(20.0 / dt); ++i) e.step(dt, c);
    c.autoFeed = false; c.injector = false;    // feed pump lost, fuel still on manual full
    c.autoFire = false; c.firing = 1.0f;
    for (int i = 0; i < static_cast<int>(60.0 / dt); ++i) e.step(dt, c);
    Snapshot s;
    e.fillSnapshot(s);
    MESSAGE("metal " << s.otMetalT - 273.15 << " C  outlet " << s.otOutletT - 273.15 << " C  p " << s.pBoiler / 1e5);
    CHECK(s.tubeTrip);
    CHECK(s.firingActual == doctest::Approx(0.0));
}

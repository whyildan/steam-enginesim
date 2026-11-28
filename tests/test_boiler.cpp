#include <doctest.h>

#include "physics/Boiler.h"
#include "physics/Firebox.h"

#include <algorithm>
#include <cmath>

using namespace steam;

TEST_CASE("Closed boiler conserves mass and energy") {
    BoilerConfig cfg;
    cfg.safetySetGauge = 50e5; // keep the valve shut
    Boiler b(cfg);
    const double M0 = b.totalMass(), U0 = b.totalEnergy(), p0 = b.pressure();
    for (int i = 0; i < 10000; ++i) b.step(1e-3, 0.0, 0.0, 0.0);
    CHECK(b.totalMass() == doctest::Approx(M0));
    CHECK(b.totalEnergy() == doctest::Approx(U0));
    CHECK(b.pressure() == doctest::Approx(p0).epsilon(1e-6));
    // solver consistency: U(p, M) == U
    CHECK(b.energyAt(b.pressure(), b.totalMass()) == doctest::Approx(b.totalEnergy()).epsilon(1e-10));
}

TEST_CASE("Heating raises pressure, steam draw lowers it") {
    BoilerConfig cfg;
    cfg.safetySetGauge = 50e5;
    Boiler b(cfg);
    const double p0 = b.pressure();
    for (int i = 0; i < 60000; ++i) b.step(1e-3, 3.0e6, 0.0, 0.0); // 60 s at 3 MW
    const double p1 = b.pressure();
    CHECK(p1 > p0 + 5e4); // ~5 K rise of ~37 MJ/K water+metal heat capacity
    // Energy balance: dU == Q * t
    for (int i = 0; i < 30000; ++i) b.step(1e-3, 0.0, 1.5, 0.0);
    CHECK(b.pressure() < p1);
    CHECK(b.waterMass() > 0.0);
}

TEST_CASE("Safety valve caps the pressure") {
    BoilerConfig cfg;
    cfg.safetySetGauge = 10e5;
    cfg.initialPressure = 10.5e5;
    Boiler b(cfg);
    bool lifted = false;
    double pMax = 0;
    for (int i = 0; i < 200000; ++i) { // 200 s at 4 MW, no draw
        b.step(1e-3, 4.0e6, 0.0, 0.0);
        lifted |= b.safety().open;
        pMax = std::max(pMax, b.pressure());
    }
    CHECK(lifted);
    CHECK(pMax < b.safetySetAbs() * 1.06);
}

TEST_CASE("Feedwater cools and raises level") {
    BoilerConfig cfg;
    Boiler b(cfg);
    const double l0 = b.level(), p0 = b.pressure();
    for (int i = 0; i < 20000; ++i) b.step(1e-3, 0.0, 0.0, 2.0);
    CHECK(b.level() > l0);
    CHECK(b.pressure() < p0);
}

TEST_CASE("Firebox reaches a sensible steady state") {
    Firebox f;
    double q = 0;
    for (int i = 0; i < 400000; ++i) q = f.step(1e-3, {1.0, 0.3, 1.0, 453.0}); // near-stoichiometric draught
    CHECK(f.gasTemp() > 900.0);
    CHECK(f.gasTemp() < 2000.0);
    CHECK(q > 1.0e6);
    // boiler efficiency (heat to water / fuel energy) between 50 and 90 %
    const double eff = q / (f.burnRate() * f.config().lhv);
    CHECK(eff > 0.5);
    CHECK(eff < 0.9);
}

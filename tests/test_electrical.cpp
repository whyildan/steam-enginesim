#include <doctest.h>

#include "core/Constants.h"
#include "physics/Alternator.h"
#include "physics/Condenser.h"
#include "physics/ElectricalSystem.h"

#include <cmath>

using namespace steam;

TEST_CASE("Alternator frequency follows the shaft: f = p n / 60") {
    Alternator a;
    const double wRated = a.ratedEngineOmega();
    a.step(1e-3, wRated, 1.0, false, 0, 0);
    CHECK(a.frequency() == doctest::Approx(50.0));
    const double nGen = wRated * a.config().beltRatio * 60.0 / kTwoPi;
    CHECK(nGen == doctest::Approx(1500.0));
    a.step(1e-3, 0.9 * wRated, 1.0, false, 0, 0);
    CHECK(a.frequency() == doctest::Approx(45.0));
}

TEST_CASE("AVR holds terminal voltage; power balance holds") {
    Alternator a;
    const double w = a.ratedEngineOmega();
    for (int i = 0; i < 10000; ++i) a.step(1e-3, w, 1.0, false, 0, 0);
    CHECK(a.voltagePu() == doctest::Approx(1.0).epsilon(0.01));
    for (int i = 0; i < 10000; ++i) a.step(1e-3, w, 1.0, true, 0.4, 0.2); // 100 kW + 50 kvar on 250 kVA
    CHECK(a.voltagePu() == doctest::Approx(1.0).epsilon(0.01));
    CHECK(a.powerW() == doctest::Approx(100e3).epsilon(0.02));
    CHECK(a.reactiveVar() == doctest::Approx(50e3).epsilon(0.05));
    CHECK(a.lossesW() > 0.0);
    CHECK(a.engineTorque() * w == doctest::Approx(a.powerW() + a.lossesW()).epsilon(1e-9));
    CHECK(a.powerFactor() == doctest::Approx(0.894).epsilon(0.01));
}

TEST_CASE("Breaker refuses to close out of range, protection trips on under-frequency") {
    Alternator a;
    ElectricalSystem es(LoadConfig{}, ProtectionConfig{}, a.config().ratedKVA);
    ElectricalInputs in;
    double g, b;
    // generator stopped: close refused
    a.step(1e-3, 0.0, 1.0, false, 0, 0);
    in.closeCmd = 1;
    es.update(1e-3, in, a, g, b);
    CHECK_FALSE(es.closed());
    // at speed: close accepted
    const double w = a.ratedEngineOmega();
    for (int i = 0; i < 8000; ++i) a.step(1e-3, w, 1.0, false, 0, 0);
    in.closeCmd = 2;
    es.update(1e-3, in, a, g, b);
    CHECK(es.closed());
    // run slow (46 Hz) for longer than the relay delay
    for (int i = 0; i < 3000; ++i) {
        es.update(1e-3, in, a, g, b);
        a.step(1e-3, 0.92 * w, 1.0, es.closed(), g, b);
        es.protect(1e-3, a);
    }
    CHECK_FALSE(es.closed());
    CHECK(es.lastTrip() == TripReason::UnderFrequency);
}

TEST_CASE("Motor start draws inrush current") {
    Alternator a;
    ElectricalSystem es(LoadConfig{}, ProtectionConfig{}, a.config().ratedKVA);
    ElectricalInputs in;
    double g, b;
    const double w = a.ratedEngineOmega();
    for (int i = 0; i < 8000; ++i) a.step(1e-3, w, 1.0, false, 0, 0);
    es.update(1e-3, in, a, g, b);   // first update latches the initial command counters
    in.closeCmd = 1;
    es.update(1e-3, in, a, g, b);
    CHECK(es.closed());
    in.motor = true;
    es.update(1e-3, in, a, g, b);
    const double yStart = std::hypot(g, b);
    for (int i = 0; i < 4000; ++i) es.update(1e-3, in, a, g, b);
    const double yRun = std::hypot(g, b);
    CHECK(yStart > 4.0 * yRun);
}

TEST_CASE("Condenser pulls a vacuum and conserves mass") {
    Condenser c;
    double inTotal = 0;
    const double m0 = 0;
    for (int i = 0; i < 200000; ++i) { // 20 s at 0.4 kg/s, 10 kHz
        c.step(1e-4, 0.4, 0.4 * GasVolume::cp * 373.0, 1.0);
        inTotal += 0.4 * 1e-4;
    }
    (void)m0;
    MESSAGE("condenser " << c.pressure() / 1e5 << " bar abs, hotwell " << c.hotwellTemp() - 273.15 << " C");
    CHECK(c.pressure() < 0.3e5);
    CHECK(c.pressure() > 0.09e5);
    CHECK(c.condensateRate() == doctest::Approx(0.4).epsilon(0.05));
    // less cooling water -> worse vacuum
    for (int i = 0; i < 200000; ++i) c.step(1e-4, 0.4, 0.4 * GasVolume::cp * 373.0, 0.3);
    CHECK(c.pressure() > 0.2e5);
}

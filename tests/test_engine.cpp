#include <doctest.h>

#include "core/Constants.h"
#include "physics/Engine.h"

#include <cmath>
#include <vector>

using namespace steam;

namespace {
constexpr double kDt = 1.0 / 96000.0;

void run(Engine& e, const ControlState& c, double seconds) {
    const int n = static_cast<int>(seconds / kDt);
    for (int i = 0; i < n; ++i) e.step(kDt, c);
}
} // namespace

TEST_CASE("Valve timing: cut-off follows the reverser") {
    const ValveGearConfig vg;
    const auto full = Cylinder::timing(vg, 1.0, 0.61, 1.8);
    const auto mid = Cylinder::timing(vg, 0.35, 0.61, 1.8);
    const auto rev = Cylinder::timing(vg, -1.0, 0.61, 1.8);
    CHECK(full.cutoff > 0.6);
    CHECK(full.cutoff < 0.85);
    CHECK(mid.cutoff < full.cutoff);
    CHECK(mid.cutoff > 0.05);
    CHECK(rev.direction < 0);
    CHECK(rev.cutoff == doctest::Approx(full.cutoff));
}

TEST_CASE("Locomotive starts, accelerates and produces 4 exhaust beats per revolution") {
    Engine e(Presets::locomotive());
    ControlState c;
    c.regulator = 0.0;
    c.reverser = 1.0;
    c.firing = 0.5;
    c.blower = 0.5;
    c.drainCocks = false;
    run(e, c, 1.0);
    c.regulator = 0.6;
    run(e, c, 20.0);
    const double v = e.frame().speed;
    MESSAGE("speed after 20 s: " << v * 3.6 << " km/h, boiler " << e.boiler().gaugePressure() / 1e5 << " bar g");
    CHECK(v > 1.0);
    CHECK(e.omega() > 0.0);

    // count exhaust peaks over a number of revolutions
    c.reverser = 0.45;
    run(e, c, 5.0);
    const double th0 = e.crankAngle();
    double revs = 0, prevTh = th0;
    int peaks = 0;
    double prev2 = 0, prev1 = 0, smooth = 0;
    double maxFlow = 0;
    std::vector<double> flows;
    while (revs < 6.0) {
        e.step(kDt, c);
        double th = e.crankAngle();
        double d = th - prevTh;
        if (d < -kPi) d += kTwoPi;
        revs += d / kTwoPi;
        prevTh = th;
        smooth += (e.frame().exhaustFlow - smooth) * 0.02;
        flows.push_back(smooth);
        maxFlow = std::max(maxFlow, smooth);
    }
    // peak picking with hysteresis
    bool armed = true;
    for (double f : flows) {
        if (armed && f > 0.6 * maxFlow) { ++peaks; armed = false; }
        if (!armed && f < 0.35 * maxFlow) armed = true;
    }
    (void)prev1; (void)prev2;
    MESSAGE("exhaust peaks in 6 revs: " << peaks);
    CHECK(peaks >= 22);
    CHECK(peaks <= 26);
}

TEST_CASE("Indicator diagram encloses positive work") {
    Engine e(Presets::locomotive());
    ControlState c;
    c.regulator = 0.8;
    c.reverser = 0.6;
    c.firing = 0.5;
    c.drainCocks = false;
    run(e, c, 8.0);
    // integrate p dV over one revolution for the head end of cylinder 0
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
    MESSAGE("indicated work per rev (one end): " << work / 1000.0 << " kJ");
    CHECK(work > 1000.0);
}

TEST_CASE("Mill engine governor holds speed") {
    Engine e(Presets::millEngine());
    ControlState c;
    c.regulator = 1.0;
    c.reverser = 0.6;
    c.firing = 0.6;
    c.blower = 0.5;
    c.brake = 0.3; // mill load
    c.governor = true;
    c.drainCocks = false;
    run(e, c, 40.0);
    const double rpm1 = e.omega() * 60.0 / kTwoPi;
    c.brake = 0.15; // shed load
    run(e, c, 25.0);
    const double rpm2 = e.omega() * 60.0 / kTwoPi;
    MESSAGE("mill rpm: " << rpm1 << " -> " << rpm2);
    CHECK(rpm1 > 55.0);
    CHECK(rpm1 < 100.0);
    CHECK(std::abs(rpm2 - rpm1) < 15.0);
}

TEST_CASE("Water feed valve sets injector delivery") {
    Engine e(Presets::locomotive());
    ControlState c;
    c.injector = true;
    c.feedValve = 0.5f;
    run(e, c, 0.01);
    Snapshot s;
    e.fillSnapshot(s);
    CHECK(s.injectorFeed == doctest::Approx(0.5 * e.config().injectorFlow));
    c.feedValve = 0.0f;
    run(e, c, 0.01);
    e.fillSnapshot(s);
    CHECK(s.injectorFeed == doctest::Approx(0.0));
}

TEST_CASE("Damper damps the fire, firing rate feeds it") {
    auto heatAfter = [](float firing, float damper) {
        Firebox f;
        for (int i = 0; i < 120000; ++i) f.step(1e-3, {firing, 0.5, 0.0, 450.0, damper});
        return f.heatRelease();
    };
    const double open = heatAfter(0.3f, 1.0f);
    const double shut = heatAfter(0.3f, 0.2f);
    const double light = heatAfter(0.05f, 1.0f);
    MESSAGE("heat release MW: open " << open / 1e6 << ", damper 0.2 " << shut / 1e6 << ", light firing " << light / 1e6);
    CHECK(shut < 0.5 * open);
    CHECK(light < 0.7 * open);
}

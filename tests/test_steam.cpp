#include <doctest.h>

#include "core/Constants.h"
#include "physics/Orifice.h"
#include "physics/SteamTables.h"

using namespace steam;

TEST_CASE("IF97 region 4 saturation line") {
    // IAPWS-IF97 verification values (Table 35 / 36)
    CHECK(SteamTables::pSat(300.0) == doctest::Approx(0.353658941e4).epsilon(1e-6));
    CHECK(SteamTables::pSat(500.0) == doctest::Approx(0.263889776e7).epsilon(1e-6));
    CHECK(SteamTables::tSat(0.1e6) == doctest::Approx(0.372755919e3).epsilon(1e-6));
    CHECK(SteamTables::tSat(1.0e6) == doctest::Approx(0.453035632e3).epsilon(1e-6));
    // practical checks
    CHECK(SteamTables::pSat(373.15) == doctest::Approx(101418).epsilon(1e-3));
    CHECK(SteamTables::tSat(SteamTables::pSat(450.0)) == doctest::Approx(450.0).epsilon(1e-9));
}

TEST_CASE("Saturated property table interpolation") {
    const SatProps s = SteamTables::sat(1.0e6);
    CHECK(s.T == doctest::Approx(453.03).epsilon(1e-4));
    CHECK(s.vg == doctest::Approx(0.19437).epsilon(1e-3));
    CHECK(s.hg == doctest::Approx(2777.1e3).epsilon(1e-3));
    CHECK(s.hfg() == doctest::Approx(2014.6e3).epsilon(2e-3));
    // monotonic between table points
    const SatProps a = SteamTables::sat(0.9e6), b = SteamTables::sat(1.1e6);
    CHECK(a.vg > s.vg);
    CHECK(b.vg < s.vg);
    CHECK(a.hf < s.hf);
    CHECK(b.hf > s.hf);
}

TEST_CASE("Orifice flow: choking and Napier's rule") {
    const double A = 1e-3;
    const SatProps s = SteamTables::sat(1.0e6);
    const double m1 = Orifice::massFlow(A, 1.0, {1.0e6, s.rhoG()}, {kPatm, 1.2}, 1.135);
    const double m2 = Orifice::massFlow(A, 1.0, {1.0e6, s.rhoG()}, {2.0e5, 1.2}, 1.135);
    CHECK(m1 == doctest::Approx(m2).epsilon(1e-9)); // both choked
    // Napier: m [lb/s] = A [in^2] * p [psia] / 70
    const double napier = (A / 6.4516e-4) * (1.0e6 / 6894.76) / 70.0 * 0.45359;
    CHECK(m1 == doctest::Approx(napier).epsilon(0.06));
    // reversal and zero flow
    CHECK(Orifice::massFlow(A, 1.0, {2e5, 1.0}, {3e5, 1.5}, 1.3) < 0.0);
    CHECK(Orifice::massFlow(A, 1.0, {2e5, 1.0}, {2e5, 1.0}, 1.3) == doctest::Approx(0.0));
}

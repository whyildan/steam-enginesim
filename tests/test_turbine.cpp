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

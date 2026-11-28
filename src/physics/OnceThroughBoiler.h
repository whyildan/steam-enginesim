#pragma once
// Once-through (Benson / Sulzer) forced-flow boiler: no drum, the feed pump
// pushes water through the furnace water walls, where it is heated, evaporated
// (or, above the critical pressure, passes the pseudo-critical zone without
// boiling) and superheated in one pass.
//
// Lumped model in the spirit of the moving-boundary / lumped water-wall models
// (Timo, Koykka & Majanne, IFAC 2011; Kim & Choi, J. Mech. Sci. Technol. 31,
// 2017; Go & Moon 2014):
//   * water-wall metal:  C_m dT_m/dt = Q_furnace - aA (T_m - T_fluid)
//   * evaporator fluid:  quasi-steady single pass, heated towards the wall
//                        temperature: h_ev = h_feed + eps (h(p, T_m) - h_feed),
//                        eps = 1 - exp(-aA / (m_feed c_p,eff))
//   * outlet / superheater volume V: dM/dt = m_feed - m_out
//                                    d(M h)/dt = m_feed h_ev - m_out h
//     pressure from rho = M / V and h with IAPWS-IF97 Region 2.
// The fluid temperature T(p, h) uses Region 1 below and Region 2 above the
// two-phase / pseudo-critical zone, which is bridged linearly, so the
// near-critical Region 3 is never evaluated (a stated simplification).
// Control is by the fuel/water ratio: the feed sets the pressure, the firing
// sets the outlet temperature. Below the Benson minimum load the extra feed
// is dumped through the start-up bypass to the condenser.

namespace steam {

struct OnceThroughConfig {
    double designPressure = 250.0e5;  // Pa abs at the outlet
    double designTemp     = 813.15;   // K (540 C)
    double designFlow     = 3.0;      // kg/s
    double metalCapacity  = 4.0e6;    // J/K, water walls
    double alphaA         = 1.0e6;    // W/K, metal -> fluid
    double volume         = 1.5;      // m^3, superheater + outlet headers
    double minFlowFrac    = 0.30;     // Benson minimum once-through load
    double metalTripTemp  = 900.0;    // K (~627 C), tube overheat trip
    double reliefArea     = 1.5e-3;   // m^2, relief valve at 1.08 x design
};

class OnceThroughBoiler {
public:
    explicit OnceThroughBoiler(const OnceThroughConfig& cfg = {});
    void reset();
    // q: furnace heat to the water walls [W]; feed / feedTemp: feedwater;
    // steamOut: steam drawn by the prime mover [kg/s].
    void step(double dt, double q, double feed, double feedTemp, double steamOut);

    double pressure() const { return p_; }
    double outletTemp() const { return Tout_; }
    double outletEnthalpy() const { return h_; }
    double metalTemp() const { return Tm_; }
    double fluidTemp() const { return Tfl_; }
    double bypassFlow() const { return bypass_; }   // kg/s dumped to the condenser
    double reliefFlow() const { return relief_; }
    double minFeed() const { return cfg_.minFlowFrac * cfg_.designFlow; }
    double density() const { return M_ / cfg_.volume; }
    bool wetOutlet() const { return wet_; }
    bool overheated() const { return Tm_ > cfg_.metalTripTemp; }
    const OnceThroughConfig& config() const { return cfg_; }

    // T(p, h) through the compressed-liquid, transition and superheated zones.
    static double fluidTemperature(double p, double h);

private:
    OnceThroughConfig cfg_;
    double Tm_ = 0, M_ = 0, h_ = 0, p_ = 0, Tout_ = 0, Tfl_ = 0, hEv_ = 0;
    double bypass_ = 0, relief_ = 0;
    bool wet_ = false;
};

} // namespace steam

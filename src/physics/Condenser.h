#pragma once
// Surface condenser. The exhaust steam enters a shell cooled by circulating
// water; steam condenses at a rate set by the heat it can reject:
//     Q = UA (T_sat(p_s) - T_cw,in) / (1 + UA / (2 m_cw c_p))   (mean water temperature)
//     m_cond = Q / h_fg
// Shell pressure = steam partial pressure + air partial pressure (air leaks
// in; the air pump keeps it down). The condensate (hotwell, ~T_sat) is
// returned as warm feedwater - the condensing engine also saves water.

#include "physics/Cylinder.h"

namespace steam {

struct CondenserConfig {
    bool   enabled        = false;
    double shellVolume    = 2.0;     // m^3
    double UA             = 65000.0; // W/K at full cooling-water flow
    double coolingFlowMax = 45.0;    // kg/s circulating water
    double coolingInletT  = 288.15;  // K
    double airPartial     = 0.09e5;  // Pa, air partial pressure held by the air pump
    double pipeArea       = 0.05;    // m^2 exhaust pipe into the shell
};

class Condenser {
public:
    explicit Condenser(const CondenserConfig& cfg = {});
    void reset();
    // Mass [kg/s] and energy [W] of steam entering; coolingFrac 0..1 water flow.
    void step(double dt, double mIn, double eIn, double coolingFrac);

    double pressure() const { return shell_.p() + cfg_.airPartial; }
    double steamPressure() const { return shell_.p(); }
    double density() const { return shell_.rho(); }
    double enthalpy() const { return shell_.h(); }
    double hotwellTemp() const { return hotwell_; }
    double coolingOutTemp() const { return cwOut_; }
    double condensateRate() const { return mCond_; }
    double heatRejected() const { return q_; }
    const CondenserConfig& config() const { return cfg_; }

private:
    CondenserConfig cfg_;
    GasVolume shell_;
    double hotwell_ = 300, cwOut_ = 290, mCond_ = 0, q_ = 0;
};

} // namespace steam

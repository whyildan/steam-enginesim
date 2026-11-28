#pragma once
// Multi-stage condensing steam turbine (Parsons / Curtis type) driving a
// direct-coupled alternator.
//
//  Flow:   throttle (governor) valve in series with the blading. The blading
//          passes steam according to Stodola's ellipse ("cone") law
//              m = m_d * sqrt((p1^2 - p2^2) / (p1d^2 - p2d^2)) * sqrt(T1d / T1)
//          (A. Stodola, "Steam and Gas Turbines", 1927; D. H. Cooke,
//          J. Eng. Gas Turbines Power 107 (1985) 596). The pressure after the
//          valve p1 is found where valve flow = blading flow.
//  Work:   isentropic drop dh_s from IAPWS-IF97 (throttling is isenthalpic),
//          stage efficiency eta = eta_d (2r - r^2), r = n / n_d (impulse
//          blading eta_B = 2 nu (1 - nu)(...) with nu = u/c, optimum ~0.5), so
//          the torque falls linearly from 2x design at standstill;
//          Baumann rule: 1 % efficiency per 1 % mean wetness.
//  Governor: TGOV1-type (IEEE 1973 / PES-TR1 2013): proportional speed
//          governor with droop R, valve servo T1 and steam-chest lag T_ch.

namespace steam {

struct TurbineConfig {
    double etaDesign   = 0.86;    // internal (isentropic) efficiency at design speed
    double designFlow  = 0.8;     // kg/s
    double p1Design    = 10.0e5;  // Pa abs, after the valve at design flow
    double T1Design    = 600.0;   // K
    double p2Design    = 0.10e5;  // Pa abs, exhaust (condenser)
    double valveArea   = 0.004;   // m^2, governor valve fully open
    double ratedRpm    = 3000.0;  // design speed
    double droop       = 0.04;    // speed rise from full load to no load
    double servoTau    = 0.3;     // s, valve servo (T1)
    double chestTau    = 0.25;    // s, steam chest / inlet volume lag
    double baumann     = 1.0;     // efficiency lost per unit mean wetness
    int    blades[3]   = {72, 96, 128};  // blades per row in the sound model
};

class Turbine {
public:
    explicit Turbine(const TurbineConfig& cfg = {});
    void reset();

    // Slow-rate update. p0/h0/T0: steam at the stop valve; stopValve 0..1 (operator);
    // governorSet 0..1 speed trim; p2 exhaust pressure; omega shaft speed [rad/s].
    void step(double dt, double p0, double T0, double stopValve, bool governor, double governorSet,
              double p2, double omega, bool tripped);

    // Shaft torque for the current speed (cheap; called at the fast rate).
    double torque(double omega) const;

    double flow() const { return mEff_; }           // kg/s through the turbine
    double valve() const { return g_; }             // governor valve position 0..1
    double opening() const { return open_; }        // stop valve x governor
    double p1() const { return p1_; }
    double T1() const { return T1_; }
    double p2() const { return p2_; }
    double dhIsentropic() const { return dhs_; }    // J/kg
    double efficiency(double omega) const;          // actual internal efficiency
    double exitQuality() const { return x2_; }
    double h0() const { return h0_; }
    double s0() const { return s0_; }
    double s1() const { return s1_; }
    double h2s() const { return h2s_; }
    double h2(double omega) const { return h0_ - efficiency(omega) * dhs_; }
    double midSpeed(double governorSet) const;      // rad/s, speed at half valve
    double ratedOmega() const;
    const TurbineConfig& config() const { return cfg_; }

private:
    TurbineConfig cfg_;
    double g_ = 0, open_ = 0, m_ = 0, mEff_ = 0;
    double p1_ = 0, T1_ = 300, p2_ = 1e5;
    double h0_ = 0, s0_ = 0, s1_ = 0, h2s_ = 0, dhs_ = 0, x2_ = 1;
    int propCounter_ = 0;
};

} // namespace steam

#pragma once
// Double-acting steam cylinder with a D slide valve driven by an eccentric
// (Walschaerts/Stephenson-like gear simplified to a variable-travel eccentric
// with constant lead).
//
// Each cylinder end is a control volume (ideal-gas steam, states m and U):
//     dm/dt = sum(m_in) - sum(m_out)
//     dU/dt = sum(m_in h_in) - sum(m_out h) - p dV/dt + Q_wall
// Volume from slider-crank kinematics + clearance volume. Port areas follow
// the classical valve diagram: admission while the valve edge has passed the
// steam lap, exhaust while it has passed the exhaust lap. This reproduces the
// four events of the indicator diagram: admission, cut-off, release and
// compression (cushioning).

#include "core/Constants.h"

namespace steam {

// Ideal-gas steam volume: p = (k-1) U / V,  T = U / (m cv),  h = k U / m.
struct GasVolume {
    double m = 0.0;  // kg
    double U = 0.0;  // J
    double V = 1.0;  // m^3

    static constexpr double k  = kGammaSteam;
    static constexpr double cv = kRsteam / (kGammaSteam - 1.0);
    static constexpr double cp = cv * kGammaSteam;

    void setState(double p, double T, double vol) {
        V = vol;
        m = p * V / (kRsteam * T);
        U = m * cv * T;
    }
    double p() const { return (k - 1.0) * U / V; }
    double T() const { return m > 1e-12 ? U / (m * cv) : kTamb; }
    double rho() const { return m / V; }
    double h() const { return m > 1e-12 ? k * U / m : cp * kTamb; }
};

struct ValveGearConfig {
    double steamLap     = 0.030;  // m
    double exhaustLap   = 0.000;  // m (line and line)
    double lead         = 0.005;  // m, constant lead (Walschaerts)
    double maxHalfTravel= 0.065;  // m, valve half travel in full gear
    double portWidth    = 0.035;  // m, max port opening (port height)
    double portLength   = 0.38;   // m, port length across the valve face
    double cd           = 0.70;
};

struct CylinderConfig {
    double bore            = 0.43;   // m
    double stroke          = 0.61;   // m
    double rodLength       = 1.80;   // m, connecting rod
    double pistonRodDiam   = 0.075;  // m
    double clearanceFrac   = 0.08;   // clearance volume as fraction of swept volume
    double wallH           = 250.0;  // W/(m^2 K) steam-wall heat transfer
    double wallCapacity    = 4.0e5;  // J/K cylinder wall
    double drainCockArea   = 1.2e-4; // m^2 per cylinder end
    double condensationH   = 700.0;  // W/(m^2 K) wall condensation / re-evaporation coefficient
    ValveGearConfig valve;
};

struct ValveTiming {
    double halfTravel;   // m
    double advance;      // rad, angle of advance
    double direction;    // +1 forward, -1 reverse
    double cutoff;       // fraction of stroke
};

struct CylinderEnd {
    GasVolume gas;
    double admissionArea = 0, exhaustArea = 0;
    double mAdmission = 0, mExhaust = 0, mDrain = 0; // kg/s (positive into cylinder for admission, out for exhaust/drain)
    double exhaustJetVel = 0;                          // m/s through the exhaust port (release jet)
};

class Cylinder {
public:
    Cylinder(const CylinderConfig& cfg, double phase);
    void reset(double pInit, double TInit);

    // Kinematics -------------------------------------------------------------
    double pistonArea() const { return pistonArea_; }
    double pistonPos(double crank) const;         // 0..stroke, from head-end dead centre
    double dPistonPos(double crank) const;        // dx/dtheta
    double headVolume(double x) const;
    double crankVolume(double x) const;
    double swept() const { return pistonArea_ * cfg_.stroke; }

    static ValveTiming timing(const ValveGearConfig& vg, double reverser, double stroke, double rodLength);
    double valvePos(double crank, const ValveTiming& vt) const;

    // Integrate one physics step. Returns crank torque [N m].
    // mass [kg/s] and energy [W] flows to/from chest and exhaust are accumulated into the refs.
    double step(double dt, double crank, double omega, const ValveTiming& vt,
                GasVolume& chest, GasVolume& exhaust, double drainOpen,
                double& mFromChest, double& eFromChest, double& mToExhaust, double& eToExhaust,
                double& mDrainTotal);

    const CylinderEnd& head() const { return ends_[0]; }
    const CylinderEnd& crank() const { return ends_[1]; }
    double phase() const { return phase_; }
    double lastValvePos() const { return valvePos_; }
    double lastPistonPos() const { return x_; }
    double lastForce() const { return force_; }
    double wallTemp() const { return Twall_; }
    double condensing() const { return condRate_; }   // kg/s steam condensing on the walls (net, smoothed)
    double filmMass() const { return film_; }          // kg water film on the walls
    const CylinderConfig& config() const { return cfg_; }

private:
    CylinderConfig cfg_;
    double phase_;
    double pistonArea_, rodArea_, clearanceVol_;
    CylinderEnd ends_[2];
    double Twall_ = 420.0;
    double film_ = 0.0, condRate_ = 0.0;
    double valvePos_ = 0, x_ = 0, force_ = 0;
};

} // namespace steam

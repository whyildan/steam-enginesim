#pragma once
// Crankshaft + flywheel (+ alternator rotor reflected through the belt) with a
// Watt centrifugal governor.
//
//   I dw/dt = T_engine - T_generator - T_friction
//   phi'' = sin(phi) (W^2 cos(phi) - g/L) - zeta phi'     (J.C. Maxwell, "On Governors", 1868)
// W is the governor spindle speed. The speed setpoint is trimmed by changing
// the spindle gearing (equivalent to the spring/weight adjustment on real
// governors): W = ratio * w / scale,  scale = 0.9 .. 1.1.

namespace steam {

struct MechanicsConfig {
    double flywheelInertia = 8.0e4;  // kg m^2 (rim ~9 t at 3 m: enough stored energy to keep the governor from hunting)
    double frictionTorque  = 600.0;  // N m (Coulomb)
    double viscous         = 150.0;  // N m s/rad
    double governorArm     = 0.30;   // m
    double governorRatio   = 0.85;   // spindle / crank speed
    double governorDamping = 6.0;    // 1/s (dashpot, damps hunting)
    double phiOpen         = 0.74;   // rad, arm angle at full throttle   (~3 % below mid speed)
    double phiClosed       = 0.86;   // rad, arm angle at closed throttle (~3 % above mid speed)
};

struct MechanicsInputs {
    double engineTorque;      // N m from the cylinders
    double loadTorque;        // N m from the alternator (at the crank)
    double governorSet = 0.5; // 0..1 speed trim
};

class Mechanics {
public:
    explicit Mechanics(const MechanicsConfig& cfg = {});
    void reset();
    void setExtraInertia(double j) { extraInertia_ = j; }
    void step(double dt, const MechanicsInputs& in);

    double crankAngle() const { return theta_; }
    double omega() const { return omega_; }
    double governorAngle() const { return phi_; }
    double governorThrottle() const;   // 0..1
    double frictionPower() const { return frictionPower_; }
    double inertia() const { return cfg_.flywheelInertia + extraInertia_; }
    // Speed at which the governor sits mid-band for the given trim [rad/s].
    double governorMidSpeed(double governorSet) const;
    // Spindle gearing that puts the governor mid-band at `omega` (trim 0.5).
    static double ratioForSpeed(const MechanicsConfig& cfg, double omega);
    const MechanicsConfig& config() const { return cfg_; }

private:
    MechanicsConfig cfg_;
    double extraInertia_ = 0;
    double theta_ = 0, omega_ = 0, phi_ = 0, phiDot_ = 0, frictionPower_ = 0;
};

} // namespace steam

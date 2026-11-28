#pragma once
// Mechanical side of the engine.
//
//  LocomotiveDrive: driving wheels (with rods) coupled to the train through a
//    wheel-rail creep/adhesion law, so wheel slip emerges naturally when the
//    piston torque exceeds adhesion. Train resistance after the Davis
//    equation  R = A + B v + C v^2  plus grade and brakes.
//
//  StationaryDrive: crankshaft + flywheel driving a mill load, regulated by a
//    Watt centrifugal (fly-ball) governor whose arm angle follows
//        phi'' = sin(phi) (Omega^2 cos(phi) - g/L) - zeta phi'
//    (cf. J.C. Maxwell, "On Governors", Proc. R. Soc. 1868).

namespace steam {

struct LocomotiveConfig {
    double wheelRadius    = 0.775;   // m, driving wheel
    double wheelInertia   = 2200.0;  // kg m^2, all coupled wheels + rods
    double trainMass      = 220.0e3; // kg, loco + tender + train
    double adhesiveMass   = 48.0e3;  // kg on driving wheels
    double muDry          = 0.28;
    double muWet          = 0.14;
    double creepVel       = 0.04;    // m/s, creep velocity scale
    double rollingCoeff   = 0.0015;  // Davis A / (m g)
    double davisB         = 0.00004; // Davis B / (m g) per m/s
    double dragArea       = 7.0;     // Cd*A [m^2] for Davis C
    double maxBrakeDecel  = 0.9;     // m/s^2 at full brake
    double frictionTorque = 900.0;   // N m, motion work (rods, axleboxes)
    double rodWheelbase[6] = {0.0, 2.3, 4.6, 8.3, 10.1, 11.9}; // axle offsets (m) for rail-joint clicks
    double railLength     = 18.3;    // m
};

struct StationaryConfig {
    double flywheelInertia = 2.6e4;  // kg m^2
    double frictionTorque  = 600.0;  // N m
    double viscous         = 150.0;  // N m s/rad
    double maxLoadTorque   = 3.0e4;  // N m at load = 1
    double governorArm     = 0.30;   // m, ball arm length
    double governorRatio   = 0.85;   // governor spindle speed / crank speed
    double governorDamping = 3.0;    // 1/s
    double phiOpen         = 0.60;   // rad, arm angle at full throttle
    double phiClosed       = 1.00;   // rad, arm angle at closed throttle
};

struct DriveInputs {
    double torque;      // N m from cylinders
    double brake;       // 0..1 (loco brake) / load (stationary)
    double grade;       // fraction (0.01 = 1%)
    bool   wetRail;
    bool   sanding;
};

class LocomotiveDrive {
public:
    explicit LocomotiveDrive(const LocomotiveConfig& cfg = {});
    void reset();
    void step(double dt, const DriveInputs& in);
    double crankAngle() const { return theta_; }
    double omega() const { return omega_; }
    double speed() const { return v_; }
    double distance() const { return dist_; }
    double slipVelocity() const { return omega_ * cfg_.wheelRadius - v_; }
    double tractiveForce() const { return force_; }
    double resistance() const { return resist_; }
    const LocomotiveConfig& config() const { return cfg_; }
private:
    LocomotiveConfig cfg_;
    double theta_ = 0, omega_ = 0, v_ = 0, dist_ = 0, force_ = 0, resist_ = 0;
};

class StationaryDrive {
public:
    explicit StationaryDrive(const StationaryConfig& cfg = {});
    void reset();
    void step(double dt, const DriveInputs& in);
    double crankAngle() const { return theta_; }
    double omega() const { return omega_; }
    double governorAngle() const { return phi_; }
    double governorThrottle() const; // 0..1
    double loadTorque() const { return load_; }
    const StationaryConfig& config() const { return cfg_; }
private:
    StationaryConfig cfg_;
    double theta_ = 0, omega_ = 0, phi_ = 0, phiDot_ = 0, load_ = 0;
};

} // namespace steam

#include "physics/Drivetrain.h"

#include "core/Constants.h"

#include <algorithm>
#include <cmath>

namespace steam {

namespace {
double smoothSign(double v, double scale) { return std::tanh(v / scale); }
} // namespace

// ---------------------------------------------------------------------------
LocomotiveDrive::LocomotiveDrive(const LocomotiveConfig& cfg) : cfg_(cfg) { reset(); }

void LocomotiveDrive::reset() {
    theta_ = 0.3; // not on a dead centre
    omega_ = v_ = dist_ = force_ = resist_ = 0.0;
}

void LocomotiveDrive::step(double dt, const DriveInputs& in) {
    const double R = cfg_.wheelRadius;
    const double N = cfg_.adhesiveMass * kG;
    double muMax = in.wetRail ? cfg_.muWet : cfg_.muDry;
    if (in.sanding) muMax = std::max(muMax, 0.9 * cfg_.muDry) + 0.04;

    // creep law: rises with slip, peaks, then falls toward kinetic friction
    const double s = omega_ * R - v_;
    const double as = std::abs(s);
    const double mu = muMax * std::tanh(as / cfg_.creepVel) * (1.0 - 0.35 * (1.0 - std::exp(-as / 1.5)));
    force_ = (s >= 0 ? 1.0 : -1.0) * mu * N;

    // wheelset
    const double fric = cfg_.frictionTorque * smoothSign(omega_, 0.05);
    const double domega = (in.torque - force_ * R - fric) / cfg_.wheelInertia;

    // train
    const double m = cfg_.trainMass;
    const double davis = m * kG * (cfg_.rollingCoeff + cfg_.davisB * std::abs(v_)) +
                         0.5 * kRhoAir * cfg_.dragArea * v_ * v_;
    const double brake = m * cfg_.maxBrakeDecel * clampd(in.brake, 0.0, 1.0);
    resist_ = davis * smoothSign(v_, 0.02) + brake * smoothSign(v_, 0.02);
    const double gradeF = m * kG * in.grade;
    double dv = (force_ - resist_ - gradeF) / m;

    // static hold: at rest, brakes/rolling resistance hold unless overcome
    if (std::abs(v_) < 0.01 && std::abs(force_ - gradeF) < (davis + brake)) {
        dv = -v_ / std::max(dt, 1e-3) * 0.5;
    }

    omega_ += domega * dt;
    v_ += dv * dt;
    theta_ += omega_ * dt;
    if (theta_ > kTwoPi) theta_ -= kTwoPi;
    if (theta_ < 0) theta_ += kTwoPi;
    dist_ += v_ * dt;
}

// ---------------------------------------------------------------------------
StationaryDrive::StationaryDrive(const StationaryConfig& cfg) : cfg_(cfg) { reset(); }

void StationaryDrive::reset() {
    theta_ = 0.4;
    omega_ = 0.0;
    phi_ = 0.35; // balls hanging
    phiDot_ = 0.0;
    load_ = 0.0;
}

double StationaryDrive::governorThrottle() const {
    return clampd((cfg_.phiClosed - phi_) / (cfg_.phiClosed - cfg_.phiOpen), 0.0, 1.0);
}

void StationaryDrive::step(double dt, const DriveInputs& in) {
    load_ = cfg_.maxLoadTorque * clampd(in.brake, 0.0, 1.0) * smoothSign(omega_, 0.3);
    const double fric = cfg_.frictionTorque * smoothSign(omega_, 0.05) + cfg_.viscous * omega_;
    omega_ += (in.torque - load_ - fric) / cfg_.flywheelInertia * dt;
    theta_ += omega_ * dt;
    if (theta_ > kTwoPi) theta_ -= kTwoPi;
    if (theta_ < 0) theta_ += kTwoPi;

    // Watt governor
    const double W = cfg_.governorRatio * omega_;
    const double phiDD = std::sin(phi_) * (W * W * std::cos(phi_) - kG / cfg_.governorArm)
                       - cfg_.governorDamping * phiDot_;
    phiDot_ += phiDD * dt;
    phi_ += phiDot_ * dt;
    if (phi_ < 0.35) { phi_ = 0.35; phiDot_ = std::max(0.0, phiDot_); }   // rest stop
    if (phi_ > 1.25) { phi_ = 1.25; phiDot_ = std::min(0.0, phiDot_); }   // upper stop
}

} // namespace steam

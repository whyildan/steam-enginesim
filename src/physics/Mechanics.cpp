#include "physics/Mechanics.h"

#include "core/Constants.h"

#include <algorithm>
#include <cmath>

namespace steam {

Mechanics::Mechanics(const MechanicsConfig& cfg) : cfg_(cfg) { reset(); }

void Mechanics::reset() {
    theta_ = 0.4;
    omega_ = 0.0;
    phi_ = 0.35; // balls hanging on the stop
    phiDot_ = 0.0;
    frictionPower_ = 0.0;
}

double Mechanics::governorThrottle() const {
    return clampd((cfg_.phiClosed - phi_) / (cfg_.phiClosed - cfg_.phiOpen), 0.0, 1.0);
}

double Mechanics::governorMidSpeed(double governorSet) const {
    const double phi = 0.5 * (cfg_.phiOpen + cfg_.phiClosed);
    const double W = std::sqrt(kG / (cfg_.governorArm * std::cos(phi)));
    return W / cfg_.governorRatio * (0.9 + 0.2 * clampd(governorSet, 0.0, 1.0));
}

double Mechanics::ratioForSpeed(const MechanicsConfig& cfg, double omega) {
    const double phi = 0.5 * (cfg.phiOpen + cfg.phiClosed);
    const double W = std::sqrt(kG / (cfg.governorArm * std::cos(phi)));
    return W / std::max(omega, 1e-3);
}

void Mechanics::step(double dt, const MechanicsInputs& in) {
    const double fric = cfg_.frictionTorque * std::tanh(omega_ / 0.05) + cfg_.viscous * omega_;
    frictionPower_ = fric * omega_;
    omega_ += (in.engineTorque - in.loadTorque - fric) / inertia() * dt;
    theta_ += omega_ * dt;
    if (theta_ > kTwoPi) theta_ -= kTwoPi;
    if (theta_ < 0) theta_ += kTwoPi;

    const double scale = 0.9 + 0.2 * clampd(in.governorSet, 0.0, 1.0);
    const double W = cfg_.governorRatio * omega_ / scale;
    const double phiDD = std::sin(phi_) * (W * W * std::cos(phi_) - kG / cfg_.governorArm)
                       - cfg_.governorDamping * phiDot_;
    phiDot_ += phiDD * dt;
    phi_ += phiDot_ * dt;
    if (phi_ < 0.35) { phi_ = 0.35; phiDot_ = std::max(0.0, phiDot_); }
    if (phi_ > 1.25) { phi_ = 1.25; phiDot_ = std::min(0.0, phiDot_); }
}

} // namespace steam

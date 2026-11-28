#include "physics/Alternator.h"

#include "core/Constants.h"

#include <algorithm>
#include <cmath>

namespace steam {

Alternator::Alternator(const AlternatorConfig& cfg) : cfg_(cfg) { reset(); }

void Alternator::reset() {
    E_ = I_ = V_ = {0, 0};
    If_ = 0.05; // residual magnetism
    integ_ = 0.0;
    s_ = freq_ = P_ = Q_ = loss_ = torque_ = genAngle_ = 0.0;
}

double Alternator::ratedGenOmega() const { return kTwoPi * cfg_.ratedFreq / cfg_.polePairs; }
double Alternator::ratedEngineOmega() const { return ratedGenOmega() / cfg_.beltRatio; }

double Alternator::currentA() const {
    const double iRated = cfg_.ratedKVA * 1e3 / (std::sqrt(3.0) * cfg_.ratedVoltage);
    return std::abs(I_) * iRated;
}

double Alternator::powerFactor() const {
    const double s = std::hypot(P_, Q_);
    return s > 1.0 ? P_ / s : 1.0;
}

void Alternator::step(double dt, double omegaEngine, double vSetPu, bool connected, double gPu, double bPu) {
    const double wGen = std::max(0.0, omegaEngine) * cfg_.beltRatio;
    s_ = wGen / ratedGenOmega();
    freq_ = cfg_.polePairs * wGen / kTwoPi;
    genAngle_ = std::fmod(genAngle_ + wGen * dt, kTwoPi);

    using C = std::complex<double>;
    E_ = C(s_ * If_, 0.0);
    const C zs(cfg_.raPu, cfg_.xsPu * s_);
    if (connected && (gPu > 1e-9 || bPu > 1e-9)) {
        // inductive susceptance scales with 1/frequency
        const C y(gPu, -bPu / std::max(s_, 0.05));
        const C zl = 1.0 / y;
        I_ = E_ / (zs + zl);
        V_ = I_ * zl;
    } else {
        I_ = {0, 0};
        V_ = E_;
    }
    const C S = V_ * std::conj(I_);
    const double base = cfg_.ratedKVA * 1e3;
    P_ = S.real() * base;
    Q_ = S.imag() * base;

    const double copper = std::norm(I_) * cfg_.raPu;
    const double iron = cfg_.ironLossPu * s_ * std::norm(E_);
    const double windage = cfg_.windagePu * s_ * s_ * s_;
    loss_ = (copper + iron + windage) * base;
    torque_ = omegaEngine > 0.2 ? (P_ + loss_) / omegaEngine : (P_ + loss_) / 0.2 * (omegaEngine / 0.2);

    // AVR: PI on terminal voltage, field lag, ceiling; integrator frozen at standstill
    const double err = vSetPu - std::abs(V_);
    if (s_ > 0.3) integ_ = clampd(integ_ + cfg_.avrKi * err * dt, 0.0, cfg_.fieldMaxPu);
    const double cmd = clampd(cfg_.avrKp * err + integ_, 0.0, cfg_.fieldMaxPu);
    If_ += (std::max(cmd, 0.05) - If_) * std::min(1.0, dt / cfg_.fieldTau);
}

} // namespace steam

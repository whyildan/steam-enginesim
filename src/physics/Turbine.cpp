#include "physics/Turbine.h"

#include "core/Constants.h"
#include "physics/IF97.h"
#include "physics/Orifice.h"
#include "physics/SteamTables.h"

#include <algorithm>
#include <cmath>

namespace steam {

namespace {
constexpr double kKsteam = 1.3;   // isentropic exponent of superheated steam
}

Turbine::Turbine(const TurbineConfig& cfg) : cfg_(cfg) { reset(); }

void Turbine::reset() {
    g_ = open_ = m_ = mEff_ = 0.0;
    p1_ = p2_ = cfg_.p2Design;
    T1_ = 300.0;
    h0_ = s0_ = s1_ = h2s_ = dhs_ = 0.0;
    x2_ = 1.0;
    propCounter_ = 0;
}

double Turbine::ratedOmega() const { return cfg_.ratedRpm * kTwoPi / 60.0; }

double Turbine::midSpeed(double governorSet) const {
    // proportional governor: valve fully open at w_ref, shut at w_ref (1 + R);
    // the trim (synchroniser motor) moves w_ref by +-5 %
    const double wRef = ratedOmega() / (1.0 + 0.5 * cfg_.droop) * (0.95 + 0.1 * clampd(governorSet, 0.0, 1.0));
    return wRef * (1.0 + 0.5 * cfg_.droop);
}

double Turbine::efficiency(double omega) const {
    const double r = std::max(0.0, omega) / ratedOmega();
    const double wet = std::max(0.0, 1.0 - x2_) * 0.5;   // mean wetness over the expansion
    return std::max(0.0, cfg_.etaDesign * (2.0 * r - r * r) * (1.0 - cfg_.baumann * wet));
}

double Turbine::torque(double omega) const {
    // T = m dh_s eta_d (2 - r) / w_d  (linear in speed, 2x design torque at standstill)
    const double r = std::max(0.0, omega) / ratedOmega();
    const double wet = std::max(0.0, 1.0 - x2_) * 0.5;
    const double t = mEff_ * dhs_ * cfg_.etaDesign * (2.0 - r) * (1.0 - cfg_.baumann * wet) / ratedOmega();
    return std::max(t, -0.02 * cfg_.designFlow * dhs_ / ratedOmega());   // beyond 2x speed: windage only
}

void Turbine::step(double dt, double p0, double T0, double stopValve, bool governor, double governorSet,
                   double p2, double omega, bool tripped) {
    p2_ = p2;
    // --- governor (TGOV1-type) -----------------------------------------------------
    double target = 1.0;
    if (governor) {
        const double wRef = ratedOmega() / (1.0 + 0.5 * cfg_.droop) * (0.95 + 0.1 * clampd(governorSet, 0.0, 1.0));
        target = clampd((wRef * (1.0 + cfg_.droop) - omega) / (cfg_.droop * wRef), 0.0, 1.0);
    }
    if (tripped) { target = 0.0; g_ = 0.0; }
    g_ += (target - g_) * std::min(1.0, dt / cfg_.servoTau);
    open_ = clampd(stopValve, 0.0, 1.0) * g_;

    // --- steam properties at the stop valve (100 Hz is plenty) --------------------
    const double Tin = std::max(T0, SteamTables::tSat(std::min(p0, 16.5e6)) + 0.5);
    double rho0 = p0 / (0.4615e3 * Tin);     // refined below
    if (propCounter_-- <= 0) {
        propCounter_ = 9;
        const IF97::State in = IF97::props(p0, Tin);
        h0_ = in.h;
        s0_ = in.s;
    }
    {
        const IF97::State in = IF97::region2(std::min(p0, 99e6), std::max(Tin, 300.0));
        rho0 = 1.0 / std::max(in.v, 1e-6);
    }

    // --- flow: valve in series with the blading (Stodola) ---------------------------
    const double A = cfg_.valveArea * open_;
    const double denom = std::max(1.0, cfg_.p1Design * cfg_.p1Design - cfg_.p2Design * cfg_.p2Design);
    auto blading = [&](double p1) {
        const double d = std::max(0.0, p1 * p1 - p2 * p2);
        return cfg_.designFlow * std::sqrt(d / denom) * std::sqrt(cfg_.T1Design / Tin);
    };
    if (A < 1e-9 || p0 <= p2) {
        m_ = 0.0;
        p1_ = p2;
    } else {
        double lo = p2, hi = p0;
        for (int it = 0; it < 40; ++it) {
            const double mid = 0.5 * (lo + hi);
            const double mv = Orifice::massFlow(A, 0.9, {p0, rho0}, {mid, rho0 * mid / p0}, kKsteam);
            if (mv > blading(mid)) lo = mid; else hi = mid;
        }
        p1_ = 0.5 * (lo + hi);
        m_ = blading(p1_);
    }
    mEff_ += (m_ - mEff_) * std::min(1.0, dt / cfg_.chestTau);

    // --- isentropic drop from the state after the valve -----------------------------
    if (propCounter_ == 9) {
        const double p1 = std::max(p1_, p2 * 1.0001);
        const double T1 = IF97::T_ph(p1, h0_);
        T1_ = T1;
        s1_ = IF97::props(p1, T1).s;
        const IF97::Expansion e = IF97::isentropic(p2, s1_);
        h2s_ = e.h;
        x2_ = e.x;
        dhs_ = std::max(0.0, h0_ - h2s_);
    }
}

} // namespace steam

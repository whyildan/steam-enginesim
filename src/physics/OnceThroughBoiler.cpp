#include "physics/OnceThroughBoiler.h"

#include "core/Constants.h"
#include "physics/IF97.h"
#include "physics/Orifice.h"
#include "physics/SteamTables.h"

#include <algorithm>
#include <cmath>

namespace steam {

namespace {
// Lower and upper edge of the boiling / pseudo-critical transition at pressure p.
void transition(double p, double& TL, double& hL, double& TV, double& hV) {
    if (p < 16.5e6) {
        const IF97::State f = IF97::satLiquid(p), g = IF97::satVapour(p);
        TL = f.T; hL = f.h; TV = g.T; hV = g.h;
    } else {
        TL = 623.15;
        hL = IF97::region1(p, TL).h;
        TV = IF97::b23T(p) + 0.5;
        hV = IF97::region2(p, TV).h;
    }
}
} // namespace

double OnceThroughBoiler::fluidTemperature(double p, double h) {
    double TL, hL, TV, hV;
    transition(p, TL, hL, TV, hV);
    if (h <= hL) {
        double T = std::clamp(273.15 + h / 4300.0, 280.0, TL);
        for (int i = 0; i < 20; ++i) {
            const IF97::State s = IF97::region1(p, T);
            const double dT = (h - s.h) / std::max(s.cp, 2000.0);
            T = std::clamp(T + dT, 273.16, TL);
            if (std::abs(dT) < 1e-4) break;
        }
        return T;
    }
    if (h >= hV) return IF97::T_ph(p, h);
    return TL + (TV - TL) * (h - hL) / (hV - hL);
}

OnceThroughBoiler::OnceThroughBoiler(const OnceThroughConfig& cfg) : cfg_(cfg) { reset(); }

void OnceThroughBoiler::reset() {
    // start hot and pressurised at the design point (the plant is warmed through)
    p_ = cfg_.designPressure;
    Tout_ = cfg_.designTemp;
    const IF97::State s = IF97::region2(p_, Tout_);
    h_ = s.h;
    M_ = cfg_.volume / s.v;
    Tm_ = cfg_.designTemp + 5.0;
    Tfl_ = 650.0;
    hEv_ = h_;
    bypass_ = relief_ = 0.0;
    wet_ = false;
}

void OnceThroughBoiler::step(double dt, double q, double feed, double feedTemp, double steamOut) {
    // --- feedwater enters compressed (Region 1) --------------------------------------
    const double hFeed = IF97::region1(std::max(p_, 1e6), std::clamp(feedTemp, 280.0, 600.0)).h;
    const double mf = std::max(feed, 1e-3);

    // --- water walls: metal store and transfer to the fluid ----------------------------
    // The fluid passes the hot walls once: it heats towards the wall temperature
    // (effectiveness-NTU with an effective c_p over the whole heating range) and can
    // never leave hotter than the metal. With little flow the walls lose their cooling.
    const double Tfeed = std::clamp(feedTemp, 280.0, 600.0);
    double qf = 0.0;
    if (Tm_ > Tfeed + 0.5 && feed > 1e-4) {
        const double hWall = IF97::props(p_, Tm_).h;
        const double cpEff = std::max(1000.0, (hWall - hFeed) / (Tm_ - Tfeed));
        const double eps = 1.0 - std::exp(-cfg_.alphaA / (feed * cpEff));
        qf = std::max(0.0, eps * feed * (hWall - hFeed));
    }
    Tm_ += (q - qf) / cfg_.metalCapacity * dt;
    hEv_ = hFeed + qf / mf;
    Tfl_ = fluidTemperature(p_, 0.5 * (hFeed + hEv_));   // mean fluid temperature (furnace heat sink)

    // --- relief valve and start-up bypass ----------------------------------------------
    relief_ = 0.0;
    const double rho = M_ / cfg_.volume;
    if (p_ > 1.08 * cfg_.designPressure)
        relief_ = std::max(0.0, Orifice::massFlow(cfg_.reliefArea, 0.85, {p_, rho}, {kPatm, kRhoAir}, 1.3));
    // below the Benson load the separator / bypass returns the surplus to the condenser
    bypass_ = (feed > steamOut && feed <= minFeed() * 1.0001) ? feed - steamOut : 0.0;

    // --- outlet volume: mass and energy ------------------------------------------------
    const double out = std::max(0.0, steamOut) + relief_ + bypass_;
    const double U = M_ * h_;
    M_ = std::max(M_ + (feed - out) * dt, 1.0);
    h_ = (U + (feed * hEv_ - out * h_) * dt) / M_;

    // --- pressure from density and enthalpy (Region 2; the transition zone is clamped) --
    double TL, hL, TV, hV;
    transition(p_, TL, hL, TV, hV);
    wet_ = h_ < hV + 20.0e3;
    const double hEff = std::max(h_, hV + 20.0e3);
    const double rhoT = M_ / cfg_.volume;
    double p = p_;
    for (int it = 0; it < 4; ++it) {
        const double T = IF97::T_ph(p, hEff);
        const double r1 = 1.0 / IF97::region2(p, T).v;
        const double dp = p * 1e-4;
        const double r2 = 1.0 / IF97::region2(p + dp, IF97::T_ph(p + dp, hEff)).v;
        const double drdp = (r2 - r1) / dp;
        if (drdp <= 0) break;
        const double step = (rhoT - r1) / drdp;
        p = std::clamp(p + step, 0.2 * p, 2.0 * p);
        if (std::abs(step) < 10.0) break;
    }
    p_ = std::clamp(p, 1.0e6, 40.0e6);
    Tout_ = IF97::T_ph(p_, hEff);
}

} // namespace steam

#include "physics/Boiler.h"

#include "core/Constants.h"
#include "physics/Orifice.h"

#include <algorithm>
#include <cmath>

namespace steam {

namespace {
// Area of a circular segment of height h in a circle of radius R.
double segmentArea(double h, double R) {
    h = clampd(h, 0.0, 2.0 * R);
    const double a = std::acos(clampd((R - h) / R, -1.0, 1.0));
    return R * R * a - (R - h) * std::sqrt(std::max(0.0, 2.0 * R * h - h * h));
}
constexpr double kZeunerExponent = 1.135; // isentropic exponent of dry saturated steam
} // namespace

Boiler::Boiler(const BoilerConfig& cfg) : cfg_(cfg) { reset(); }

void Boiler::reset() {
    V_ = kPi * sq(cfg_.barrelRadius) * cfg_.barrelLength + cfg_.extraWaterVolume;
    p_ = cfg_.initialPressure;
    props_ = SteamTables::sat(p_);
    Vw_ = segmentArea(cfg_.initialLevel * 2.0 * cfg_.barrelRadius, cfg_.barrelRadius) * cfg_.barrelLength
        + cfg_.extraWaterVolume;
    const double Vs = V_ - Vw_;
    M_ = Vw_ * props_.rhoF() + Vs * props_.rhoG();
    U_ = energyAt(p_, M_);
    level_ = levelApp_ = cfg_.initialLevel;
    steamGen_ = 0.0;
    bubbleVol_ = 0.0;
    lastSteamMass_ = steamMass();
    sv_ = {};
}

double Boiler::energyAt(double p, double M) const {
    const SatProps s = SteamTables::sat(p);
    // steam mass from volume constraint
    double ms = (V_ - M * s.vf) / (s.vg - s.vf);
    ms = clampd(ms, 0.0, M);
    const double mw = M - ms;
    return mw * s.uf + ms * s.ug + cfg_.metalMass * cfg_.metalCp * s.T;
}

void Boiler::solvePressure() {
    // U(p) at fixed M is strictly increasing -> safeguarded secant in ln p.
    // Bracketed Newton iteration (numerical derivative), bisection fallback.
    auto f = [this](double lp) { return energyAt(std::exp(lp), M_) - U_; };
    double lo = std::log(SteamTables::kPmin), hi = std::log(SteamTables::kPmax);
    const double tol = std::max(1.0, 1e-13 * std::abs(U_));
    double x = clampd(std::log(p_), lo, hi);
    double fx = f(x);
    for (int it = 0; it < 50 && std::abs(fx) > tol; ++it) {
        if (fx > 0) hi = x; else lo = x;
        const double h = 1e-5;
        const double d = (f(x + h) - fx) / h;
        double xn = (d > 0) ? x - fx / d : 0.5 * (lo + hi);
        if (!(xn > lo && xn < hi) || !std::isfinite(xn)) xn = 0.5 * (lo + hi);
        x = xn;
        fx = f(x);
        if (hi - lo < 1e-12) break;
    }
    p_ = clampd(std::exp(x), SteamTables::kPmin, SteamTables::kPmax);
    props_ = SteamTables::sat(p_);
    double ms = clampd((V_ - M_ * props_.vf) / (props_.vg - props_.vf), 0.0, M_);
    Vw_ = (M_ - ms) * props_.vf;
}

double Boiler::levelFromVolume(double vol) const {
    const double R = cfg_.barrelRadius;
    const double A = clampd((vol - cfg_.extraWaterVolume) / cfg_.barrelLength, 0.0, kPi * R * R);
    // bisection on segment height
    double lo = 0.0, hi = 2.0 * R;
    for (int i = 0; i < 40; ++i) {
        double mid = 0.5 * (lo + hi);
        if (segmentArea(mid, R) < A) lo = mid; else hi = mid;
    }
    return 0.5 * (lo + hi) / (2.0 * R);
}

void Boiler::step(double dt, double q, double steamOut, double feed, double feedTemp) {
    // --- safety valve (pop type with blowdown hysteresis) -------------------
    const double pSet = safetySetAbs();
    if (!sv_.open && p_ >= pSet) sv_.open = true;
    if (sv_.open && p_ <= pSet * (1.0 - cfg_.safetyBlowdown)) sv_.open = false;
    const double liftTarget = sv_.open ? 1.0 : 0.0;
    sv_.lift += (liftTarget - sv_.lift) * std::min(1.0, dt / 0.03);
    sv_.flow = Orifice::massFlow(cfg_.safetyArea * sv_.lift, 0.85,
                                 {p_, props_.rhoG()}, {kPatm, kRhoAir}, kZeunerExponent);
    sv_.flow = std::max(0.0, sv_.flow);

    // --- mass & energy balance ---------------------------------------------
    const double hFeed = kCpWater * ((feedTemp > 0.0 ? feedTemp : cfg_.feedTemperature) - 273.15);
    const double out = std::max(0.0, steamOut) + sv_.flow;
    M_ += (feed - out) * dt;
    U_ += (q + feed * hFeed - out * props_.hg) * dt;
    M_ = std::max(M_, 1.0);

    solvePressure();

    // --- evaporation rate and swell -----------------------------------------
    const double ms = steamMass();
    const double gen = (ms - lastSteamMass_) / dt + out;
    lastSteamMass_ = ms;
    const double a = std::min(1.0, dt / 0.25);
    steamGen_ += (gen - steamGen_) * a;
    const double bubbleTarget = std::max(0.0, steamGen_) * props_.vg * cfg_.bubbleResidence * 0.15;
    bubbleVol_ += (bubbleTarget - bubbleVol_) * std::min(1.0, dt / cfg_.bubbleResidence);

    level_ = levelFromVolume(Vw_);
    levelApp_ = levelFromVolume(Vw_ + bubbleVol_);
}

} // namespace steam

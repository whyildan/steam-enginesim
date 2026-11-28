#include "physics/Condenser.h"

#include "core/Constants.h"
#include "physics/SteamTables.h"

#include <algorithm>
#include <cmath>

namespace steam {

namespace {
constexpr double kHfgLow = 2.40e6; // J/kg at 30..60 degC
}

Condenser::Condenser(const CondenserConfig& cfg) : cfg_(cfg) { reset(); }

void Condenser::reset() {
    const double T = cfg_.coolingInletT + 5.0;
    shell_.setState(SteamTables::pSat(T), T, cfg_.shellVolume);
    hotwell_ = T;
    cwOut_ = cfg_.coolingInletT;
    mCond_ = q_ = 0.0;
}

void Condenser::step(double dt, double mIn, double eIn, double coolingFrac) {
    const double frac = clampd(coolingFrac, 0.0, 1.0);
    const double mcw = cfg_.coolingFlowMax * frac;
    const double ps = std::max(700.0, shell_.p());
    const double Ts = SteamTables::tSat(ps);
    const double ua = cfg_.UA * std::pow(frac, 0.8);
    if (mcw > 1e-3 && ua > 1.0) {
        q_ = std::max(0.0, ua * (Ts - cfg_.coolingInletT) / (1.0 + ua / (2.0 * mcw * kCpWater)));
        cwOut_ = cfg_.coolingInletT + q_ / (mcw * kCpWater);
    } else {
        q_ = 0.0;
        cwOut_ = cfg_.coolingInletT;
    }
    mCond_ = std::min(q_ / kHfgLow, 0.5 * shell_.m / dt);
    q_ = mCond_ * kHfgLow;

    shell_.m += (mIn - mCond_) * dt;
    shell_.U += (eIn - mCond_ * shell_.h()) * dt;
    shell_.m = std::max(shell_.m, 1e-5);
    shell_.U = std::max(shell_.U, shell_.m * GasVolume::cv * 280.0);
    hotwell_ += ((Ts - 2.0) - hotwell_) * std::min(1.0, dt / 5.0);
}

} // namespace steam

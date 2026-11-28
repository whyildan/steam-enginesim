#include "physics/Firebox.h"

#include "core/Constants.h"

#include <algorithm>
#include <cmath>

namespace steam {

Firebox::Firebox(const FireboxConfig& cfg) : cfg_(cfg) { reset(); }

void Firebox::reset() {
    green_ = 0.0;
    ignited_ = cfg_.initialBurn;
    bed_ = cfg_.initialBed;
    Tg_ = 1250.0; // fire already burning
    burn_ = qRelease_ = qWater_ = 0.0;
    air_ = cfg_.naturalAir;
    airExcess_ = 1.0;
    Tstack_ = kTamb;
}

double Firebox::step(double dt, const FireboxInputs& in) {
    // --- air supply from the draft ------------------------------------------
    // the damper throttles everything that enters through the grate
    const double damper = 0.05 + 0.95 * clampd(in.damper, 0.0, 1.0);
    air_ = damper * (cfg_.naturalAir
                   + cfg_.blowerAir * clampd(in.blower, 0.0, 1.0)
                   + cfg_.ejectorAirPerSteam * std::max(0.0, in.exhaustSteam));

    // --- combustion -----------------------------------------------------------
    // Fresh coal ignites with a lag; coal the air cannot burn piles up as
    // "green" (unburnt) fuel that burns off later when air is available.
    const double feed = cfg_.maxFiringRate * clampd(in.firing, 0.0, 1.0);
    ignited_ += (feed - ignited_) * std::min(1.0, dt / cfg_.ignitionTime);
    const double potential = ignited_ + cfg_.bedBurnCoeff * green_;
    const double airLimit = air_ / cfg_.airFuelRatio;
    burn_ = std::min(potential, airLimit);
    green_ = clampd(green_ + (ignited_ - burn_) * dt, 0.0, cfg_.maxBed);
    // active fire layer ~ burn rate x residence time, plus any green coal
    bed_ = cfg_.initialBed * 0.5 + burn_ * 400.0 + green_;
    // air supplied relative to the coal being fired: < 1 -> unburnt volatiles, black smoke
    airExcess_ = air_ / (std::max(feed, 0.2 * burn_ + 1e-4) * cfg_.airFuelRatio);
    qRelease_ = burn_ * cfg_.lhv * cfg_.combustionEff;

    // --- heat transfer ----------------------------------------------------------
    const double Tw = in.waterTemp;
    const double qRad = cfg_.emissivity * kSigma * cfg_.fireboxArea *
                        (std::pow(Tg_, 4) - std::pow(Tw, 4));
    const double mGas = air_ + burn_;
    const double C = mGas * kCpFlueGas; // W/K
    const double eff = 1.0 - std::exp(-cfg_.tubeNTU);
    const double qTubes = C * std::max(0.0, Tg_ - Tw) * eff;
    Tstack_ = Tw + (Tg_ - Tw) * (1.0 - eff);

    // firebox gas energy balance
    const double dTg = (qRelease_ - qRad - C * (Tg_ - kTamb)) / cfg_.thermalCapacity;
    Tg_ = std::max(kTamb, Tg_ + dTg * dt);

    qWater_ = std::max(0.0, qRad + qTubes);
    return qWater_;
}

} // namespace steam

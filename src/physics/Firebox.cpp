#include "physics/Firebox.h"

#include "core/Constants.h"

#include <algorithm>
#include <cmath>

namespace steam {

namespace {
constexpr double kCpSteam = 2050.0; // J/(kg K), superheated steam at ~10 bar
}

Firebox::Firebox(const FireboxConfig& cfg) : cfg_(cfg) { reset(); }

void Firebox::reset() {
    green_ = 0.0;
    ignited_ = cfg_.initialBurn;
    bed_ = cfg_.initialBed;
    Tg_ = 1250.0; // fire already burning
    burn_ = qRelease_ = qWater_ = qSuper_ = dTsuper_ = 0.0;
    air_ = cfg_.naturalAir;
    airExcess_ = 1.0;
    Tstack_ = kTamb;
}

double Firebox::step(double dt, const FireboxInputs& in) {
    // --- air supply: chimney draught throttled by the damper -----------------
    air_ = (0.05 + 0.95 * clampd(in.damper, 0.0, 1.0)) * cfg_.naturalAir;

    // --- combustion -------------------------------------------------------------
    const double feed = cfg_.maxFiringRate * clampd(in.firing, 0.0, 1.0);
    ignited_ += (feed - ignited_) * std::min(1.0, dt / cfg_.ignitionTime);
    const double potential = ignited_ + cfg_.bedBurnCoeff * green_;
    const double airLimit = air_ / cfg_.airFuelRatio;
    burn_ = std::min(potential, airLimit);
    green_ = clampd(green_ + (ignited_ - burn_) * dt, 0.0, cfg_.maxBed);
    bed_ = cfg_.initialBed * 0.5 + burn_ * 900.0 + green_;
    airExcess_ = air_ / (std::max(feed, 0.2 * burn_ + 1e-4) * cfg_.airFuelRatio);
    qRelease_ = burn_ * cfg_.lhv * cfg_.combustionEff;

    // --- furnace radiation --------------------------------------------------------
    const double Tw = in.waterTemp;
    const double qRad = cfg_.emissivity * kSigma * cfg_.fireboxArea * (std::pow(Tg_, 4) - std::pow(Tw, 4));
    const double mGas = air_ + burn_;
    const double C = mGas * kCpFlueGas; // W/K

    // --- flues, with the superheater in the downtake half-way along ------------------
    // (Lancashire practice: superheater between the internal flue and the side flues)
    const double halfE = std::exp(-0.5 * cfg_.tubeNTU);
    double Tgas = Tw + (Tg_ - Tw) * halfE;           // gas temperature at the superheater
    double qTubes = C * std::max(0.0, Tg_ - Tgas);    // first half of the flue
    qSuper_ = dTsuper_ = 0.0;
    if (cfg_.superheater.enabled && in.steamFlow > 1e-3 && Tgas > Tw) {
        const double Cs = in.steamFlow * kCpSteam;
        const double Cmin = std::min(C, Cs), Cmax = std::max(C, Cs);
        const double ua = cfg_.superheater.uaPerSize * clampd(cfg_.superheater.size, 0.0, 1.5); // W/K
        const double ntu = ua / std::max(Cmin, 1e-6);
        const double cr = Cmin / Cmax;
        const double e = std::abs(1.0 - cr) < 1e-6 ? ntu / (1.0 + ntu)
                         : (1.0 - std::exp(-ntu * (1.0 - cr))) / (1.0 - cr * std::exp(-ntu * (1.0 - cr)));
        qSuper_ = std::max(0.0, e * Cmin * (Tgas - Tw));
        dTsuper_ = std::min(200.0, qSuper_ / Cs);
        qSuper_ = dTsuper_ * Cs;
        Tgas -= qSuper_ / std::max(C, 1e-6);
    }
    const double Tout = Tw + (Tgas - Tw) * halfE;     // second half of the flue
    qTubes += C * std::max(0.0, Tgas - Tout);
    Tstack_ = Tout;

    const double dTg = (qRelease_ - qRad - C * (Tg_ - kTamb)) / cfg_.thermalCapacity;
    Tg_ = std::max(kTamb, Tg_ + dTg * dt);

    qWater_ = std::max(0.0, qRad + qTubes);
    return qWater_;
}

} // namespace steam

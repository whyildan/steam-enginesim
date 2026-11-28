#include "physics/Orifice.h"

#include <algorithm>
#include <cmath>

namespace steam {

namespace {
// Pressure-ratio threshold below which the sqrt singularity at dp->0 is
// replaced by a linear (laminar-like) law. Keeps explicit integration stable.
constexpr double kLinearBand = 0.02;

double flowFunction(double r, double k) {
    // psi(r) = sqrt( 2k/(k-1) * (r^(2/k) - r^((k+1)/k)) )
    const double t = std::pow(r, 2.0 / k) - std::pow(r, (k + 1.0) / k);
    return std::sqrt(std::max(0.0, 2.0 * k / (k - 1.0) * t));
}
} // namespace

double Orifice::massFlow(double area, double cd, const FlowEnd& a, const FlowEnd& b, double k) {
    if (area <= 0.0) return 0.0;
    const bool forward = a.p >= b.p;
    const FlowEnd& up = forward ? a : b;
    const FlowEnd& dn = forward ? b : a;
    if (up.p <= 0.0 || up.rho <= 0.0) return 0.0;

    const double rCrit = std::pow(2.0 / (k + 1.0), k / (k - 1.0));
    double r = std::max(dn.p / up.p, rCrit);

    double psi;
    if (r > 1.0 - kLinearBand) {
        // linearise between r = 1 (zero flow) and r = 1 - band
        const double psiBand = flowFunction(1.0 - kLinearBand, k);
        psi = psiBand * (1.0 - r) / kLinearBand;
    } else {
        psi = flowFunction(r, k);
    }
    const double m = cd * area * psi * std::sqrt(up.p * up.rho);
    return forward ? m : -m;
}

double Orifice::jetVelocity(double mdot, double area, double rhoUp, double pUp, double pDown, double k) {
    if (area <= 0.0 || std::abs(mdot) < 1e-9 || pUp <= 0.0) return 0.0;
    // density at the vena contracta from isentropic expansion to max(pDown, p*)
    const double rCrit = std::pow(2.0 / (k + 1.0), k / (k - 1.0));
    const double r = std::max(pDown / pUp, rCrit);
    const double rhoJet = rhoUp * std::pow(r, 1.0 / k);
    return std::abs(mdot) / (rhoJet * area);
}

} // namespace steam

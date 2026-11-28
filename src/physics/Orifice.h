#pragma once
// Compressible isentropic orifice / nozzle flow (de Saint-Venant & Wantzel).
// Handles both sub-critical and choked flow and flow reversal. For saturated
// steam the choked result reproduces Napier's empirical rule
// (m_dot ~ A * p / 70 in lb/s, in^2, psia) to within a few percent.

namespace steam {

struct FlowEnd {
    double p;    // Pa
    double rho;  // kg/m^3
};

namespace Orifice {
    // Signed mass flow [kg/s] from a to b (negative = from b to a).
    // area [m^2], cd discharge coefficient, k isentropic exponent.
    double massFlow(double area, double cd, const FlowEnd& a, const FlowEnd& b, double k);

    // Jet velocity of the stream leaving an orifice [m/s].
    double jetVelocity(double mdot, double area, double rhoUp, double pUp, double pDown, double k);
}

} // namespace steam

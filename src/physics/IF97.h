#pragma once
// IAPWS-IF97 industrial formulation for water and steam, Regions 1 and 2
// (fundamental Gibbs equations) plus helpers built on them.
//   W. Wagner et al., "The IAPWS Industrial Formulation 1997 for the
//   Thermodynamic Properties of Water and Steam", J. Eng. Gas Turbines Power
//   122 (2000) 150-182; IAPWS R7-97(2012).
// Region 1: compressed liquid, 273.15 K <= T <= 623.15 K, p_sat(T) <= p <= 100 MPa.
// Region 2: superheated vapour, up to 1073.15 K / 100 MPa (below the B23 line
//           above 623.15 K). Region 3 (near-critical dense fluid) is NOT
//           implemented; callers keep out of it (see OnceThroughBoiler).
// Units: SI (Pa, K, m^3/kg, J/kg, J/(kg K)).

namespace steam::IF97 {

constexpr double kR = 461.526;          // J/(kg K) specific gas constant
constexpr double kTc = 647.096;         // K, critical point
constexpr double kPc = 22.064e6;        // Pa

struct State {
    double p = 0, T = 0;
    double v = 0, h = 0, s = 0, u = 0, cp = 0;
};

State region1(double p, double T);
State region2(double p, double T);

// B23 boundary between Regions 2 and 3: p(T) and T(p).
double b23p(double T);
double b23T(double p);

// Single-phase properties: picks Region 1 below T_sat(p) (p < 16.53 MPa) or
// Region 2 above; at higher pressure, Region 1 up to 623.15 K and Region 2
// above the B23 line (Region 3 in between is approximated by blending).
State props(double p, double T);

// Saturated liquid / vapour on the saturation line (p <= 16.529 MPa).
State satLiquid(double p);
State satVapour(double p);

// Inverse functions (Newton iteration on the forward equations).
double T_ph(double p, double h);   // superheated vapour / supercritical (Region 2)
double T_ps(double p, double s);   // Region 2

// End state of an isentropic expansion from entropy s to pressure p:
// superheated (Region 2) or wet (quality x on the saturation line).
struct Expansion { double h; double T; double x; };   // x = 1 if superheated
Expansion isentropic(double p, double s);

} // namespace steam::IF97

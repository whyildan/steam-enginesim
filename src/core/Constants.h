#pragma once

namespace steam {

constexpr double kPi        = 3.14159265358979323846;
constexpr double kTwoPi     = 2.0 * kPi;
constexpr double kPatm      = 101325.0;     // Pa
constexpr double kTamb      = 288.15;       // K (15 degC)
constexpr double kG         = 9.80665;      // m/s^2
constexpr double kRsteam    = 461.526;      // J/(kg K), specific gas constant of water vapour
constexpr double kGammaSteam= 1.30;         // isentropic exponent, slightly superheated steam
constexpr double kSigma     = 5.670374e-8;  // Stefan-Boltzmann, W/(m^2 K^4)
constexpr double kCpWater   = 4186.0;       // J/(kg K)
constexpr double kCpFlueGas = 1150.0;       // J/(kg K)
constexpr double kRhoAir    = 1.225;        // kg/m^3

inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline double lerp(double a, double b, double t) { return a + (b - a) * t; }
inline double sq(double v) { return v * v; }

} // namespace steam

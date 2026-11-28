#include "physics/SteamTables.h"

#include "physics/IF97.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace steam {
namespace {

// IAPWS-IF97, Region 4 coefficients (saturation line).
constexpr double n1  =  0.11670521452767e4;
constexpr double n2  = -0.72421316598380e6;
constexpr double n3  = -0.17073846940092e2;
constexpr double n4  =  0.12020824702470e5;
constexpr double n5  = -0.32325550322333e7;
constexpr double n6  =  0.14915108613530e2;
constexpr double n7  = -0.48232657361591e4;
constexpr double n8  =  0.40511340542057e6;
constexpr double n9  = -0.23855557567849;
constexpr double n10 =  0.65017534844798e3;

// Saturated steam table (pressure based). Units: kPa, m^3/kg, kJ/kg.
struct Row { double pk, vf, vg, uf, ug, hf, hg; };
constexpr Row kTable[] = {
    {   10.0,   0.001010, 14.670,  191.79, 2437.2,  191.81, 2583.9},
    {   20.0,   0.001017,  7.6481, 251.40, 2456.0,  251.42, 2608.9},
    {   50.0,   0.001030,  3.2403, 340.40, 2483.2,  340.54, 2645.2},
    {  101.325, 0.001043,  1.6734, 418.95, 2506.0,  419.06, 2675.6},
    {  150.0,   0.001053,  1.1594, 466.97, 2519.2,  467.13, 2693.1},
    {  200.0,   0.001061,  0.88578,504.50, 2529.1,  504.71, 2706.3},
    {  300.0,   0.001073,  0.60582,561.11, 2543.2,  561.43, 2724.9},
    {  400.0,   0.001084,  0.46242,604.22, 2553.1,  604.66, 2738.1},
    {  500.0,   0.001093,  0.37483,639.54, 2560.7,  640.09, 2748.1},
    {  600.0,   0.001101,  0.31560,669.72, 2566.8,  670.38, 2756.2},
    {  800.0,   0.001115,  0.24035,720.02, 2576.0,  720.87, 2768.3},
    { 1000.0,   0.001127,  0.19437,761.39, 2582.8,  762.51, 2777.1},
    { 1200.0,   0.001138,  0.16326,797.03, 2587.8,  798.33, 2783.8},
    { 1400.0,   0.001149,  0.14078,828.36, 2591.8,  829.97, 2788.9},
    { 1600.0,   0.001159,  0.12374,856.47, 2594.8,  858.33, 2792.8},
    { 1800.0,   0.001168,  0.11037,882.04, 2597.3,  884.14, 2795.9},
    { 2000.0,   0.001177,  0.09959,905.57, 2599.1,  907.92, 2798.3},
    { 2500.0,   0.001197,  0.07995,959.08, 2602.1,  962.07, 2801.9},
    { 3000.0,   0.001217,  0.06666,1004.6, 2603.2, 1008.3,  2803.2},
};
constexpr size_t kRows = std::size(kTable);

// Dense saturation table from IAPWS-IF97 Regions 1/2, uniform in ln(p).
struct Dense {
    static constexpr int N = 400;
    double lp0, dlp;
    SatProps row[N];
    Dense() {
        lp0 = std::log(SteamTables::kPmin);
        dlp = (std::log(SteamTables::kPmax) - lp0) / (N - 1);
        for (int i = 0; i < N; ++i) {
            const double p = std::exp(lp0 + i * dlp);
            const IF97::State f = IF97::satLiquid(p), g = IF97::satVapour(p);
            row[i] = {p, f.T, f.v, g.v, f.u, g.u, f.h, g.h, f.s, g.s};
        }
    }
};
const Dense& dense() {
    static const Dense d;
    return d;
}

} // namespace

double SteamTables::pSat(double T) {
    const double th = T + n9 / (T - n10);
    const double A = th * th + n1 * th + n2;
    const double B = n3 * th * th + n4 * th + n5;
    const double C = n6 * th * th + n7 * th + n8;
    const double x = 2.0 * C / (-B + std::sqrt(B * B - 4.0 * A * C));
    return x * x * x * x * 1e6; // MPa -> Pa
}

double SteamTables::tSat(double p) {
    const double beta = std::pow(p * 1e-6, 0.25);
    const double E = beta * beta + n3 * beta + n6;
    const double F = n1 * beta * beta + n4 * beta + n7;
    const double G = n2 * beta * beta + n5 * beta + n8;
    const double D = 2.0 * G / (-F - std::sqrt(F * F - 4.0 * E * G));
    const double s = n10 + D;
    return 0.5 * (s - std::sqrt(s * s - 4.0 * (n9 + n10 * D)));
}

SatProps SteamTables::sat(double p) {
    p = std::clamp(p, kPmin, kPmax);
    const Dense& D = dense();
    const double fi = std::clamp((std::log(p) - D.lp0) / D.dlp, 0.0, Dense::N - 1.000001);
    const int i0 = static_cast<int>(fi);
    const double w = fi - i0;
    const SatProps& r0 = D.row[i0];
    const SatProps& r1 = D.row[i0 + 1];
    auto DL = [w](double x, double y) { return x + (y - x) * w; };
    if (p > 3.0e6) {
        SatProps s;
        s.p = p;
        s.T = tSat(p);
        s.vf = DL(r0.vf, r1.vf);
        s.vg = std::exp(DL(std::log(r0.vg), std::log(r1.vg)));
        s.uf = DL(r0.uf, r1.uf);
        s.ug = DL(r0.ug, r1.ug);
        s.hf = DL(r0.hf, r1.hf);
        s.hg = DL(r0.hg, r1.hg);
        s.sf = DL(r0.sf, r1.sf);
        s.sg = DL(r0.sg, r1.sg);
        return s;
    }
    const double pk = p * 1e-3;
    size_t i = 0;
    while (i + 2 < kRows && kTable[i + 1].pk < pk) ++i;
    const Row& a = kTable[i];
    const Row& b = kTable[i + 1];
    const double t = (std::log(pk) - std::log(a.pk)) / (std::log(b.pk) - std::log(a.pk));
    auto L = [t](double x, double y) { return x + (y - x) * t; };
    SatProps s;
    s.p  = p;
    s.T  = tSat(p);
    s.vf = L(a.vf, b.vf);
    // vg ~ 1/p: interpolate ln(vg) for accuracy
    s.vg = std::exp(L(std::log(a.vg), std::log(b.vg)));
    s.uf = L(a.uf, b.uf) * 1e3;
    s.ug = L(a.ug, b.ug) * 1e3;
    s.hf = L(a.hf, b.hf) * 1e3;
    s.hg = L(a.hg, b.hg) * 1e3;
    s.sf = DL(r0.sf, r1.sf);
    s.sg = DL(r0.sg, r1.sg);
    return s;
}

} // namespace steam

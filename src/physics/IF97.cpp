#include "physics/IF97.h"

#include "physics/SteamTables.h"

#include <algorithm>
#include <cmath>

namespace steam::IF97 {
namespace {

// ---- Region 1 (Table 2 of IAPWS-IF97) ---------------------------------------
struct IJn { int I, J; double n; };
constexpr IJn kR1[34] = {
    {0, -2, 0.14632971213167},    {0, -1, -0.84548187169114},  {0, 0, -0.37563603672040e1},
    {0, 1, 0.33855169168385e1},   {0, 2, -0.95791963387872},   {0, 3, 0.15772038513228},
    {0, 4, -0.16616417199501e-1}, {0, 5, 0.81214629983568e-3}, {1, -9, 0.28319080123804e-3},
    {1, -7, -0.60706301565874e-3},{1, -1, -0.18990068218419e-1},{1, 0, -0.32529748770505e-1},
    {1, 1, -0.21841717175414e-1}, {1, 3, -0.52838357969930e-4},{2, -3, -0.47184321073267e-3},
    {2, 0, -0.30001780793026e-3}, {2, 1, 0.47661393906987e-4}, {2, 3, -0.44141845330846e-5},
    {2, 17, -0.72694996297594e-15},{3, -4, -0.31679644845054e-4},{3, 0, -0.28270797985312e-5},
    {3, 6, -0.85205128120103e-9}, {4, -5, -0.22425281908000e-5},{4, -2, -0.65171222895601e-6},
    {4, 10, -0.14341729937924e-12},{5, -8, -0.40516996860117e-6},{8, -11, -0.12734301741641e-8},
    {8, -6, -0.17424871230634e-9},{21, -29, -0.68762131295531e-18},{23, -31, 0.14478307828521e-19},
    {29, -38, 0.26335781662795e-22},{30, -39, -0.11947622640071e-22},{31, -40, 0.18228094581404e-23},
    {32, -41, -0.93537087292458e-25},
};

// ---- Region 2 ideal-gas part (Table 10) and residual part (Table 11) --------
struct Jn { int J; double n; };
constexpr Jn kR2o[9] = {
    {0, -0.96927686500217e1}, {1, 0.10086655968018e2}, {-5, -0.56087911283020e-2},
    {-4, 0.71452738081455e-1},{-3, -0.40710498223928}, {-2, 0.14240819171444e1},
    {-1, -0.43839511319450e1},{2, -0.28408632460772},  {3, 0.21268463753307e-1},
};
constexpr IJn kR2r[43] = {
    {1, 0, -0.17731742473213e-2}, {1, 1, -0.17834862292358e-1}, {1, 2, -0.45996013696365e-1},
    {1, 3, -0.57581259083432e-1}, {1, 6, -0.50325278727930e-1}, {2, 1, -0.33032641670203e-4},
    {2, 2, -0.18948987516315e-3}, {2, 4, -0.39392777243355e-2}, {2, 7, -0.43797295650573e-1},
    {2, 36, -0.26674547914087e-4},{3, 0, 0.20481737692309e-7},  {3, 1, 0.43870667284435e-6},
    {3, 3, -0.32277677238570e-4}, {3, 6, -0.15033924542148e-2}, {3, 35, -0.40668253562649e-1},
    {4, 1, -0.78847309559367e-9}, {4, 2, 0.12790717852285e-7},  {4, 3, 0.48225372718507e-6},
    {5, 7, 0.22922076337661e-5},  {6, 3, -0.16714766451061e-10},{6, 16, -0.21171472321355e-2},
    {6, 35, -0.23895741934104e2}, {7, 0, -0.59059564324270e-17},{7, 11, -0.12621808899101e-5},
    {7, 25, -0.38946842435739e-1},{8, 8, 0.11256211360459e-10}, {8, 36, -0.82311340897998e1},
    {9, 13, 0.19809712802088e-7}, {10, 4, 0.10406965210174e-18},{10, 10, -0.10234747095929e-12},
    {10, 14, -0.10018179379511e-8},{16, 29, -0.80882908646985e-10},{16, 50, 0.10693031879409},
    {18, 57, -0.33662250574171},  {20, 20, 0.89185845355421e-24},{20, 35, 0.30629316876232e-12},
    {20, 48, -0.42002467698208e-5},{21, 21, -0.59056029685639e-25},{22, 53, 0.37826947613457e-5},
    {23, 39, -0.12768608934681e-14},{24, 26, 0.73087610595061e-28},{24, 40, 0.55414715350778e-16},
    {24, 58, -0.94369707241210e-6},
};

// integer power (exponents up to |58|)
inline double ipow(double x, int n) {
    if (n < 0) return 1.0 / ipow(x, -n);
    double r = 1.0;
    while (n) { if (n & 1) r *= x; x *= x; n >>= 1; }
    return r;
}
} // namespace

State region1(double p, double T) {
    const double pi = p / 16.53e6, tau = 1386.0 / T;
    const double a = 7.1 - pi, b = tau - 1.222;
    double g = 0, gp = 0, gt = 0, gtt = 0;
    for (const auto& c : kR1) {
        const double aI = ipow(a, c.I), bJ = ipow(b, c.J);
        g += c.n * aI * bJ;
        gp += -c.n * c.I * ipow(a, c.I - 1) * bJ;
        gt += c.n * aI * c.J * ipow(b, c.J - 1);
        gtt += c.n * aI * c.J * (c.J - 1) * ipow(b, c.J - 2);
    }
    State s;
    s.p = p; s.T = T;
    s.v = pi * gp * kR * T / p;
    s.h = kR * T * tau * gt;
    s.u = kR * T * (tau * gt - pi * gp);
    s.s = kR * (tau * gt - g);
    s.cp = -kR * tau * tau * gtt;
    return s;
}

State region2(double p, double T) {
    const double pi = p / 1.0e6, tau = 540.0 / T;
    double g0 = std::log(pi), g0t = 0, g0tt = 0;
    for (const auto& c : kR2o) {
        g0 += c.n * ipow(tau, c.J);
        g0t += c.n * c.J * ipow(tau, c.J - 1);
        g0tt += c.n * c.J * (c.J - 1) * ipow(tau, c.J - 2);
    }
    const double g0p = 1.0 / pi;
    double gr = 0, grp = 0, grt = 0, grtt = 0;
    const double b = tau - 0.5;
    for (const auto& c : kR2r) {
        const double pI = ipow(pi, c.I), bJ = ipow(b, c.J);
        gr += c.n * pI * bJ;
        grp += c.n * c.I * ipow(pi, c.I - 1) * bJ;
        grt += c.n * pI * c.J * ipow(b, c.J - 1);
        grtt += c.n * pI * c.J * (c.J - 1) * ipow(b, c.J - 2);
    }
    State s;
    s.p = p; s.T = T;
    s.v = pi * (g0p + grp) * kR * T / p;
    s.h = kR * T * tau * (g0t + grt);
    s.u = kR * T * (tau * (g0t + grt) - pi * (g0p + grp));
    s.s = kR * (tau * (g0t + grt) - (g0 + gr));
    s.cp = -kR * tau * tau * (g0tt + grtt);
    return s;
}

double b23p(double T) {
    return (0.34805185628969e3 - 0.11671859879975e1 * T + 0.10192970039326e-2 * T * T) * 1e6;
}
double b23T(double p) {
    return 0.57254459862746e3 + std::sqrt(std::max(0.0, (p * 1e-6 - 0.13918839778870e2) / 0.10192970039326e-2));
}

State props(double p, double T) {
    if (p <= 16.529e6) {
        return T < SteamTables::tSat(p) ? region1(p, T) : region2(p, T);
    }
    if (T <= 623.15) return region1(p, T);
    const double tb = b23T(p);
    if (T >= tb) return region2(p, T);
    // Region 3 not implemented: blend between the Region 1 limit and the B23 line
    const State a = region1(p, 623.15), c = region2(p, tb);
    const double w = (T - 623.15) / (tb - 623.15);
    State s;
    s.p = p; s.T = T;
    s.v = a.v + (c.v - a.v) * w;
    s.h = a.h + (c.h - a.h) * w;
    s.s = a.s + (c.s - a.s) * w;
    s.u = a.u + (c.u - a.u) * w;
    s.cp = (c.h - a.h) / (tb - 623.15);
    return s;
}

State satLiquid(double p) { p = std::min(p, 16.529e6); return region1(p, SteamTables::tSat(p)); }
State satVapour(double p) { p = std::min(p, 16.529e6); return region2(p, SteamTables::tSat(p)); }

double T_ph(double p, double h) {
    // Newton on Region 2 (or the blended near-critical zone at high pressure)
    double T = std::max(SteamTables::tSat(std::min(p, 16.529e6)) + 1.0, 700.0);
    for (int i = 0; i < 40; ++i) {
        const State s = props(p, T);
        const double dT = (h - s.h) / std::max(s.cp, 500.0);
        T = std::clamp(T + dT, 273.16, 1073.15);
        if (std::abs(dT) < 1e-6) break;
    }
    return T;
}

double T_ps(double p, double s) {
    double T = 700.0;
    for (int i = 0; i < 40; ++i) {
        const State st = props(p, T);
        const double dT = (s - st.s) * T / std::max(st.cp, 500.0);   // ds/dT = cp/T
        T = std::clamp(T + dT, 273.16, 1073.15);
        if (std::abs(dT) < 1e-6) break;
    }
    return T;
}

Expansion isentropic(double p, double s) {
    if (p < 16.529e6) {
        const State g = satVapour(p);
        if (s < g.s) {
            const State f = satLiquid(p);
            const double x = std::clamp((s - f.s) / (g.s - f.s), 0.0, 1.0);
            return {f.h + x * (g.h - f.h), g.T, x};
        }
    }
    const double T = T_ps(p, s);
    return {props(p, T).h, T, 1.0};
}

} // namespace steam::IF97

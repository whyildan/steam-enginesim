#include "physics/Cylinder.h"

#include "physics/Orifice.h"
#include "physics/SteamTables.h"

#include <algorithm>
#include <cmath>

namespace steam {

Cylinder::Cylinder(const CylinderConfig& cfg, double phase) : cfg_(cfg), phase_(phase) {
    pistonArea_ = 0.25 * kPi * sq(cfg_.bore);
    rodArea_ = 0.25 * kPi * sq(cfg_.pistonRodDiam);
    clearanceVol_ = cfg_.clearanceFrac * pistonArea_ * cfg_.stroke;
    reset(kPatm, kTamb + 60.0);
}

void Cylinder::reset(double pInit, double TInit) {
    const double x = pistonPos(phase_);
    ends_[0] = {};
    ends_[1] = {};
    ends_[0].gas.setState(pInit, TInit, headVolume(x));
    ends_[1].gas.setState(pInit, TInit, crankVolume(x));
    Twall_ = TInit;
    film_ = condRate_ = 0.0;
    x_ = x;
    force_ = 0.0;
}

double Cylinder::pistonPos(double th) const {
    const double r = 0.5 * cfg_.stroke, l = cfg_.rodLength;
    const double s = std::sin(th);
    return r * (1.0 - std::cos(th)) + l - std::sqrt(l * l - r * r * s * s);
}

double Cylinder::dPistonPos(double th) const {
    const double r = 0.5 * cfg_.stroke, l = cfg_.rodLength;
    const double s = std::sin(th), c = std::cos(th);
    return r * s + (r * r * s * c) / std::sqrt(l * l - r * r * s * s);
}

double Cylinder::headVolume(double x) const { return clearanceVol_ + pistonArea_ * x; }
double Cylinder::crankVolume(double x) const {
    return clearanceVol_ + (pistonArea_ - rodArea_) * (cfg_.stroke - x);
}

ValveTiming Cylinder::timing(const ValveGearConfig& vg, double reverser, double stroke, double rodLength) {
    ValveTiming t{};
    const double minTravel = vg.steamLap + vg.lead;
    const double rev = clampd(reverser, -1.0, 1.0);
    t.halfTravel = minTravel + std::abs(rev) * (vg.maxHalfTravel - minTravel) + 1e-6;
    t.advance = std::asin(clampd(minTravel / t.halfTravel, -1.0, 1.0));
    t.direction = rev >= 0.0 ? 1.0 : -1.0;
    // cut-off: valve edge returns to the steam lap
    const double thc = kPi - std::asin(clampd(vg.steamLap / t.halfTravel, -1.0, 1.0)) - t.advance;
    const double r = 0.5 * stroke, l = rodLength;
    const double s = std::sin(thc);
    const double x = r * (1.0 - std::cos(thc)) + l - std::sqrt(l * l - r * r * s * s);
    t.cutoff = clampd(x / stroke, 0.0, 1.0);
    return t;
}

double Cylinder::valvePos(double crank, const ValveTiming& vt) const {
    return vt.halfTravel * std::sin(vt.direction * crank + vt.advance);
}

double Cylinder::step(double dt, double crankAngle, double omega, const ValveTiming& vt,
                      GasVolume& chest, GasVolume& exhaust, double drainOpen,
                      double& mChest, double& eChest, double& mExh, double& eExh,
                      double& mDrainTotal) {
    (void)omega;
    const ValveGearConfig& vg = cfg_.valve;
    const double th = crankAngle + phase_;
    const double x = pistonPos(th);
    valvePos_ = valvePos(th, vt);
    x_ = x;

    // Port openings (valve diagram)
    const double xv = valvePos_;
    const double headAdm = clampd(xv - vg.steamLap, 0.0, vg.portWidth);
    const double headExh = clampd(-xv - vg.exhaustLap, 0.0, vg.portWidth);
    const double crankAdm = clampd(-xv - vg.steamLap, 0.0, vg.portWidth);
    const double crankExh = clampd(xv - vg.exhaustLap, 0.0, vg.portWidth);
    ends_[0].admissionArea = headAdm * vg.portLength;
    ends_[0].exhaustArea   = headExh * vg.portLength;
    ends_[1].admissionArea = crankAdm * vg.portLength;
    ends_[1].exhaustArea   = crankExh * vg.portLength;

    const double newV[2] = {headVolume(x), crankVolume(x)};
    const double k = GasVolume::k;
    const FlowEnd chestEnd{chest.p(), chest.rho()};
    const FlowEnd exhEnd{exhaust.p(), exhaust.rho()};
    const FlowEnd atm{kPatm, kRhoAir};
    double qWallTotal = 0.0;
    double netCond = 0.0;
    constexpr double kHfg = 2.2e6; // J/kg latent heat (approx. over the working range)

    for (int i = 0; i < 2; ++i) {
        CylinderEnd& e = ends_[i];
        GasVolume& g = e.gas;
        const FlowEnd self{g.p(), g.rho()};

        const double ma = Orifice::massFlow(e.admissionArea, vg.cd, chestEnd, self, k); // + into cyl
        const double me = Orifice::massFlow(e.exhaustArea, vg.cd, self, exhEnd, k);     // + out of cyl
        const double md = std::max(0.0, Orifice::massFlow(cfg_.drainCockArea * drainOpen, 0.6, self, atm, k));

        const double ha = ma >= 0 ? chest.h() : g.h();
        const double he = me >= 0 ? g.h() : exhaust.h();

        // Wall heat exchange (initial condensation / re-evaporation surrogate)
        const double xEnd = (i == 0) ? x : (cfg_.stroke - x);
        const double aWall = 2.0 * pistonArea_ + kPi * cfg_.bore * xEnd;
        const double qWall = cfg_.wallH * aWall * (Twall_ - g.T());
        qWallTotal += qWall;

        // Initial condensation / re-evaporation: steam condenses on walls colder
        // than its saturation temperature and the film flashes off again when the
        // pressure falls during exhaust (the classic cylinder loss that
        // superheating and compounding reduce).
        const double p = g.p();
        double mc = 0.0, ec = 0.0, qLatent = 0.0;
        if (p > 2000.0) {
            const double Ts = SteamTables::tSat(p);
            if (Twall_ < Ts) {
                mc = std::min(cfg_.condensationH * aWall * (Ts - Twall_) / kHfg, 0.3 * g.m / dt);
                ec = mc * g.h();
                qLatent = mc * kHfg;
                film_ += mc * dt;
            } else if (film_ > 0.0) {
                const double mev = std::min(cfg_.condensationH * aWall * (Twall_ - Ts) / kHfg, film_ / dt);
                mc = -mev;
                ec = -mev * GasVolume::cp * Ts;
                qLatent = -mev * kHfg;
                film_ = std::max(0.0, film_ - mev * dt);
            }
        }
        qWallTotal -= qLatent; // latent heat goes into (or comes out of) the wall
        netCond += mc;

        const double dV = newV[i] - g.V;
        g.m += (ma - me - md - mc) * dt;
        g.U += (ma * ha - me * he - md * g.h() + qWall - ec) * dt - p * dV;
        g.V = newV[i];
        g.m = std::max(g.m, 1e-7);
        g.U = std::max(g.U, g.m * GasVolume::cv * 200.0);

        e.mAdmission = ma;
        e.mExhaust = me;
        e.exhaustJetVel = me > 0 ? Orifice::jetVelocity(me, e.exhaustArea * vg.cd, g.rho(), p, exhEnd.p, k) : 0.0;
        e.mDrain = md;
        mChest += ma;
        eChest += ma * ha;
        mExh += me;
        eExh += me * he;
        mDrainTotal += md;
    }

    condRate_ += (netCond - condRate_) * std::min(1.0, dt / 0.5);
    // drain cocks also blow the water film out
    film_ = std::max(0.0, film_ - drainOpen * 0.02 * dt);

    // wall: exchange with steam, jacketing from the steam chest, loss to ambient
    const double qJacket = 400.0 * (chest.T() - Twall_) - 30.0 * (Twall_ - kTamb);
    Twall_ += (qJacket - qWallTotal) / cfg_.wallCapacity * dt;

    const double pH = ends_[0].gas.p(), pC = ends_[1].gas.p();
    force_ = pH * pistonArea_ - pC * (pistonArea_ - rodArea_) - kPatm * rodArea_;
    return force_ * dPistonPos(th);
}

} // namespace steam

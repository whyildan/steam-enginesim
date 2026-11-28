#include "physics/Engine.h"

#include "physics/Orifice.h"

#include <algorithm>
#include <cmath>

namespace steam {

namespace {
constexpr double kZeuner = 1.135; // saturated steam isentropic exponent
}

Engine::Engine(const EngineConfig& cfg)
    : cfg_(cfg), firebox_(cfg.firebox), boiler_(cfg.boiler), loco_(cfg.loco), mill_(cfg.stationary) {
    for (double ph : cfg_.cylinderPhases) cyl_.emplace_back(cfg_.cylinder, ph);
    if (cyl_.size() > static_cast<size_t>(kMaxCylinders)) cyl_.erase(cyl_.begin() + kMaxCylinders, cyl_.end());
    reset();
}

void Engine::reset() {
    firebox_.reset();
    boiler_.reset();
    loco_.reset();
    mill_.reset();
    for (auto& c : cyl_) c.reset(kPatm, 373.15);
    chest_.setState(kPatm * 1.05, 380.0, cfg_.steamChestVolume);
    exhaust_.setState(kPatm, 373.15, cfg_.exhaustVolume);
    time_ = 0;
    slowCounter_ = 0;
    accDt_ = accSteam_ = accFeed_ = 0;
    exhaustSmoothed_ = 0;
    regFlow_ = regEff_ = whistleFlow_ = blowerFlow_ = drainFlow_ = feed_ = 0;
    power_ = torque_ = 0;
    totalExhaust_ = totalSafety_ = totalWhistle_ = totalDrain_ = totalEvap_ = totalBurnt_ = 0;
    frame_ = {};
}

double Engine::crankAngle() const {
    return cfg_.type == EngineType::Locomotive ? loco_.crankAngle() : mill_.crankAngle();
}
double Engine::omega() const {
    return cfg_.type == EngineType::Locomotive ? loco_.omega() : mill_.omega();
}

void Engine::step(double dt, const ControlState& c) {
    lastControls_ = c;
    if (time_ == 0.0) slowDecimation_ = std::max(1, static_cast<int>(std::lround(0.001 / dt)));
    const bool isLoco = cfg_.type == EngineType::Locomotive;

    const SatProps& bp = boiler_.props();
    const FlowEnd boilerEnd{bp.p, bp.rhoG()};
    const FlowEnd atm{kPatm, kRhoAir};

    // --- regulator (with Watt governor on the stationary engine) ------------
    regEff_ = clampd(c.regulator, 0.0, 1.0);
    if (!isLoco && c.governor) regEff_ *= mill_.governorThrottle();
    const double regArea = cfg_.regulatorArea * std::pow(regEff_, 1.5); // progressive regulator
    regFlow_ = Orifice::massFlow(regArea, 0.80, boilerEnd, {chest_.p(), chest_.rho()}, kZeuner);
    const double hReg = regFlow_ >= 0 ? GasVolume::cp * bp.T : chest_.h();

    // --- auxiliary steam users -----------------------------------------------
    whistleFlow_ = std::max(0.0, Orifice::massFlow(cfg_.whistleArea * clampd(c.whistle, 0.0, 1.0), 0.75,
                                                   boilerEnd, atm, kZeuner));
    blowerFlow_ = isLoco ? std::max(0.0, Orifice::massFlow(cfg_.blowerArea * clampd(c.blower, 0.0, 1.0), 0.8,
                                                           boilerEnd, atm, kZeuner))
                         : 0.0;
    // injector delivers only above ~2 bar; the water valve sets the rate
    feed_ = (c.injector && bp.p > 2.0e5) ? cfg_.injectorFlow * clampd(c.feedValve, 0.0, 1.0) : 0.0;

    // --- cylinders ---------------------------------------------------------------
    timing_ = Cylinder::timing(cfg_.cylinder.valve, c.reverser, cfg_.cylinder.stroke, cfg_.cylinder.rodLength);
    const double crank = crankAngle();
    const double w = omega();
    double mC = 0, eC = 0, mE = 0, eE = 0, mD = 0;
    torque_ = 0;
    const double drainOpen = c.drainCocks ? 1.0 : 0.0;
    for (size_t i = 0; i < cyl_.size(); ++i) {
        double mDi = 0;
        torque_ += cyl_[i].step(dt, crank, w, timing_, chest_, exhaust_, drainOpen, mC, eC, mE, eE, mDi);
        frame_.drainFlow[i] = mDi;
        mD += mDi;
    }
    drainFlow_ = mD;

    // --- steam chest ---------------------------------------------------------------
    chest_.m += (regFlow_ - mC) * dt;
    chest_.U += (regFlow_ * hReg - eC - 40.0 * (chest_.T() - kTamb)) * dt;
    chest_.m = std::max(chest_.m, 1e-6);
    chest_.U = std::max(chest_.U, chest_.m * GasVolume::cv * 250.0);

    // --- exhaust volume -> blast nozzle -> atmosphere ----------------------------------
    const double mN = Orifice::massFlow(cfg_.blastNozzleArea, 0.92, {exhaust_.p(), exhaust_.rho()}, atm, GasVolume::k);
    const double hN = mN >= 0 ? exhaust_.h() : GasVolume::cp * kTamb;
    exhaust_.m += (mE - mN) * dt;
    exhaust_.U += (eE - mN * hN - 60.0 * (exhaust_.T() - kTamb)) * dt;
    exhaust_.m = std::max(exhaust_.m, 1e-6);
    exhaust_.U = std::max(exhaust_.U, exhaust_.m * GasVolume::cv * 250.0);
    const double jetV = Orifice::jetVelocity(mN, cfg_.blastNozzleArea, exhaust_.rho(), exhaust_.p(), kPatm, GasVolume::k);
    exhaustSmoothed_ += (std::max(0.0, mN) + 3.0 * blowerFlow_ - exhaustSmoothed_) * std::min(1.0, dt / 0.4);

    // --- mechanics ---------------------------------------------------------------------
    DriveInputs di{torque_, c.brake, c.grade * 0.01, c.wetRail, c.sanding};
    if (isLoco) loco_.step(dt, di); else mill_.step(dt, di);
    const double pInst = torque_ * omega();
    power_ += (pInst - power_) * std::min(1.0, dt / 0.5);

    // --- slow loop: boiler + firebox --------------------------------------------------
    accDt_ += dt;
    accSteam_ += (std::max(0.0, regFlow_) + whistleFlow_ + blowerFlow_) * dt;
    accFeed_ += feed_ * dt;
    // reverse flow into the boiler is ignored (non-return regulator behaviour)
    if (++slowCounter_ >= slowDecimation_) {
        const double q = firebox_.step(accDt_, {c.firing, c.blower, exhaustSmoothed_, boiler_.temperature(), c.damper});
        boiler_.step(accDt_, q, accSteam_ / accDt_, accFeed_ / accDt_);
        totalSafety_ += boiler_.safety().flow * accDt_;
        totalEvap_ += std::max(0.0, boiler_.steamGeneration()) * accDt_;
        totalBurnt_ += firebox_.burnRate() * accDt_;
        slowCounter_ = 0;
        accDt_ = accSteam_ = accFeed_ = 0;
    }

    totalExhaust_ += std::max(0.0, mN) * dt;
    totalWhistle_ += whistleFlow_ * dt;
    totalDrain_ += mD * dt;
    time_ += dt;

    // --- frame for the sound model ------------------------------------------------------
    EngineFrame& f = frame_;
    f.type = cfg_.type;
    f.exhaustFlow = mN;
    f.exhaustJetVel = jetV;
    {
        // release jets through the exhaust ports: acoustic power W ~ m U^7 (Lighthill),
        // pressure amplitude ~ sqrt(W); spectrum peaks at St = f h / U ~ 0.2
        double drive = 0, fw = 0;
        for (auto& cy : cyl_) {
            for (const CylinderEnd* e : {&cy.head(), &cy.crank()}) {
                if (e->mExhaust <= 0) continue;
                const double u = e->exhaustJetVel / 300.0;
                const double d = std::sqrt(e->mExhaust / 0.5 * std::pow(u, 7.0));
                const double h = std::max(0.004, e->exhaustArea / cfg_.cylinder.valve.portLength);
                drive += d;
                fw += d * 0.2 * e->exhaustJetVel / h;
            }
        }
        f.portNoise = drive;
        f.portJetFreq = drive > 1e-9 ? fw / drive : 3000.0;
    }
    double pCylMax = 0;
    for (auto& cy : cyl_) pCylMax = std::max({pCylMax, cy.head().gas.p(), cy.crank().gas.p()});
    f.drainJetVel = std::sqrt(std::max(0.0, 2.0 * (pCylMax - kPatm) / 0.8));
    f.safetyFlow = boiler_.safety().flow;
    f.safetyJetVel = boiler_.safety().lift > 0.01 ? 450.0 : 0.0;
    f.whistleFlow = whistleFlow_;
    f.whistleValve = c.whistle;
    f.whistleJetVel = Orifice::jetVelocity(whistleFlow_, cfg_.whistleArea * std::max(0.05f, c.whistle),
                                           bp.rhoG(), bp.p, kPatm, kZeuner);
    f.blowerFlow = blowerFlow_;
    f.injectorSteam = feed_ * cfg_.injectorSteamRatio;
    f.boilerPressure = bp.p;
    f.boilerTemp = bp.T;
    f.burnRate = firebox_.burnRate();
    f.airFlow = firebox_.airFlow();
    f.heatRelease = firebox_.heatRelease();
    f.crank = crankAngle();
    f.omega = omega();
    f.speed = isLoco ? loco_.speed() : 0.0;
    f.distance = isLoco ? loco_.distance() : 0.0;
    f.slipVel = isLoco ? loco_.slipVelocity() : 0.0;
    f.nCyl = static_cast<int>(cyl_.size());
    for (size_t i = 0; i < cyl_.size(); ++i) {
        f.cylForce[i] = cyl_[i].lastForce();
        f.cylCrank[i] = f.crank + cyl_[i].phase();
        f.valvePos[i] = cyl_[i].lastValvePos();
    }
    f.governorPhi = isLoco ? 0.0 : mill_.governorAngle();
}

void Engine::fillSnapshot(Snapshot& s) const {
    const bool isLoco = cfg_.type == EngineType::Locomotive;
    s.type = cfg_.type;
    s.time = time_;
    s.pBoiler = boiler_.pressure();
    s.tBoiler = boiler_.temperature();
    s.level = boiler_.level();
    s.levelApparent = boiler_.apparentLevel();
    s.waterMass = boiler_.waterMass();
    s.steamMass = boiler_.steamMass();
    s.steamGen = boiler_.steamGeneration();
    s.safetyLift = boiler_.safety().lift;
    s.safetyFlow = boiler_.safety().flow;
    s.safetyOpen = boiler_.safety().open;
    s.safetySetAbs = boiler_.safetySetAbs();
    s.crownLevel = cfg_.boiler.crownSheetLevel;
    s.lowWater = boiler_.lowWater();

    s.gasTemp = firebox_.gasTemp();
    s.burnRate = firebox_.burnRate();
    s.heatRelease = firebox_.heatRelease();
    s.heatToWater = firebox_.heatToWater();
    s.bedMass = firebox_.bedMass();
    s.airExcess = firebox_.airExcess();
    s.stackTemp = firebox_.stackTemp();
    s.airFlow = firebox_.airFlow();

    s.pChest = chest_.p();
    s.tChest = chest_.T();
    s.pExhaust = exhaust_.p();
    s.regulatorFlow = regFlow_;
    s.exhaustFlow = frame_.exhaustFlow;
    s.exhaustJetVel = frame_.exhaustJetVel;
    s.whistleFlow = whistleFlow_;
    s.blowerFlow = blowerFlow_;
    s.drainFlow = drainFlow_;
    s.injectorFeed = feed_;
    s.cutoff = timing_.cutoff;
    s.effectiveRegulator = regEff_;

    s.crank = crankAngle();
    s.omega = omega();
    s.rpm = omega() * 60.0 / kTwoPi;
    s.speed = isLoco ? loco_.speed() : 0.0;
    s.distance = isLoco ? loco_.distance() : 0.0;
    s.slipVel = isLoco ? loco_.slipVelocity() : 0.0;
    s.tractive = isLoco ? loco_.tractiveForce() : 0.0;
    s.indicatedPower = power_;
    s.governorPhi = isLoco ? 0.0 : mill_.governorAngle();
    s.governorThrottle = isLoco ? 1.0 : mill_.governorThrottle();
    s.loadTorque = isLoco ? 0.0 : mill_.loadTorque();

    s.totalExhaust = totalExhaust_;
    s.totalSafety = totalSafety_;
    s.totalWhistle = totalWhistle_;
    s.totalDrain = totalDrain_;
    s.totalEvaporated = totalEvap_;
    s.totalBurnt = totalBurnt_;

    s.nCyl = static_cast<int>(cyl_.size());
    for (size_t i = 0; i < cyl_.size(); ++i) {
        const Cylinder& c = cyl_[i];
        CylinderSnap& cs = s.cyl[i];
        cs.pHead = c.head().gas.p();
        cs.pCrank = c.crank().gas.p();
        cs.vHead = c.head().gas.V;
        cs.vCrank = c.crank().gas.V;
        cs.tHead = c.head().gas.T();
        cs.tCrank = c.crank().gas.T();
        cs.piston = c.lastPistonPos();
        cs.valve = c.lastValvePos();
        cs.force = c.lastForce();
        cs.wallT = c.wallTemp();
        cs.admHead = c.head().admissionArea;
        cs.exhHead = c.head().exhaustArea;
        cs.admCrank = c.crank().admissionArea;
        cs.exhCrank = c.crank().exhaustArea;
    }
    s.controls = lastControls_;
}

void Engine::fillTelemetry(TelemetrySample& t) const {
    t.t = static_cast<float>(time_);
    t.crank = static_cast<float>(crankAngle());
    t.pBoiler = static_cast<float>(boiler_.pressure());
    t.pChest = static_cast<float>(chest_.p());
    t.pExhaust = static_cast<float>(exhaust_.p());
    t.mExhaust = static_cast<float>(frame_.exhaustFlow);
    for (size_t i = 0; i < cyl_.size(); ++i) {
        t.p[2 * i] = static_cast<float>(cyl_[i].head().gas.p());
        t.p[2 * i + 1] = static_cast<float>(cyl_[i].crank().gas.p());
        t.v[2 * i] = static_cast<float>(cyl_[i].head().gas.V);
        t.v[2 * i + 1] = static_cast<float>(cyl_[i].crank().gas.V);
    }
}

} // namespace steam

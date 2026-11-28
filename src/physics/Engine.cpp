#include "physics/Engine.h"

#include "physics/IF97.h"
#include "physics/Orifice.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace steam {

namespace {
constexpr double kZeuner = 1.135;  // saturated steam isentropic exponent
constexpr double kHfgFeed = 2.25e6;
}

Engine::Engine(const EngineConfig& cfg)
    : cfg_(cfg), firebox_(cfg.firebox), boiler_(cfg.boiler), cond_(cfg.condenser), mech_(governedMech(cfg)), turb_(cfg.turbine), otb_(sizeOnceThrough(cfg)),
      alt_(cfg.alternator), elec_(cfg.load, cfg.protection, cfg.alternator.ratedKVA) {
    turbine_ = cfg_.primeMover == PrimeMover::Turbine;
    ot_ = cfg_.boilerType == BoilerType::OnceThrough;
    const auto phases = turbine_ ? std::vector<double>{} : cfg_.cylinderPhases();
    for (size_t i = 0; i < phases.size() && i < static_cast<size_t>(kMaxCylinders); ++i) {
        const bool lp = cfg_.layout == Layout::TandemCompound && i == 1;
        cyl_.emplace_back(lp ? cfg_.lp : cfg_.hp, phases[i]);
    }
    mech_.setExtraInertia(alt_.reflectedInertia());
    reset();
}

// The governor's spindle gearing is chosen for the engine speed that gives
// rated frequency, as a builder would for the set it is fitted to.
// The once-through boiler is sized from the firing capacity and operated at the
// safety-valve setting less the usual margin, at the configured outlet temperature.
OnceThroughConfig Engine::sizeOnceThrough(const EngineConfig& cfg) {
    OnceThroughConfig o = cfg.onceThrough;
    o.designPressure = cfg.boiler.safetySetGauge + kPatm - 0.4e5;
    const double hOut = IF97::props(o.designPressure, o.designTemp).h;
    o.designFlow = cfg.firebox.maxFiringRate * cfg.firebox.lhv * 0.92 / std::max(1.0e6, hOut - 4.0e5);
    const double k = cfg.firebox.maxFiringRate / 0.3;
    o.metalCapacity = 1.5e6 * k;   // the hot tube metal (fast to overheat without flow)
    o.alphaA = 1.0e6 * k;
    o.volume = 1.5 * k;
    o.reliefArea = 1.5e-3 * k;
    return o;
}

MechanicsConfig Engine::governedMech(const EngineConfig& cfg) {
    MechanicsConfig m = cfg.mech;
    m.governorRatio = Mechanics::ratioForSpeed(m, cfg.ratedEngineRpm() * kTwoPi / 60.0);
    return m;
}

void Engine::reset() {
    firebox_.reset();
    boiler_.reset();
    mech_.reset();
    turb_.reset();
    otb_.reset();
    tubeTrip_ = false;
    otFeedInteg_ = 0.0;
    otFeedCmd_ = ot_ ? otb_.config().designFlow * 0.6 / std::max(1e-3, cfg_.injectorFlow) : 0.0;
    alt_.reset();
    elec_.reset();
    cond_.reset();
    const double pExh = cfg_.condenser.enabled ? cond_.pressure() : kPatm;
    for (auto& c : cyl_) c.reset(pExh, 373.15);
    chest_.setState(kPatm * 1.05, 380.0, cfg_.steamChestVolume);
    receiver_.setState(pExh, 373.15, cfg_.receiverVolume);
    exhaust_.setState(pExh, 373.15, cfg_.exhaustVolume);
    time_ = 0;
    slowCounter_ = 0;
    accDt_ = accSteam_ = accFeed_ = accFeedEnergy_ = accExhaust_ = 0;
    feedTempBoiler_ = cfg_.boiler.feedTemperature;
    regFlow_ = regEff_ = whistleFlow_ = drainFlow_ = feed_ = 0;
    feedTemp_ = cfg_.boiler.feedTemperature;
    firingCmd_ = feedValveCmd_ = autoFireInteg_ = 0;
    torque_ = indicatedP_ = fuelP_ = steamP_ = steamFlowS_ = elecS_ = fanS_ = 0;
    totalExhaust_ = totalSafety_ = totalWhistle_ = totalDrain_ = totalBurnt_ = totalWater_ = 0;
    overspeedTrip_ = false;
    bearingT_ = kTamb + 15.0;
    speedRatio_ = 0.0;
    bearingTrip_ = false;
    firstStep_ = true;
    frame_ = {};
}

void Engine::step(double dt, const ControlState& c) {
    if (firstStep_) {
        slowDecimation_ = std::max(1, static_cast<int>(std::lround(0.001 / dt)));
        lastReset_ = c.resetTrips;
        lastResetOt_ = c.resetTrips;
        firstStep_ = false;
    }
    lastControls_ = c;
    const SatProps& bp = boiler_.props();
    const double pB = boilerPressure();
    const double rhoB = ot_ ? otb_.density() : bp.rhoG();
    const double tSteam = steamTemperature();
    const FlowEnd boilerEnd{pB, rhoB};
    const FlowEnd atm{kPatm, kRhoAir};
    const bool compound = cfg_.layout == Layout::TandemCompound;

    // --- trips ----------------------------------------------------------------
    if (c.resetTrips != lastReset_) {
        lastReset_ = c.resetTrips;
        overspeedTrip_ = false;
        if (bearingT_ < kTamb + 75.0) bearingTrip_ = false;   // only once the bearing has cooled
    }
    if (mech_.omega() > cfg_.protection.overspeedPu * alt_.ratedEngineOmega()) {
        if (!overspeedTrip_) elec_.forceTrip(TripReason::Overspeed);
        overspeedTrip_ = true;
    }
    if (c.resetTrips != lastResetOt_) {
        lastResetOt_ = c.resetTrips;
        if (otb_.metalTemp() < 800.0) tubeTrip_ = false;
    }

    double mOut = 0.0, jetV = 0.0, mD = 0.0;
    if (!turbine_) {
        // --- stop valve x governor --------------------------------------------------
        regEff_ = clampd(c.regulator, 0.0, 1.0);
        if (c.governor) regEff_ *= mech_.governorThrottle();
        if (overspeedTrip_ || bearingTrip_ || tubeTrip_) regEff_ = 0.0;
        const double regArea = cfg_.regulatorArea * std::pow(regEff_, 1.5);
        regFlow_ = Orifice::massFlow(regArea, 0.80, boilerEnd, {chest_.p(), chest_.rho()}, kZeuner);
        // superheated steam enters the chest above saturation temperature
        const double hReg = regFlow_ >= 0 ? GasVolume::cp * tSteam : chest_.h();

        whistleFlow_ = std::max(0.0, Orifice::massFlow(cfg_.whistleArea * clampd(c.whistle, 0.0, 1.0), 0.75,
                                                       boilerEnd, atm, kZeuner));

        // --- cylinders ------------------------------------------------------------------
        double torque = 0;
        mD = 0;
        double mCh = 0, eCh = 0;           // out of the chest
        double mRecIn = 0, eRecIn = 0;     // into the receiver (HP exhaust)
        double mRecOut = 0, eRecOut = 0;   // out of the receiver (LP admission)
        double mEx = 0, eEx = 0;           // into the exhaust
        const double drainOpen = c.drainCocks ? 1.0 : 0.0;
        const double crank = mech_.crankAngle(), w = mech_.omega();
        for (size_t i = 0; i < cyl_.size(); ++i) {
            const bool isLp = compound && i == 1;
            const CylinderConfig& cc = cyl_[i].config();
            timing_[i] = Cylinder::timing(cc.valve, isLp ? c.cutoffLP : c.cutoff, cc.stroke, cc.rodLength);
            double mDi = 0;
            if (!compound) {
                torque += cyl_[i].step(dt, crank, w, timing_[i], chest_, exhaust_, drainOpen, mCh, eCh, mEx, eEx, mDi);
            } else if (!isLp) {
                torque += cyl_[i].step(dt, crank, w, timing_[i], chest_, receiver_, drainOpen, mCh, eCh, mRecIn, eRecIn, mDi);
            } else {
                torque += cyl_[i].step(dt, crank, w, timing_[i], receiver_, exhaust_, drainOpen, mRecOut, eRecOut, mEx, eEx, mDi);
            }
            frame_.drainFlow[i] = mDi;
            mD += mDi;
        }
        torque_ = torque;
        drainFlow_ = mD;

        auto integrate = [dt](GasVolume& g, double dm, double dE) {
            g.m = std::max(g.m + dm * dt, 1e-6);
            g.U = std::max(g.U + dE * dt, g.m * GasVolume::cv * 250.0);
        };
        integrate(chest_, regFlow_ - mCh, regFlow_ * hReg - eCh - 40.0 * (chest_.T() - kTamb));
        if (compound) integrate(receiver_, mRecIn - mRecOut, eRecIn - eRecOut - 30.0 * (receiver_.T() - kTamb));

        // --- exhaust: to atmosphere, or into the condenser ------------------------------------
        double hOut;
        if (cfg_.condenser.enabled) {
            mOut = Orifice::massFlow(cfg_.condenser.pipeArea, 0.9, {exhaust_.p(), exhaust_.rho()},
                                     {cond_.pressure(), cond_.density()}, GasVolume::k);
            hOut = mOut >= 0 ? exhaust_.h() : cond_.enthalpy();
            cond_.step(dt, mOut, mOut * hOut, c.coolingWater);
            jetV = Orifice::jetVelocity(mOut, cfg_.condenser.pipeArea, exhaust_.rho(), exhaust_.p(), cond_.pressure(), GasVolume::k);
        } else {
            mOut = Orifice::massFlow(cfg_.exhaustPipeArea, 0.92, {exhaust_.p(), exhaust_.rho()}, atm, GasVolume::k);
            hOut = mOut >= 0 ? exhaust_.h() : GasVolume::cp * kTamb;
            jetV = Orifice::jetVelocity(mOut, cfg_.exhaustPipeArea, exhaust_.rho(), exhaust_.p(), kPatm, GasVolume::k);
        }
        // feedwater heater condenses some exhaust steam to warm the feed
        double mFwh = 0;
        if (cfg_.feedHeater.enabled && feed_ > 0 && feedTemp_ > 0) {
            const double tCold = cfg_.condenser.enabled ? cond_.hotwellTemp() : cfg_.boiler.feedTemperature;
            const double q = feed_ * kCpWater * std::max(0.0, feedTemp_ - tCold);
            mFwh = std::min(q / kHfgFeed, 0.5 * exhaust_.m / dt);
        }
        integrate(exhaust_, mEx - mOut - mFwh, eEx - mOut * hOut - mFwh * exhaust_.h() - 60.0 * (exhaust_.T() - kTamb));
    } else {
        // --- steam turbine: flow and torque from the slow-rate turbine model -------------
        regEff_ = turb_.opening();
        regFlow_ = turb_.flow();
        whistleFlow_ = std::max(0.0, Orifice::massFlow(cfg_.whistleArea * clampd(c.whistle, 0.0, 1.0), 0.75,
                                                       boilerEnd, atm, kZeuner));
        torque_ = turb_.torque(mech_.omega());
        drainFlow_ = 0.0;
        mOut = regFlow_;
        const double hOut = turb_.h2(mech_.omega());
        if (cfg_.condenser.enabled) {
            const double mB = ot_ ? otb_.bypassFlow() : 0.0;   // Benson start-up bypass
            cond_.step(dt, mOut + mB, mOut * hOut + mB * otb_.outletEnthalpy(), c.coolingWater);
            jetV = 0.0;
            exhaust_.setState(cond_.pressure(), 320.0, cfg_.exhaustVolume);
        } else {
            jetV = 250.0 * std::min(1.0, mOut / std::max(0.05, cfg_.turbine.designFlow));
            exhaust_.setState(kPatm * 1.02, 380.0, cfg_.exhaustVolume);
        }
    }

    // --- mechanics --------------------------------------------------------------------------
    mech_.step(dt, {torque_, alt_.engineTorque(), c.governorSet});
    indicatedP_ += (torque_ * mech_.omega() - indicatedP_) * std::min(1.0, dt / 0.5);

    // --- feed pump ----------------------------------------------------------------------------
    const bool pumpOn = c.injector || c.autoFeed;
    if (c.autoFeed) feedValveCmd_ = ot_ ? otFeedCmd_ : clampd(0.45 + 8.0 * (0.74 - boiler_.level()), 0.0, 1.0);
    else feedValveCmd_ = c.feedValve;
    feed_ = pumpOn ? cfg_.injectorFlow * feedValveCmd_ : 0.0;

    // --- slow loop ------------------------------------------------------------------------------
    accDt_ += dt;
    accSteam_ += (std::max(0.0, regFlow_) + whistleFlow_) * dt;
    accFeed_ += feed_ * dt;
    if (!cfg_.condenser.enabled) accExhaust_ += std::max(0.0, mOut) * dt;
    if (++slowCounter_ >= slowDecimation_) {
        slowStep(accDt_, c);
        slowCounter_ = 0;
        accDt_ = accSteam_ = accFeed_ = accExhaust_ = 0;
    }

    totalExhaust_ += std::max(0.0, cfg_.condenser.enabled ? 0.0 : mOut) * dt;
    totalWhistle_ += whistleFlow_ * dt;
    totalDrain_ += mD * dt;
    time_ += dt;

    // --- frame for the sound model -----------------------------------------------------------
    EngineFrame& f = frame_;
    f.exhaustFlow = mOut;
    f.exhaustJetVel = jetV;
    f.condensing = cfg_.condenser.enabled;
    {
        double drive = 0, fw = 0;
        for (auto& cy : cyl_) {
            for (const CylinderEnd* e : {&cy.head(), &cy.crank()}) {
                if (e->mExhaust <= 0) continue;
                const double u = e->exhaustJetVel / 300.0;
                const double d = std::sqrt(e->mExhaust / 0.5 * std::pow(u, 7.0));
                const double h = std::max(0.004, e->exhaustArea / cy.config().valve.portLength);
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
    f.safetyFlow = ot_ ? otb_.reliefFlow() : boiler_.safety().flow;
    f.safetyJetVel = (ot_ ? otb_.reliefFlow() > 1e-3 : boiler_.safety().lift > 0.01) ? 450.0 : 0.0;
    f.whistleFlow = whistleFlow_;
    f.whistleValve = c.whistle;
    f.whistleJetVel = Orifice::jetVelocity(whistleFlow_, cfg_.whistleArea * std::max(0.05f, c.whistle),
                                           rhoB, pB, kPatm, kZeuner);
    f.injectorSteam = feed_ * cfg_.injectorSteamRatio;
    f.boilerPressure = pB;
    f.boilerTemp = ot_ ? otb_.outletTemp() : bp.T;
    f.burnRate = firebox_.burnRate();
    f.airFlow = firebox_.airFlow();
    f.heatRelease = firebox_.heatRelease();
    f.crank = mech_.crankAngle();
    f.omega = mech_.omega();
    f.nCyl = static_cast<int>(cyl_.size());
    for (size_t i = 0; i < cyl_.size(); ++i) {
        f.cylForce[i] = cyl_[i].lastForce();
        f.cylCrank[i] = f.crank + cyl_[i].phase();
        f.valvePos[i] = cyl_[i].lastValvePos();
    }
    f.governorPhi = mech_.governorAngle();
    f.isTurbine = turbine_;
    f.turbFlow = turbine_ ? turb_.flow() : 0.0;
    f.turbValve = turbine_ ? turb_.opening() : 0.0;
    f.turbP0 = pB;
    f.turbP1 = turbine_ ? turb_.p1() : 0.0;
    f.bearingDistress = std::max(0.0, speedRatio_ - 0.9) + std::max(0.0, (bearingT_ - kTamb - 60.0) / 60.0);
    f.genFreq = alt_.frequency();
    f.genSpeedPu = alt_.speedPu();
    f.genVoltPu = alt_.voltagePu();
    f.genCurrentPu = alt_.currentPu();
    f.genPowerPu = alt_.powerW() / (cfg_.alternator.ratedKVA * 1e3);
    f.breakerEvents = elec_.events();
    f.motorStarting = elec_.motorStarting();
    f.motorRunning = c.motor && elec_.closed();
}

void Engine::slowStep(double dt, const ControlState& c) {
    // running gear: bearing temperature from the duty relative to what the
    // lubrication can carry (mean piston speed and rpm, whichever is worse).
    // Equilibrium rise ~ 50 K x r^3: warm at the limit, smoking at ~1.3x.
    if (turbine_) {
        const double p2 = cfg_.condenser.enabled ? cond_.pressure() : kPatm * 1.02;
        turb_.step(dt, boilerPressure(), steamTemperature(), c.regulator,
                   c.governor, c.governorSet, p2, mech_.omega(), overspeedTrip_ || tubeTrip_);
        speedRatio_ = 0.0;
    } else {
        const double rpm = std::abs(mech_.omega()) * 60.0 / kTwoPi;
        const double vp = 2.0 * cfg_.hp.stroke * rpm / 60.0;
        speedRatio_ = std::max(vp / cfg_.pistonSpeedLimit(), rpm / cfg_.rpmLimit());
        const double heat = 50.0 * speedRatio_ * speedRatio_ * speedRatio_;   // K at equilibrium
        bearingT_ += ((kTamb + 15.0 + heat) - bearingT_) * std::min(1.0, dt / 40.0);
        if (bearingT_ > kTamb + 105.0 && !bearingTrip_) {   // ~120 C: white metal starts to run
            bearingTrip_ = true;
            elec_.forceTrip(TripReason::HotBearing);
        }
    }

    // automatic fireman: PI on boiler pressure, target 0.4 bar below the safety valve
    if (c.autoFire && ot_) {
        // once-through: the firing holds the outlet temperature (fuel/water ratio)
        const OnceThroughConfig& oc = otb_.config();
        const double hT = IF97::props(otb_.pressure(), oc.designTemp).h;
        const double ff = (accFeed_ / dt) * std::max(0.0, hT - kCpWater * (feedTempBoiler_ - 273.15))
                        / (cfg_.firebox.lhv * 0.9 * cfg_.firebox.maxFiringRate);
        const double err = (oc.designTemp - otb_.outletTemp()) / 40.0;
        autoFireInteg_ = clampd(autoFireInteg_ + 0.05 * err * dt, -0.4, 0.4);
        firingCmd_ = clampd(ff + 0.4 * err + autoFireInteg_, 0.0, 1.0);
    } else if (c.autoFire) {
        const double err = (boiler_.safetySetAbs() - 0.4e5 - boiler_.pressure()) / 1e5;
        autoFireInteg_ = clampd(autoFireInteg_ + 0.06 * err * dt, -0.5, 0.8);
        firingCmd_ = clampd(0.3 + 1.5 * err + autoFireInteg_, 0.0, 1.0);
    } else {
        firingCmd_ = c.firing;
        autoFireInteg_ = 0.0;
    }
    // feed temperature: hotwell (condensing) or cold tank, raised by the feed heater
    const double tCold = cfg_.condenser.enabled ? cond_.hotwellTemp() : cfg_.boiler.feedTemperature;
    feedTemp_ = tCold;
    if (cfg_.feedHeater.enabled) {
        const double tSrc = SteamTables::tSat(std::max(2000.0, exhaust_.p()));
        if (tSrc > tCold) feedTemp_ = tCold + cfg_.feedHeater.effectiveness * (tSrc - tCold);
    }
    const double feedAvg = accFeed_ / dt;

    // furnace: draught from the blast pipe (exhaust to air) or fans; economizer on the feed
    if (tubeTrip_) firingCmd_ = 0.0;   // master fuel trip
    FireboxInputs fi{firingCmd_, c.damper, ot_ ? otb_.fluidTemp() : boiler_.temperature(), ot_ ? 0.0 : steamFlowS_};
    fi.exhaustFlow = cfg_.condenser.enabled ? -1.0 : accExhaust_ / dt;
    fi.feedFlow = feedAvg;
    fi.feedTemp = feedTemp_;
    fi.feedMaxTemp = ot_ ? 560.0 : boiler_.temperature() - 15.0;
    const double q = firebox_.step(dt, fi);
    feedTempBoiler_ = feedTemp_ + (feedAvg > 1e-4 ? firebox_.economizerPower() / (feedAvg * kCpWater) : 0.0);
    if (ot_) {
        otb_.step(dt, q, feedAvg, feedTempBoiler_, accSteam_ / dt);
        if (otb_.overheated() && !tubeTrip_) {
            tubeTrip_ = true;
            elec_.forceTrip(TripReason::TubeOverheat);
        }
        // feed pump: PI on the outlet pressure around the steam drawn, never below the Benson minimum
        if (c.autoFeed) {
            const OnceThroughConfig& oc = otb_.config();
            const double err = (oc.designPressure - otb_.pressure()) / 1e5;
            otFeedInteg_ = clampd(otFeedInteg_ + 0.004 * err * dt, -0.5 * oc.designFlow, 0.5 * oc.designFlow);
            const double want = steamFlowS_ + 0.02 * err + otFeedInteg_;
            otFeedCmd_ = clampd(std::max(want, otb_.minFeed()) / std::max(1e-3, cfg_.injectorFlow), 0.0, 1.0);
        }
    } else {
        boiler_.step(dt, q, accSteam_ / dt, feedAvg, feedTempBoiler_);
    }

    // electrical side
    ElectricalInputs ei;
    ei.demandKw = c.demandKw;
    ei.demandPf = c.demandPf;
    ei.lamps = c.lamps;
    ei.heater = c.heater;
    ei.motor = c.motor;
    ei.stationKw = firebox_.fanPower() / 1000.0;
    ei.closeCmd = c.breakerClose;
    ei.openCmd = c.breakerOpen;
    double g = 0, b = 0;
    elec_.update(dt, ei, alt_, g, b);
    alt_.step(dt, mech_.omega(), clampd(c.avrSet, 0.5, 1.2), elec_.closed(), g, b);
    elec_.protect(dt, alt_);

    // energy accounting (smoothed)
    const double a = std::min(1.0, dt / 2.0);
    fuelP_ += (firebox_.fuelPower() - fuelP_) * a;
    steamP_ += (q + firebox_.superheatPower() + firebox_.economizerPower() - steamP_) * a;
    fanS_ += (firebox_.fanPower() - fanS_) * a;
    steamFlowS_ += (accSteam_ / dt - whistleFlow_ - steamFlowS_) * a;
    elecS_ += (alt_.powerW() - elecS_) * a;
    totalSafety_ += (ot_ ? otb_.reliefFlow() : boiler_.safety().flow) * dt;
    totalBurnt_ += firebox_.burnRate() * dt;
    const double makeup = cfg_.condenser.enabled ? std::max(0.0, feedAvg - cond_.condensateRate()) : feedAvg;
    totalWater_ += makeup * dt;
}

void Engine::fillSnapshot(Snapshot& s) const {
    s.layout = cfg_.layout;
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
    s.isOnceThrough = ot_;
    s.tubeTrip = tubeTrip_;
    s.steamEnthalpy = ot_ ? otb_.outletEnthalpy() : boiler_.props().hg + 2050.0 * firebox_.superheatDelta();
    if (ot_) {
        s.pBoiler = otb_.pressure();
        s.tBoiler = otb_.fluidTemp();
        s.level = s.levelApparent = 0.5;
        s.lowWater = false;
        s.steamGen = feed_;
        s.safetySetAbs = 1.08 * otb_.config().designPressure;
        s.safetyFlow = otb_.reliefFlow();
        s.safetyOpen = otb_.reliefFlow() > 1e-3;
        s.otMetalT = otb_.metalTemp();
        s.otOutletT = otb_.outletTemp();
        s.otBypass = otb_.bypassFlow();
        s.otWet = otb_.wetOutlet();
        s.otMinFeed = otb_.minFeed();
    }

    s.gasTemp = firebox_.gasTemp();
    s.burnRate = firebox_.burnRate();
    s.heatRelease = firebox_.heatRelease();
    s.heatToWater = firebox_.heatToWater();
    s.bedMass = firebox_.bedMass();
    s.airExcess = firebox_.airExcess();
    s.stackTemp = firebox_.stackTemp();
    s.airFlow = firebox_.airFlow();
    s.firingActual = firingCmd_;
    s.superheat = firebox_.superheatDelta();
    s.steamTemp = steamTemperature();
    if (ot_) s.superheat = otb_.pressure() < IF97::kPc ? std::max(0.0, otb_.outletTemp() - SteamTables::tSat(otb_.pressure())) : 0.0;
    s.superheatPower = firebox_.superheatPower();
    s.boilerType = cfg_.boilerType;
    s.econPower = firebox_.economizerPower();
    s.fanPower = fanS_;
    s.combustionEff = firebox_.combustionEff();
    s.feedTempBoiler = feedTempBoiler_;

    s.pChest = chest_.p();
    s.tChest = chest_.T();
    s.pReceiver = cfg_.layout == Layout::TandemCompound ? receiver_.p() : 0.0;
    s.pExhaust = exhaust_.p();
    s.regulatorFlow = regFlow_;
    s.exhaustFlow = frame_.exhaustFlow;
    s.exhaustJetVel = frame_.exhaustJetVel;
    s.whistleFlow = whistleFlow_;
    s.drainFlow = drainFlow_;
    s.injectorFeed = feed_;
    s.feedTemp = feedTemp_;
    s.feedValveActual = feedValveCmd_;
    s.cutoff = timing_[0].cutoff;
    s.cutoffLP = cyl_.size() > 1 ? timing_[1].cutoff : timing_[0].cutoff;
    s.effectiveRegulator = regEff_;
    double cond = 0;
    for (auto& c : cyl_) cond += c.condensing();
    s.cylCondensation = cond;

    s.condensing = cfg_.condenser.enabled;
    s.pCondenser = cfg_.condenser.enabled ? cond_.pressure() : kPatm;
    s.coolingOutT = cond_.coolingOutTemp();
    s.hotwellT = cond_.hotwellTemp();
    s.condensate = cond_.condensateRate();
    s.heatRejected = cond_.heatRejected();

    s.crank = mech_.crankAngle();
    s.omega = mech_.omega();
    s.rpm = mech_.omega() * 60.0 / kTwoPi;
    s.governorPhi = mech_.governorAngle();
    s.governorThrottle = turbine_ ? turb_.valve() : mech_.governorThrottle();
    s.governorMidRpm = (turbine_ ? turb_.midSpeed(lastControls_.governorSet) : mech_.governorMidSpeed(lastControls_.governorSet))
                     * 60.0 / kTwoPi;
    s.isTurbine = turbine_;
    if (turbine_) {
        s.pChest = turb_.p1();
        s.tChest = turb_.T1();
        const double w = mech_.omega();
        s.turbFlow = turb_.flow();
        s.turbP1 = turb_.p1();
        s.turbT1 = turb_.T1();
        s.turbP2 = turb_.p2();
        s.turbEta = turb_.efficiency(w);
        s.turbDhs = turb_.dhIsentropic();
        s.turbX2 = turb_.exitQuality();
        s.turbH0 = turb_.h0();
        s.turbS0 = turb_.s0();
        s.turbS1 = turb_.s1();
        s.turbH2s = turb_.h2s();
        s.turbH2 = turb_.h2(w);
        // entropy of the actual exhaust state
        const SatProps e = SteamTables::sat(std::max(SteamTables::kPmin, s.turbP2));
        if (s.turbH2 <= e.hg) {
            const double x = clampd((s.turbH2 - e.hf) / (e.hg - e.hf), 0.0, 1.0);
            s.turbS2 = e.sf + x * (e.sg - e.sf);
        } else {
            s.turbS2 = IF97::props(s.turbP2, IF97::T_ph(s.turbP2, s.turbH2)).s;
        }
    }
    s.overspeedTrip = overspeedTrip_;
    s.pistonSpeed = 2.0 * cfg_.hp.stroke * s.rpm / 60.0;
    s.pistonSpeedLimit = cfg_.pistonSpeedLimit();
    s.rpmLimit = cfg_.rpmLimit();
    s.speedRatio = speedRatio_;
    s.bearingTemp = bearingT_;
    s.bearingTrip = bearingTrip_;
    s.ratedRpm = cfg_.ratedEngineRpm();

    s.genFreq = alt_.frequency();
    s.genVoltage = alt_.voltageLine();
    s.genVoltPu = alt_.voltagePu();
    s.genCurrent = alt_.currentA();
    s.genCurrentPu = alt_.currentPu();
    s.genPower = alt_.powerW();
    s.genReactive = alt_.reactiveVar();
    s.genPf = alt_.powerFactor();
    s.genLoss = alt_.lossesW();
    s.genField = alt_.fieldPu();
    s.genAngle = alt_.generatorAngle();
    s.breakerClosed = elec_.closed();
    s.tripReason = static_cast<int>(elec_.lastTrip());
    std::strncpy(s.breakerMsg, elec_.message().c_str(), sizeof(s.breakerMsg) - 1);
    s.breakerMsg[sizeof(s.breakerMsg) - 1] = 0;
    s.motorStarting = elec_.motorStarting();
    s.ufTimer = elec_.ufTimer();
    s.ocTimer = elec_.ocTimer();

    s.fuelPower = fuelP_;
    s.steamPower = steamP_;
    s.indicatedPower = indicatedP_;
    s.frictionPower = mech_.frictionPower();
    s.shaftPower = indicatedP_ - mech_.frictionPower();
    const double pe = (elecS_ - fanS_) / 1000.0; // kW net of the station (fan) load
    s.steamRate = pe > 1.0 ? steamFlowS_ * 3600.0 / pe : 0.0;
    // Coal per kWh from the steam actually used (heat it carries / boiler efficiency),
    // so energy going into or out of the boiler's large heat store does not distort it.
    const SatProps& sp = boiler_.props();
    const double hSteam = ot_ ? otb_.outletEnthalpy() : sp.hg + 2050.0 * firebox_.superheatDelta();
    const double steamHeat = steamFlowS_ * (hSteam - kCpWater * (feedTemp_ - 273.15));
    const double boilerEff = fuelP_ > 1.0 ? clampd(steamP_ / fuelP_, 0.3, 0.9) : 0.7;
    const double coalSteady = steamHeat / (boilerEff * cfg_.firebox.lhv); // kg/s
    s.coalRate = pe > 1.0 ? coalSteady * 3600.0 / pe : 0.0;
    s.coalRateNow = pe > 1.0 ? (fuelP_ / cfg_.firebox.lhv) * 3600.0 / pe : 0.0;
    s.overallEff = coalSteady > 1e-6 ? (elecS_ - fanS_) / (coalSteady * cfg_.firebox.lhv) : 0.0;
    s.netPower = elecS_ - fanS_;
    s.boilerEff = boilerEff;
    s.energyKWh = elec_.energyKWh();
    s.coalTotal = totalBurnt_;
    s.waterTotal = totalWater_;

    s.totalExhaust = totalExhaust_;
    s.totalSafety = totalSafety_;
    s.totalWhistle = totalWhistle_;
    s.totalDrain = totalDrain_;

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
        cs.condensing = c.condensing();
    }
    s.controls = lastControls_;
}

void Engine::fillTelemetry(TelemetrySample& t) const {
    t.t = static_cast<float>(time_);
    t.crank = static_cast<float>(crankAngle());
    t.pBoiler = static_cast<float>(boilerPressure());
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

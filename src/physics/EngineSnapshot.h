#pragma once
// Plain-data views of the plant state, passed from the audio thread to the
// UI (Snapshot, latest value) and to the sound model (EngineFrame, per step).

#include "core/Controls.h"
#include "physics/EngineConfig.h"

namespace steam {

constexpr int kMaxCylinders = 2;

// Per physics step - everything the sound model listens to.
struct EngineFrame {
    double bearingDistress = 0; // 0 = healthy; >0 knocking bearings (louder rod knock)
    bool   isTurbine = false;
    double turbFlow = 0, turbValve = 0, turbP0 = 0, turbP1 = 0;
    double exhaustFlow = 0;     // kg/s leaving to atmosphere (or into the condenser)
    double exhaustJetVel = 0;   // m/s
    bool   condensing = false;
    double portNoise = 0;       // Lighthill drive of the exhaust-port release jets
    double portJetFreq = 3000;  // Hz
    double drainFlow[kMaxCylinders] = {0, 0};
    double drainJetVel = 0;
    double safetyFlow = 0, safetyJetVel = 0;
    double whistleFlow = 0, whistleJetVel = 0, whistleValve = 0;
    double injectorSteam = 0;
    double boilerPressure = 0, boilerTemp = 0;
    double burnRate = 0, airFlow = 0, heatRelease = 0;
    double crank = 0, omega = 0;
    int nCyl = 0;
    double cylForce[kMaxCylinders] = {0, 0};
    double cylCrank[kMaxCylinders] = {0, 0};
    double valvePos[kMaxCylinders] = {0, 0};
    double governorPhi = 0;
    // alternator
    double genFreq = 0, genSpeedPu = 0, genVoltPu = 0, genCurrentPu = 0, genPowerPu = 0;
    int breakerEvents = 0;
    bool motorStarting = false, motorRunning = false;
};

struct CylinderSnap {
    double pHead = 0, pCrank = 0, vHead = 0, vCrank = 0;
    double piston = 0, valve = 0, force = 0, wallT = 0;
    double admHead = 0, exhHead = 0, admCrank = 0, exhCrank = 0;
    double tHead = 0, tCrank = 0;
    double condensing = 0;  // kg/s on the walls
};

struct Snapshot {
    Layout layout = Layout::Single;
    double time = 0;
    // boiler
    double pBoiler = 0, tBoiler = 0, level = 0, levelApparent = 0, waterMass = 0, steamMass = 0;
    double steamGen = 0, safetyLift = 0, safetyFlow = 0, safetySetAbs = 0, crownLevel = 0;
    bool safetyOpen = false, lowWater = false;
    // fire
    double gasTemp = 0, burnRate = 0, heatRelease = 0, heatToWater = 0, bedMass = 0, airExcess = 1, stackTemp = 0, airFlow = 0;
    double firingActual = 0;
    double superheat = 0, steamTemp = 0, superheatPower = 0;
    BoilerType boilerType = BoilerType::Lancashire;
    double econPower = 0, fanPower = 0, combustionEff = 0, feedTempBoiler = 0, netPower = 0;
    // steam path
    double pChest = 0, tChest = 0, pReceiver = 0, pExhaust = 0, regulatorFlow = 0, exhaustFlow = 0, exhaustJetVel = 0;
    double whistleFlow = 0, drainFlow = 0, injectorFeed = 0, feedTemp = 0, feedValveActual = 0;
    double cutoff = 0, cutoffLP = 0, effectiveRegulator = 0, cylCondensation = 0;
    // condenser
    bool condensing = false;
    double pCondenser = 0, coolingOutT = 0, hotwellT = 0, condensate = 0, heatRejected = 0;
    // motion
    double crank = 0, omega = 0, rpm = 0;
    double governorPhi = 0, governorThrottle = 0, governorMidRpm = 0;
    bool overspeedTrip = false;
    double ratedRpm = 0;          // engine rpm for rated frequency
    double pistonSpeed = 0;       // m/s, mean (2 L N)
    double pistonSpeedLimit = 0;  // m/s, for the lubrication fitted
    double rpmLimit = 0;
    double speedRatio = 0;        // duty / limit (1 = at the limit)
    double bearingTemp = 0;       // K
    bool bearingTrip = false;
    // once-through boiler
    bool isOnceThrough = false, tubeTrip = false, otWet = false;
    double otMetalT = 0, otOutletT = 0, otBypass = 0, otMinFeed = 0;
    double steamEnthalpy = 0;     // J/kg, steam leaving the boiler (incl. superheat)
    // steam turbine
    bool isTurbine = false;
    double turbFlow = 0, turbP1 = 0, turbT1 = 0, turbP2 = 0, turbEta = 0, turbDhs = 0, turbX2 = 1;
    double turbH0 = 0, turbS0 = 0, turbS1 = 0, turbH2s = 0, turbH2 = 0, turbS2 = 0;
    // alternator & switchboard
    double genFreq = 0, genVoltage = 0, genVoltPu = 0, genCurrent = 0, genCurrentPu = 0;
    double genPower = 0, genReactive = 0, genPf = 1, genLoss = 0, genField = 0, genAngle = 0;
    bool breakerClosed = false;
    int tripReason = 0;
    char breakerMsg[64] = {};
    bool motorStarting = false;
    double ufTimer = 0, ocTimer = 0;
    // energy accounting (smoothed powers, W)
    double fuelPower = 0, steamPower = 0, indicatedPower = 0, shaftPower = 0, frictionPower = 0;
    double steamRate = 0, coalRate = 0, overallEff = 0;   // kg/kWh, kg/kWh (steady-state), fraction
    double coalRateNow = 0, boilerEff = 0;               // kg/kWh at the current firing, fraction
    double energyKWh = 0, coalTotal = 0, waterTotal = 0;
    // totals for visual particle spawning (monotonic counters, kg)
    double totalExhaust = 0, totalSafety = 0, totalWhistle = 0, totalDrain = 0;
    int nCyl = 0;
    CylinderSnap cyl[kMaxCylinders];
    ControlState controls;
    float audioRms = 0;
};

// High-rate telemetry for plots (p-V diagram, time histories).
struct TelemetrySample {
    float t = 0, crank = 0;
    float pBoiler = 0, pChest = 0, pExhaust = 0, mExhaust = 0;
    float p[2 * kMaxCylinders] = {};
    float v[2 * kMaxCylinders] = {};
};

} // namespace steam

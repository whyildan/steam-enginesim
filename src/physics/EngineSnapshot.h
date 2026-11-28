#pragma once
// Plain-data views of the engine state, passed from the audio thread to the
// UI (Snapshot, latest value) and to the sound model (EngineFrame, per step).

#include "core/Controls.h"
#include "physics/EngineConfig.h"

namespace steam {

constexpr int kMaxCylinders = 2;

// Per physics step - everything the sound model listens to.
struct EngineFrame {
    EngineType type = EngineType::Locomotive;
    double exhaustFlow = 0;     // kg/s leaving blast nozzle / exhaust pipe
    double exhaustJetVel = 0;   // m/s
    double portNoise = 0;       // Lighthill drive of the exhaust-port release jets, sqrt(m U^7) normalised
    double portJetFreq = 3000;  // Hz, Strouhal peak of the port jets
    double drainFlow[kMaxCylinders] = {0, 0};
    double drainJetVel = 0;
    double safetyFlow = 0, safetyJetVel = 0;
    double whistleFlow = 0, whistleJetVel = 0, whistleValve = 0;
    double blowerFlow = 0;
    double injectorSteam = 0;
    double boilerPressure = 0, boilerTemp = 0;
    double burnRate = 0, airFlow = 0, heatRelease = 0;
    double crank = 0, omega = 0, speed = 0, distance = 0, slipVel = 0;
    int nCyl = 0;
    double cylForce[kMaxCylinders] = {0, 0};
    double cylCrank[kMaxCylinders] = {0, 0};
    double valvePos[kMaxCylinders] = {0, 0};
    double governorPhi = 0;
};

struct CylinderSnap {
    double pHead = 0, pCrank = 0, vHead = 0, vCrank = 0;
    double piston = 0, valve = 0, force = 0, wallT = 0;
    double admHead = 0, exhHead = 0, admCrank = 0, exhCrank = 0;  // port areas m^2
    double tHead = 0, tCrank = 0;
};

struct Snapshot {
    EngineType type = EngineType::Locomotive;
    double time = 0;
    // boiler
    double pBoiler = 0, tBoiler = 0, level = 0, levelApparent = 0, waterMass = 0, steamMass = 0;
    double steamGen = 0, safetyLift = 0, safetyFlow = 0, safetySetAbs = 0, crownLevel = 0;
    bool safetyOpen = false, lowWater = false;
    // fire
    double gasTemp = 0, burnRate = 0, heatRelease = 0, heatToWater = 0, bedMass = 0, airExcess = 1, stackTemp = 0, airFlow = 0;
    // steam path
    double pChest = 0, tChest = 0, pExhaust = 0, regulatorFlow = 0, exhaustFlow = 0, exhaustJetVel = 0;
    double whistleFlow = 0, blowerFlow = 0, drainFlow = 0, injectorFeed = 0;
    double cutoff = 0, effectiveRegulator = 0;
    // motion
    double crank = 0, omega = 0, rpm = 0, speed = 0, distance = 0, slipVel = 0, tractive = 0;
    double indicatedPower = 0, governorPhi = 0, governorThrottle = 0, loadTorque = 0;
    // totals for visual particle spawning (monotonic counters, kg)
    double totalExhaust = 0, totalSafety = 0, totalWhistle = 0, totalDrain = 0, totalEvaporated = 0, totalBurnt = 0;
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

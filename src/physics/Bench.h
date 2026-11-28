#pragma once
// Headless test bench: runs a plant configuration to steady state with an
// automatic fireman and feed regulator, the governor in charge and the
// breaker closed on a fixed electrical demand, then reports the economics.

#include "physics/EngineConfig.h"
#include "physics/EngineSnapshot.h"

#include <string>

namespace steam {

struct BenchResult {
    double demandKw = 0;
    double kWe = 0;          // electrical output (average over the window)
    double freq = 0;         // Hz (average)
    double freqMin = 0;      // Hz (lowest in the window)
    double steamRate = 0;    // kg steam per kWh electric
    double coalRate = 0;     // kg coal per kWh electric (steady-state furnace)
    double overallEff = 0;   // electric / coal heat
    double indicatedKw = 0;
    double pBoilerBarG = 0;
    double firing = 0;       // automatic fireman output at the end (1 = flat out)
    double superheatK = 0;
    double steamTempC = 0;   // steam leaving the boiler / superheater
    double pCondBar = 0;     // abs
    double feedTempC = 0;
    bool tripped = false;
    bool boilerLimited = false; // steam demand beyond the furnace's steady capacity
    bool sustainable = false;
    const char* limit = "";     // what stopped a higher rating: "boiler", "engine/governor" or "protection"
};

struct BenchOptions {
    double demandKw = 80.0;
    double seconds = 150.0;
    double window = 30.0;          // averaging window at the end
    double dt = 1.0 / 48000.0;
};

// What is holding the plant back right now, judged from a live snapshot.
struct Bottleneck {
    const char* what;   // short label
    const char* hint;   // what to change
    bool limiting;      // false = running with reserve
};
Bottleneck liveBottleneck(const Snapshot& s);

BenchResult runBench(const EngineConfig& cfg, const BenchOptions& opt);
// Highest demand the plant can carry continuously (boiler holds pressure, f >= 48.5 Hz, no trip).
BenchResult findMaxContinuous(const EngineConfig& cfg, double seconds = 160.0, int iterations = 6);

} // namespace steam

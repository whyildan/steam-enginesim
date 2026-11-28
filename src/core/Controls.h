#pragma once
// Operator controls. ControlState is a plain value; ControlChannel passes it
// lock-free from the UI thread (single producer) to the audio thread
// (single consumer) through a triple buffer.

#include "core/Concurrency.h"

namespace steam {

struct ControlState {
    // engine
    float regulator  = 0.0f;  // 0..1 stop valve
    float cutoff     = 0.6f;  // 0..1 valve travel -> cut-off (HP / simple cylinders)
    float cutoffLP   = 0.6f;  // 0..1 LP cut-off (compound)
    float governorSet= 0.5f;  // 0..1 governor speed trim
    float whistle    = 0.0f;  // 0..1 whistle valve
    // fire & water
    float firing     = 0.6f;  // 0..1 firing rate
    float damper     = 0.6f;  // 0..1 flue damper
    float feedValve  = 0.5f;  // 0..1 feed pump water valve
    float coolingWater = 1.0f;// 0..1 condenser circulating water
    // electrical
    float avrSet     = 1.0f;  // pu voltage setpoint
    float demandKw   = 0.0f;  // adjustable load bank
    float demandPf   = 0.9f;  // its power factor
    bool  lamps      = false;
    bool  heater     = false;
    bool  motor      = false;
    int   breakerClose = 0;   // monotonic command counters
    int   breakerOpen  = 0;
    int   resetTrips   = 0;
    // switches
    bool  injector   = false; // feed pump on
    bool  drainCocks = true;
    bool  governor   = true;
    bool  autoFire   = false; // automatic fireman: holds boiler pressure
    bool  autoFeed   = false; // automatic feed: holds water level
};

class ControlChannel {
public:
    void store(const ControlState& c) { tb_.back() = c; tb_.publish(); }
    ControlState load() { if (tb_.update()) current_ = tb_.front(); return current_; }
private:
    TripleBuffer<ControlState> tb_;
    ControlState current_;
};

} // namespace steam

#pragma once
// Complete steam power plant:
//   furnace (+ superheater) -> boiler -> stop valve (x governor) -> steam chest
//   -> cylinders (single / twin / tandem compound via receiver) -> exhaust
//   -> atmosphere or condenser; feedwater pump (+ feed heater) -> boiler;
//   crank -> flywheel -> belt -> alternator -> switchboard -> loads.
// Fast states (steam volumes, cylinders, mechanics) run at the physics rate;
// slow states (furnace, boiler, alternator, protection) every ~1 ms.

#include "core/Controls.h"
#include "physics/Alternator.h"
#include "physics/Boiler.h"
#include "physics/Condenser.h"
#include "physics/Cylinder.h"
#include "physics/ElectricalSystem.h"
#include "physics/EngineConfig.h"
#include "physics/EngineSnapshot.h"
#include "physics/Firebox.h"
#include "physics/Mechanics.h"
#include "physics/OnceThroughBoiler.h"
#include "physics/Turbine.h"

#include <vector>

namespace steam {

class Engine {
public:
    explicit Engine(const EngineConfig& cfg);
    void reset();
    void step(double dt, const ControlState& controls);

    const EngineConfig& config() const { return cfg_; }
    const EngineFrame& frame() const { return frame_; }
    const Boiler& boiler() const { return boiler_; }
    const OnceThroughBoiler& onceThrough() const { return otb_; }
    bool isOnceThrough() const { return ot_; }
    const Firebox& firebox() const { return firebox_; }
    const Alternator& alternator() const { return alt_; }
    const ElectricalSystem& electrical() const { return elec_; }
    const Condenser& condenser() const { return cond_; }
    const Mechanics& mechanics() const { return mech_; }
    const Turbine& turbine() const { return turb_; }
    bool isTurbine() const { return turbine_; }
    const std::vector<Cylinder>& cylinders() const { return cyl_; }
    const GasVolume& chest() const { return chest_; }
    const GasVolume& exhaust() const { return exhaust_; }
    double time() const { return time_; }
    double crankAngle() const { return mech_.crankAngle(); }
    double omega() const { return mech_.omega(); }

    void fillSnapshot(Snapshot& s) const;
    void fillTelemetry(TelemetrySample& t) const;

    // smoothed energy flows [W] and rates
    double electricPower() const { return alt_.powerW(); }
    double fuelPower() const { return fuelP_; }
    double steamToEngine() const { return steamFlowS_; }   // kg/s, smoothed

    Boiler& boilerMutable() { return boiler_; }

private:
    void slowStep(double dt, const ControlState& c);
    static MechanicsConfig governedMech(const EngineConfig& cfg);
    static OnceThroughConfig sizeOnceThrough(const EngineConfig& cfg);
    double boilerPressure() const { return ot_ ? otb_.pressure() : boiler_.pressure(); }
    double steamTemperature() const { return ot_ ? otb_.outletTemp() : boiler_.temperature() + firebox_.superheatDelta(); }

    EngineConfig cfg_;
    Firebox firebox_;
    Boiler boiler_;
    std::vector<Cylinder> cyl_;
    GasVolume chest_, receiver_, exhaust_;
    Condenser cond_;
    Mechanics mech_;
    Turbine turb_;
    bool turbine_ = false;
    OnceThroughBoiler otb_;
    bool ot_ = false;
    bool tubeTrip_ = false;
    double otFeedCmd_ = 0, otFeedInteg_ = 0;
    Alternator alt_;
    ElectricalSystem elec_;
    EngineFrame frame_;
    ControlState lastControls_;
    ValveTiming timing_[kMaxCylinders]{};

    double time_ = 0;
    int slowCounter_ = 0, slowDecimation_ = 96;
    double accDt_ = 0, accSteam_ = 0, accFeed_ = 0, accFeedEnergy_ = 0, accExhaust_ = 0;
    double feedTempBoiler_ = 288.15;
    double regFlow_ = 0, regEff_ = 0, whistleFlow_ = 0, drainFlow_ = 0, feed_ = 0, feedTemp_ = 288.15;
    double firingCmd_ = 0, feedValveCmd_ = 0, autoFireInteg_ = 0;
    double torque_ = 0, indicatedP_ = 0, fuelP_ = 0, steamP_ = 0, steamFlowS_ = 0, elecS_ = 0, fanS_ = 0;
    double totalExhaust_ = 0, totalSafety_ = 0, totalWhistle_ = 0, totalDrain_ = 0, totalBurnt_ = 0, totalWater_ = 0;
    bool overspeedTrip_ = false;
    // bearings / running gear
    double bearingT_ = 0, speedRatio_ = 0;
    bool bearingTrip_ = false;
    int lastReset_ = 0, lastResetOt_ = 0;
    bool firstStep_ = true;
};

} // namespace steam

#pragma once
// Complete engine: firebox -> boiler -> regulator -> steam chest -> cylinders
// -> exhaust (blast pipe) -> atmosphere, plus the mechanical drive.
// Fast states (chest, cylinders, exhaust, mechanics) are integrated at the
// physics rate (audio rate x substeps); slow states (boiler, firebox) are
// advanced every `slowDecimation` steps with the accumulated steam draw.

#include "core/Controls.h"
#include "physics/Boiler.h"
#include "physics/Cylinder.h"
#include "physics/Drivetrain.h"
#include "physics/EngineConfig.h"
#include "physics/EngineSnapshot.h"
#include "physics/Firebox.h"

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
    const Firebox& firebox() const { return firebox_; }
    const std::vector<Cylinder>& cylinders() const { return cyl_; }
    const GasVolume& chest() const { return chest_; }
    const GasVolume& exhaust() const { return exhaust_; }
    double time() const { return time_; }
    double crankAngle() const;
    double omega() const;

    void fillSnapshot(Snapshot& s) const;
    void fillTelemetry(TelemetrySample& t) const;

    // Test hooks
    Boiler& boilerMutable() { return boiler_; }

private:
    EngineConfig cfg_;
    Firebox firebox_;
    Boiler boiler_;
    std::vector<Cylinder> cyl_;
    GasVolume chest_, exhaust_;
    LocomotiveDrive loco_;
    StationaryDrive mill_;
    EngineFrame frame_;
    ControlState lastControls_;
    ValveTiming timing_{};

    double time_ = 0;
    int slowCounter_ = 0;
    int slowDecimation_ = 96;
    double accDt_ = 0, accSteam_ = 0, accFeed_ = 0;
    double exhaustSmoothed_ = 0;
    double regFlow_ = 0, regEff_ = 0, whistleFlow_ = 0, blowerFlow_ = 0, drainFlow_ = 0, feed_ = 0;
    double power_ = 0, torque_ = 0;
    double totalExhaust_ = 0, totalSafety_ = 0, totalWhistle_ = 0, totalDrain_ = 0, totalEvap_ = 0, totalBurnt_ = 0;
};

} // namespace steam

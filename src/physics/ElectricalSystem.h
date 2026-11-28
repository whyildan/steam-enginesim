#pragma once
// Switchboard: main breaker, load bank, protection relays and metering.
//
// Loads are constant-impedance (power scales with V^2) defined at rated
// voltage: an adjustable demand (kW + power factor) and switchable consumers
// (lamps, heater, an induction motor whose starting current is several times
// its running current - the classic frequency/voltage dip on small islanded
// sets). Protection: under/over-frequency, over-current, under-voltage, each
// with a definite time delay; closing requires voltage and frequency in range.

#include <string>

namespace steam {

class Alternator;

struct LoadConfig {
    double maxDemandKw   = 250.0;
    double lampsKw       = 30.0;
    double heaterKw      = 40.0;
    double motorKw       = 37.0;   // running input power
    double motorPf       = 0.82;
    double motorInrush   = 5.0;    // starting current / running current
    double motorStartPf  = 0.35;
    double motorStartTime= 2.5;    // s
};

struct ProtectionConfig {
    double underHz       = 47.5;
    double overHz        = 52.5;
    double freqDelay     = 2.0;   // s
    double overCurrentPu = 1.2;
    double ocDelay       = 5.0;   // s
    double underVoltPu   = 0.8;
    double uvDelay       = 3.0;   // s
    double overspeedPu   = 1.15;  // engine emergency stop (handled by Engine)
};

enum class TripReason { None, UnderFrequency, OverFrequency, OverCurrent, UnderVoltage, Overspeed, Manual, HotBearing, TubeOverheat };
const char* tripReasonText(TripReason r);

struct ElectricalInputs {
    double demandKw = 0.0;
    double demandPf = 0.9;
    double stationKw = 0.0;          // station service (draught fans, motors)
    bool lamps = false, heater = false, motor = false;
    int closeCmd = 0, openCmd = 0;   // monotonic counters (edge = command)
};

class ElectricalSystem {
public:
    ElectricalSystem(const LoadConfig& load, const ProtectionConfig& prot, double ratedKVA);
    void reset();
    // Handles commands, motor starting and returns the load admittance (pu at rated V, f).
    void update(double dt, const ElectricalInputs& in, const Alternator& alt, double& gPu, double& bPu);
    // Protection + metering after the alternator has been solved.
    void protect(double dt, const Alternator& alt);
    void forceTrip(TripReason r);

    bool closed() const { return closed_; }
    TripReason lastTrip() const { return trip_; }
    const std::string& message() const { return msg_; }
    bool motorStarting() const { return motorTimer_ > 0.0; }
    double energyKWh() const { return kwh_; }
    int events() const { return events_; }   // increments on every breaker operation (sound)
    double ufTimer() const { return ufT_; }
    double ocTimer() const { return ocT_; }
    const LoadConfig& loadConfig() const { return load_; }
    const ProtectionConfig& protection() const { return prot_; }

private:
    LoadConfig load_;
    ProtectionConfig prot_;
    double ratedKVA_;
    bool closed_ = false;
    TripReason trip_ = TripReason::None;
    std::string msg_;
    int lastClose_ = 0, lastOpen_ = 0;
    bool firstUpdate_ = true;
    bool motorWasOn_ = false;
    double motorTimer_ = 0.0;
    double ufT_ = 0, ofT_ = 0, ocT_ = 0, uvT_ = 0;
    double kwh_ = 0.0;
    int events_ = 0;
};

} // namespace steam

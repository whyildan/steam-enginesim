#include "physics/ElectricalSystem.h"

#include "physics/Alternator.h"

#include <algorithm>
#include <cmath>

namespace steam {

const char* tripReasonText(TripReason r) {
    switch (r) {
        case TripReason::None: return "";
        case TripReason::UnderFrequency: return "under-frequency";
        case TripReason::OverFrequency: return "over-frequency";
        case TripReason::OverCurrent: return "over-current";
        case TripReason::UnderVoltage: return "under-voltage";
        case TripReason::Overspeed: return "engine overspeed";
        case TripReason::HotBearing: return "hot bearing (engine stopped)";
        case TripReason::TubeOverheat: return "tube overheat (fuel tripped)";
        case TripReason::Manual: return "opened by operator";
    }
    return "";
}

ElectricalSystem::ElectricalSystem(const LoadConfig& load, const ProtectionConfig& prot, double ratedKVA)
    : load_(load), prot_(prot), ratedKVA_(ratedKVA) { reset(); }

void ElectricalSystem::reset() {
    closed_ = false;
    trip_ = TripReason::None;
    msg_ = "breaker open";
    firstUpdate_ = true;
    motorWasOn_ = false;
    motorTimer_ = 0.0;
    ufT_ = ofT_ = ocT_ = uvT_ = 0.0;
    kwh_ = 0.0;
    events_ = 0;
}

void ElectricalSystem::forceTrip(TripReason r) {
    if (closed_) ++events_;
    closed_ = false;
    trip_ = r;
    msg_ = std::string("TRIPPED: ") + tripReasonText(r);
}

void ElectricalSystem::update(double dt, const ElectricalInputs& in, const Alternator& alt, double& gPu, double& bPu) {
    if (firstUpdate_) { lastClose_ = in.closeCmd; lastOpen_ = in.openCmd; firstUpdate_ = false; }
    // --- breaker commands ------------------------------------------------------
    if (in.openCmd != lastOpen_) {
        lastOpen_ = in.openCmd;
        if (closed_) { closed_ = false; trip_ = TripReason::Manual; msg_ = "breaker opened"; ++events_; }
    }
    if (in.closeCmd != lastClose_) {
        lastClose_ = in.closeCmd;
        const double v = alt.voltagePu(), f = alt.frequency();
        if (closed_) {
            // already closed
        } else if (v < 0.85 || f < prot_.underHz || f > prot_.overHz) {
            msg_ = "cannot close: voltage/frequency out of range";
        } else {
            closed_ = true;
            trip_ = TripReason::None;
            msg_ = "breaker closed";
            ufT_ = ofT_ = ocT_ = uvT_ = 0.0;
            ++events_;
        }
    }

    // --- motor starting ----------------------------------------------------------
    const bool motorOn = in.motor && closed_;
    if (motorOn && !motorWasOn_) motorTimer_ = load_.motorStartTime;
    if (!motorOn) motorTimer_ = 0.0;
    motorWasOn_ = motorOn;
    if (motorTimer_ > 0.0) motorTimer_ = std::max(0.0, motorTimer_ - dt);

    // --- load admittance (pu on the alternator rating) ----------------------------
    gPu = bPu = 0.0;
    if (!closed_) return;
    auto add = [&](double kw, double pf) {
        const double g = kw / ratedKVA_;
        gPu += g;
        bPu += g * std::tan(std::acos(std::clamp(pf, 0.05, 1.0)));
    };
    add(std::clamp(in.demandKw, 0.0, load_.maxDemandKw), in.demandPf);
    if (in.stationKw > 0.0) add(in.stationKw, 0.85);
    if (in.lamps) add(load_.lampsKw, 1.0);
    if (in.heater) add(load_.heaterKw, 1.0);
    if (motorOn) {
        if (motorTimer_ > 0.0) {
            // starting: |Y| = inrush * |Y_run| at a poor power factor, easing off as it runs up
            const double yRun = load_.motorKw / ratedKVA_ / load_.motorPf;
            const double frac = motorTimer_ / load_.motorStartTime;
            const double y = yRun * (1.0 + (load_.motorInrush - 1.0) * frac);
            const double pf = load_.motorPf + (load_.motorStartPf - load_.motorPf) * frac;
            gPu += y * pf;
            bPu += y * std::sqrt(1.0 - pf * pf);
        } else {
            add(load_.motorKw, load_.motorPf);
        }
    }
}

void ElectricalSystem::protect(double dt, const Alternator& alt) {
    if (!closed_) { ufT_ = ofT_ = ocT_ = uvT_ = 0.0; return; }
    const double f = alt.frequency();
    ufT_ = f < prot_.underHz ? ufT_ + dt : 0.0;
    ofT_ = f > prot_.overHz ? ofT_ + dt : 0.0;
    ocT_ = alt.currentPu() > prot_.overCurrentPu ? ocT_ + dt : std::max(0.0, ocT_ - dt);
    uvT_ = alt.voltagePu() < prot_.underVoltPu ? uvT_ + dt : 0.0;
    if (ufT_ > prot_.freqDelay) forceTrip(TripReason::UnderFrequency);
    else if (ofT_ > prot_.freqDelay) forceTrip(TripReason::OverFrequency);
    else if (ocT_ > prot_.ocDelay) forceTrip(TripReason::OverCurrent);
    else if (uvT_ > prot_.uvDelay) forceTrip(TripReason::UnderVoltage);
    kwh_ += std::max(0.0, alt.powerW()) * dt / 3.6e6;
}

} // namespace steam

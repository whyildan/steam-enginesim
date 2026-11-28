#pragma once
// Lumped two-phase boiler ("drum") model after Astrom & Bell (2000),
// "Drum-boiler dynamics", Automatica 36:363-378.
//
// Global balances over the fixed total volume V (water + steam + metal):
//     dM/dt = m_feed - m_steam_out
//     dU/dt = Q + m_feed h_feed - m_steam_out h_g(p)
// with   M = rho_f V_w + rho_g V_s,  V = V_w + V_s,
//        U = rho_f u_f V_w + rho_g u_g V_s + m_metal c_metal T_sat(p)
// The algebraic part is solved every step for (p, V_w) given (M, U).
// Swell/shrink: steam bubbles below the surface occupy a volume proportional
// to the steam generation rate (incl. flashing when pressure falls), so the
// apparent level rises when the regulator is snapped open - a real effect.

#include "physics/SteamTables.h"

namespace steam {

struct BoilerConfig {
    double barrelRadius     = 0.80;   // m, barrel used for level geometry
    double barrelLength     = 4.0;    // m
    double metalMass        = 14000;  // kg of shell, tubes, firebox plates
    double metalCp          = 500;    // J/(kg K)
    double initialPressure  = 6.0e5;  // Pa (abs)
    double initialLevel     = 0.78;   // fraction of barrel diameter
    double safetySetGauge   = 12.0e5; // Pa gauge, safety valve set pressure
    double safetyBlowdown   = 0.04;   // reseat at set*(1-blowdown)
    double safetyArea       = 0.0035; // m^2 total valve area
    double crownSheetLevel  = 0.52;   // level fraction below which the crown sheet is uncovered
    double bubbleResidence  = 0.8;    // s, swell model time constant
    double feedTemperature  = 288.15; // K
    double extraWaterVolume = 0.0;    // m^3 always full of water (tubes, headers of a water-tube boiler)
    double maxPressureGauge = 16.0e5; // Pa, design limit of the shell / drum
};

struct SafetyValveState {
    bool open = false;
    double lift = 0.0;   // 0..1
    double flow = 0.0;   // kg/s
};

class Boiler {
public:
    explicit Boiler(const BoilerConfig& cfg = {});
    void reset();

    // Advance by dt. q: heat input [W], steamOut: steam drawn by engine,
    // whistle, etc. [kg/s], feed: feedwater [kg/s], feedTemp: its temperature [K]
    // (<= 0: use the configured cold feed temperature).
    void step(double dt, double q, double steamOut, double feed, double feedTemp = 0.0);

    double pressure() const { return p_; }
    double gaugePressure() const { return p_ - 101325.0; }
    double temperature() const { return props_.T; }
    const SatProps& props() const { return props_; }
    double totalMass() const { return M_; }
    double totalEnergy() const { return U_; }
    double waterVolume() const { return Vw_; }
    double waterMass() const { return Vw_ * props_.rhoF(); }
    double steamMass() const { return M_ - waterMass(); }
    double volume() const { return V_; }
    double level() const { return level_; }            // true level, fraction of diameter
    double apparentLevel() const { return levelApp_; } // with swell
    double steamGeneration() const { return steamGen_; } // kg/s evaporation (smoothed)
    const SafetyValveState& safety() const { return sv_; }
    bool lowWater() const { return levelApp_ < cfg_.crownSheetLevel; }
    double safetySetAbs() const { return cfg_.safetySetGauge + 101325.0; }
    const BoilerConfig& config() const { return cfg_; }

    // Exposed for tests: energy that is consistent with (p, M).
    double energyAt(double p, double M) const;

private:
    void solvePressure();
    double levelFromVolume(double vol) const;

    BoilerConfig cfg_;
    double V_ = 0;     // total internal volume
    double M_ = 0, U_ = 0;
    double p_ = 0, Vw_ = 0;
    double level_ = 0, levelApp_ = 0;
    double steamGen_ = 0, bubbleVol_ = 0, lastSteamMass_ = 0;
    SatProps props_{};
    SafetyValveState sv_;
};

} // namespace steam

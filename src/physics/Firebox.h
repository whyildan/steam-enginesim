#pragma once
// Lumped firebox / combustion model.
//
//  * Fuel bed mass B is fed by the fireman (firing rate) and burns at a rate
//    limited both by the bed (k_bed * B) and by the combustion air supplied
//    by the draft (air / AFR).
//  * Firebox gas temperature Tg obeys an energy balance with thermal inertia
//    (refractory + gas):  C dTg/dt = Qrelease - Qrad - m_gas cp (Tg - Tamb)
//  * Heat to water = radiation in the firebox (eps sigma A (Tg^4 - Tw^4))
//    + convection in the fire tubes (effectiveness-NTU heat exchanger).
//  * Draft: natural chimney draft + blower + exhaust-steam ejector (the
//    classic locomotive "the harder it works, the harder it draws" feedback).

namespace steam {

struct FireboxConfig {
    double maxFiringRate   = 0.20;   // kg/s coal at full firing
    double lhv             = 29.0e6; // J/kg, bituminous coal
    double combustionEff   = 0.82;   // fraction of fuel energy released (sparks, CO losses)
    double bedBurnCoeff    = 0.012;  // 1/s, burn potential per kg bed
    double initialBed      = 60.0;   // kg
    double maxBed          = 500.0;  // kg (firebox full)
    double airFuelRatio    = 14.0;   // kg air per kg coal (incl. excess air)
    double fireboxArea     = 10.0;   // m^2 radiant heating surface
    double emissivity      = 0.75;
    double tubeNTU         = 2.6;    // number of transfer units of tube bank
    double thermalCapacity = 3.0e5;  // J/K, brick arch + gas
    double naturalAir      = 0.25;   // kg/s air at rest (chimney draft)
    double blowerAir       = 1.0;    // kg/s extra air at full blower
    double ejectorAirPerSteam = 2.2; // kg air per kg exhaust steam (blast pipe)
};

struct FireboxInputs {
    double firing;        // 0..1 fireman's firing rate
    double blower;        // 0..1 blower (loco) / damper (stationary)
    double exhaustSteam;  // kg/s, smoothed blast-pipe flow
    double waterTemp;     // K, boiler saturation temperature
};

class Firebox {
public:
    explicit Firebox(const FireboxConfig& cfg = {});
    void reset();
    // Advances by dt and returns heat into the water [W].
    double step(double dt, const FireboxInputs& in);

    double gasTemp() const { return Tg_; }
    double bedMass() const { return bed_; }
    double burnRate() const { return burn_; }        // kg/s
    double heatRelease() const { return qRelease_; } // W
    double heatToWater() const { return qWater_; }   // W
    double airFlow() const { return air_; }          // kg/s
    double airExcess() const { return airExcess_; }  // air / air needed by the coal fired (smoke if < 1)
    double stackTemp() const { return Tstack_; }
    const FireboxConfig& config() const { return cfg_; }

private:
    FireboxConfig cfg_;
    double bed_ = 0, Tg_ = 0, burn_ = 0, qRelease_ = 0, qWater_ = 0, air_ = 0, airExcess_ = 1, Tstack_ = 0;
};

} // namespace steam

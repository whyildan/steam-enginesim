#pragma once
// Lumped furnace / combustion model (Lancashire-type flue furnace).
//
//  * Fresh coal ignites with a lag and burns as fast as the combustion air
//    allows (air / AFR). Coal the air cannot burn piles up as "green" coal
//    that burns off later (black smoke while it does).
//  * Furnace gas temperature Tg obeys an energy balance with thermal inertia
//    (brickwork + gas):  C dTg/dt = Qrelease - Qrad - m_gas cp (Tg - Tamb)
//  * Heat to water = furnace radiation (eps sigma A (Tg^4 - Tw^4)) plus
//    convection in the flues (effectiveness-NTU).
//  * Optional superheater in the flue: takes heat from the gas leaving the
//    furnace before the convective surface (counter-flow e-NTU with
//    C_min = min(C_gas, C_steam)), raising the steam temperature.

namespace steam {

struct SuperheaterConfig {
    bool   enabled = false;
    double size    = 0.6;   // 0..1.5, scales the heating surface
    double uaPerSize = 2500.0; // W/K per unit size (scaled with the furnace)
};

struct FireboxConfig {
    double maxFiringRate   = 0.10;   // kg/s coal at full firing (360 kg/h)
    double lhv             = 29.0e6; // J/kg, bituminous coal
    double combustionEff   = 0.82;   // fraction of fuel energy released (unburnt, CO losses)
    double bedBurnCoeff    = 0.02;   // 1/s, burn-off rate of accumulated green coal
    double ignitionTime    = 8.0;    // s, fresh coal takes this long to catch
    double initialBurn     = 0.04;   // kg/s, fire state at reset
    double initialBed      = 80.0;   // kg, base fire bed (display)
    double maxBed          = 500.0;  // kg
    double airFuelRatio    = 14.0;   // kg air per kg coal (incl. excess air)
    double fireboxArea     = 7.0;    // m^2 radiant heating surface
    double emissivity      = 0.75;
    double tubeNTU         = 2.2;    // number of transfer units of the flues
    double thermalCapacity = 4.0e5;  // J/K
    double naturalAir      = 1.5;    // kg/s air with the damper fully open (chimney draught)
    SuperheaterConfig superheater;
};

struct FireboxInputs {
    double firing;           // 0..1 firing rate
    double damper;           // 0..1 flue damper opening
    double waterTemp;        // K, boiler saturation temperature
    double steamFlow = 0.0;  // kg/s steam through the superheater
};

class Firebox {
public:
    explicit Firebox(const FireboxConfig& cfg = {});
    void reset();
    // Advances by dt and returns heat into the water [W].
    double step(double dt, const FireboxInputs& in);

    double gasTemp() const { return Tg_; }
    double bedMass() const { return bed_; }
    double burnRate() const { return burn_; }          // kg/s
    double fuelPower() const { return burn_ * cfg_.lhv; } // W (coal heat being burnt)
    double heatRelease() const { return qRelease_; }   // W
    double heatToWater() const { return qWater_; }     // W
    double superheatPower() const { return qSuper_; }  // W into the steam
    double superheatDelta() const { return dTsuper_; } // K above saturation
    double airFlow() const { return air_; }            // kg/s
    double airExcess() const { return airExcess_; }    // air / air needed by the coal fired (smoke if < 1)
    double stackTemp() const { return Tstack_; }
    const FireboxConfig& config() const { return cfg_; }

private:
    FireboxConfig cfg_;
    double green_ = 0, ignited_ = 0;
    double bed_ = 0, Tg_ = 0, burn_ = 0, qRelease_ = 0, qWater_ = 0, air_ = 0, airExcess_ = 1, Tstack_ = 0;
    double qSuper_ = 0, dTsuper_ = 0;
};

} // namespace steam

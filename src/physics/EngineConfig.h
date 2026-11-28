#pragma once
// Configuration of a steam power plant: boiler + engine + alternator + loads.

#include "physics/Alternator.h"
#include "physics/Boiler.h"
#include "physics/Condenser.h"
#include "physics/Cylinder.h"
#include "physics/ElectricalSystem.h"
#include "physics/Firebox.h"
#include "physics/Mechanics.h"
#include "physics/OnceThroughBoiler.h"
#include "physics/Turbine.h"

#include <string>
#include <vector>

namespace steam {

enum class Layout {
    Single,          // one double-acting cylinder
    Twin,            // two simple cylinders, cranks at 90 degrees
    TandemCompound   // HP and LP cylinders on one piston rod, receiver between them
};
const char* layoutName(Layout l);

// Crankshaft / crosshead lubrication. Before forced (pressure) lubrication
// (Belliss & Morcom, c. 1890) bearings under the reversing load of a
// double-acting engine knocked and ran hot above ~120-160 rpm; enclosed
// engines with an oil pump ran at 350-600 rpm direct-coupled to dynamos.
enum class Lubrication { Drip, Forced };
const char* lubricationName(Lubrication l);

// Boiler families (see docs/REFERENCES.md, "Boilers").
enum class BoilerType { Lancashire, Locomotive, ScotchMarine, WaterTube, OnceThrough };
const char* boilerTypeName(BoilerType t);
constexpr int kBoilerTypeCount = 5;

enum class PrimeMover { Reciprocating, Turbine };

struct FeedHeaterConfig {
    bool   enabled       = false;
    double effectiveness = 0.7;   // fraction of the possible temperature rise (exhaust steam heats the feed)
};

// Parameters used by the sound model, derived from the physical layout.
struct AcousticConfig {
    double chimneyLength    = 7.0;    // m, exhaust pipe through the engine-house roof
    double chimneyDiameter  = 0.20;   // m
    double smokeboxVolume   = 0.25;   // m^3 (exhaust cavity, Helmholtz)
    double gasTemperature   = 385.0;  // K, steam in the exhaust pipe
    double whistleBellLength= 0.55;   // m, longest chime (quarter wave)
    std::vector<double> whistleChimeRatios{1.0, 1.19};
    double rodKnockFreq     = 140.0;  // Hz
    double listenerDistance = 12.0;   // m
};

struct EngineConfig {
    std::string name;
    std::string key;                  // preset id ("basic", "improved", "best", "highspeed")
    Layout layout = Layout::Single;
    Lubrication lubrication = Lubrication::Drip;
    int boilerCount = 1;              // boilers in battery (display; the boiler model is lumped)
    BoilerType boilerType = BoilerType::Lancashire;
    PrimeMover primeMover = PrimeMover::Reciprocating;

    FireboxConfig firebox;            // includes the superheater option
    BoilerConfig boiler;
    CylinderConfig hp;                // the cylinder(s) of a simple engine, or the HP of a compound
    CylinderConfig lp;                // LP cylinder of a compound

    double steamChestVolume = 0.15;   // m^3, steam main + chest
    double regulatorArea    = 0.006;  // m^2 stop valve fully open
    double receiverVolume   = 0.35;   // m^3, compound receiver
    double exhaustVolume    = 0.25;   // m^3, exhaust passages
    double exhaustPipeArea  = 0.0314; // m^2, exhaust pipe outlet (non-condensing)
    double whistleArea      = 8.0e-4; // m^2
    double injectorFlow     = 0.9;    // kg/s feed pump at full valve
    double injectorSteamRatio = 0.07; // sound/visual only

    TurbineConfig turbine;            // used when primeMover == Turbine
    OnceThroughConfig onceThrough;    // used when boilerType == OnceThrough (sized by the Engine)
    CondenserConfig condenser;
    FeedHeaterConfig feedHeater;
    MechanicsConfig mech;
    AlternatorConfig alternator;
    LoadConfig load;
    ProtectionConfig protection;
    AcousticConfig acoustic;

    int cylinderCount() const { return layout == Layout::Single ? 1 : 2; }
    std::vector<double> cylinderPhases() const;   // rad, crank offsets

    // Engine speed at which the alternator gives rated frequency [rpm].
    double ratedEngineRpm() const;
    bool directCoupled() const { return alternator.beltRatio <= 1.0001; }
    // Mean piston speed 2 L N at rated speed [m/s].
    double ratedPistonSpeed() const { return 2.0 * hp.stroke * ratedEngineRpm() / 60.0; }
    // Practical limits for the lubrication fitted (period practice):
    // mean piston speed [m/s] and crank speed [rpm].
    double pistonSpeedLimit() const { return lubrication == Lubrication::Forced ? 6.0 : 4.5; }
    double rpmLimit() const { return lubrication == Lubrication::Forced ? 650.0 : 160.0; }
    // Highest safety-valve setting the boiler and the prime mover allow [Pa gauge].
    double maxSafetyGauge() const;
};

// Sets the boiler and furnace for one unit of the given type, sized for the
// reference firing rate of 0.1 kg/s (360 kg/h). Keeps the superheater choice,
// clamps the safety valve to the new limit.
void applyBoilerType(EngineConfig& c, BoilerType t);
bool boilerTypeFromName(const std::string& name, BoilerType& t);   // lancashire, loco, scotch, watertube, oncethrough
// Makes the prime mover a condensing steam turbine sized for the boiler: design
// flow from the firing capacity, design inlet from the safety-valve setting and
// superheat, valve area, a direct-coupled 2-pole alternator at 3000 rpm, small
// rotor inertia and bearing losses, 110 % overspeed trip.
// etaDesign: ~0.6 for an early Parsons machine (c.1900), ~0.86 for a modern one.
void fitTurbine(EngineConfig& c, double etaDesign);
// Coal one boiler of the type can fire [kg/s] (sets the "boilers in battery").
double unitFiringRate(BoilerType t);
// Typical efficiency range at design load from the literature (display).
void boilerEfficiencyRange(BoilerType t, double& lo, double& hi);

// Sets the drive so that rated frequency comes at `rpm`. Belt drive keeps the
// pole pairs and changes the belt ratio; direct coupling (belt 1:1) picks the
// nearest pole-pair count, so the actual speed is 60 f / p.
void setEngineRpm(EngineConfig& c, double rpm, bool direct);

// Re-sizes everything the user did not set explicitly, so that the plant stays
// a consistent design when bore, stroke, speed or firing rate change:
//  * valve ports / travel, connecting rod, clearance spaces, steam pipes and
//    exhaust follow the swept volume per second (port area ~ piston area x
//    piston speed, as in period design rules);
//  * furnace surface, boiler (as a battery of identical boilers), feed pump
//    and superheater follow the firing rate;
//  * flywheel keeps the same stored energy per kW, friction scales with the
//    engine, and (optionally) the alternator is sized to the plant.
// `ref` is the design the edits started from; a field is only re-derived if it
// still has its reference value (explicit user edits are kept).
EngineConfig scaleHardware(const EngineConfig& ref, const EngineConfig& edited, bool autoAlternator);

namespace Presets {
    EngineConfig basic();      // single cylinder, non-condensing
    EngineConfig improved();   // twin cylinders + feedwater heater
    EngineConfig best();       // tandem compound + superheater + condenser + feedwater heater
    EngineConfig highSpeed();  // enclosed high-speed compound, forced lubrication, 500 rpm direct-coupled
    EngineConfig turbineEarly();   // Lancashire boilers + early Parsons condensing turbine (c.1900)
    EngineConfig turbineWaterTube(); // water-tube boiler 40 bar / ~400 C + multi-stage turbine
    EngineConfig supercritical();  // once-through boiler 250 bar / 540 C + modern turbine
    EngineConfig byName(const std::string& name);   // "preset" or "preset:boiler"
    const std::vector<std::string>& names();
}

} // namespace steam

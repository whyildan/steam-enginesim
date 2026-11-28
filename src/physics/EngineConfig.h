#pragma once
// Configuration of a steam power plant: boiler + engine + alternator + loads.

#include "physics/Alternator.h"
#include "physics/Boiler.h"
#include "physics/Condenser.h"
#include "physics/Cylinder.h"
#include "physics/ElectricalSystem.h"
#include "physics/Firebox.h"
#include "physics/Mechanics.h"

#include <string>
#include <vector>

namespace steam {

enum class Layout {
    Single,          // one double-acting cylinder
    Twin,            // two simple cylinders, cranks at 90 degrees
    TandemCompound   // HP and LP cylinders on one piston rod, receiver between them
};
const char* layoutName(Layout l);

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
    Layout layout = Layout::Single;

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

    CondenserConfig condenser;
    FeedHeaterConfig feedHeater;
    MechanicsConfig mech;
    AlternatorConfig alternator;
    LoadConfig load;
    ProtectionConfig protection;
    AcousticConfig acoustic;

    int cylinderCount() const { return layout == Layout::Single ? 1 : 2; }
    std::vector<double> cylinderPhases() const;   // rad, crank offsets
};

namespace Presets {
    EngineConfig basic();      // single cylinder, non-condensing
    EngineConfig improved();   // twin cylinders + feedwater heater
    EngineConfig best();       // tandem compound + superheater + condenser + feedwater heater
    EngineConfig byName(const std::string& name);
    const std::vector<std::string>& names();
}

} // namespace steam

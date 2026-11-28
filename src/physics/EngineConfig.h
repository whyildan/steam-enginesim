#pragma once

#include "physics/Boiler.h"
#include "physics/Cylinder.h"
#include "physics/Drivetrain.h"
#include "physics/Firebox.h"

#include <string>
#include <vector>

namespace steam {

enum class EngineType { Locomotive, Stationary };

// Parameters used by the sound model, derived from the physical layout.
struct AcousticConfig {
    double chimneyLength    = 1.3;    // m, open pipe above the blast nozzle
    double chimneyDiameter  = 0.40;   // m
    double smokeboxVolume   = 3.0;    // m^3 (Helmholtz cavity)
    double gasTemperature   = 520.0;  // K, mixture in chimney (sets sound speed)
    double whistleBellLength= 0.32;   // m, longest chime (quarter wave)
    std::vector<double> whistleChimeRatios{1.0, 1.26, 1.5}; // chord, relative to lowest pitch
    double rodKnockFreq     = 210.0;  // Hz, main modal frequency of motion
    double listenerDistance = 15.0;   // m default
};

struct EngineConfig {
    std::string name;
    EngineType type = EngineType::Locomotive;

    FireboxConfig firebox;
    BoilerConfig boiler;
    CylinderConfig cylinder;
    std::vector<double> cylinderPhases{0.0, 0.5 * 3.14159265358979323846}; // rad

    double steamChestVolume = 0.12;   // m^3, chest + steam pipes + superheater
    double regulatorArea    = 0.012;  // m^2 at full regulator
    double exhaustVolume    = 0.08;   // m^3, exhaust passages + blast pipe
    double blastNozzleArea  = 0.0127; // m^2 (127 mm nozzle)
    double whistleArea      = 6.0e-4; // m^2 at full whistle valve
    double blowerArea       = 1.5e-4; // m^2 blower ring
    double injectorFlow     = 2.2;    // kg/s feedwater when injector on
    double injectorSteamRatio = 0.07; // steam consumed per kg feed (sound/visual only, net zero)

    LocomotiveConfig loco;
    StationaryConfig stationary;
    AcousticConfig acoustic;
};

namespace Presets {
    EngineConfig locomotive();   // 2-cyl 0-6-0 tender goods engine
    EngineConfig millEngine();   // single-cylinder horizontal mill engine + Lancashire boiler
    EngineConfig byName(const std::string& name);
}

} // namespace steam

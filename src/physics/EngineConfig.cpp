#include "physics/EngineConfig.h"

namespace steam {

EngineConfig Presets::locomotive() {
    EngineConfig c;
    c.name = "Locomotive (2-cyl 0-6-0)";
    c.type = EngineType::Locomotive;
    // firebox / boiler defaults are already sized for a medium goods engine
    c.boiler.safetySetGauge = 12.0e5;
    c.boiler.initialPressure = 11.5e5;
    c.loco.trainMass = 160.0e3;
    c.cylinderPhases = {0.0, 0.5 * 3.14159265358979323846};
    c.acoustic.chimneyLength = 1.3;
    c.acoustic.chimneyDiameter = 0.40;
    c.acoustic.smokeboxVolume = 3.0;
    c.acoustic.gasTemperature = 520.0;
    c.acoustic.whistleBellLength = 0.30;
    c.acoustic.whistleChimeRatios = {1.0, 1.26, 1.498};
    c.acoustic.rodKnockFreq = 210.0;
    c.acoustic.listenerDistance = 15.0;
    return c;
}

EngineConfig Presets::millEngine() {
    EngineConfig c;
    c.name = "Mill engine (1-cyl horizontal)";
    c.type = EngineType::Stationary;

    c.firebox.maxFiringRate = 0.07;
    c.firebox.fireboxArea = 7.0;
    c.firebox.thermalCapacity = 4.0e5;
    c.firebox.naturalAir = 1.0;    // tall mill chimney, throttled by the flue damper
    c.firebox.blowerAir = 0.0;     // no blower
    c.firebox.ejectorAirPerSteam = 0.0;
    c.firebox.tubeNTU = 2.2;
    c.firebox.initialBed = 80.0;

    c.boiler.barrelRadius = 1.05;
    c.boiler.barrelLength = 8.0;
    c.boiler.metalMass = 24000;
    c.boiler.initialPressure = 8.6e5;
    c.boiler.initialLevel = 0.72;
    c.boiler.safetySetGauge = 8.0e5;
    c.boiler.safetyArea = 0.0025;
    c.boiler.crownSheetLevel = 0.55;   // top of the furnace flues

    c.cylinder.bore = 0.40;
    c.cylinder.stroke = 0.90;
    c.cylinder.rodLength = 2.25;
    c.cylinder.pistonRodDiam = 0.07;
    c.cylinder.clearanceFrac = 0.06;
    c.cylinder.drainCockArea = 1.0e-4;
    c.cylinder.valve.steamLap = 0.022;
    c.cylinder.valve.lead = 0.004;
    c.cylinder.valve.maxHalfTravel = 0.055;
    c.cylinder.valve.portWidth = 0.033;
    c.cylinder.valve.portLength = 0.34;
    c.cylinderPhases = {0.0};

    c.steamChestVolume = 0.15;
    c.regulatorArea = 0.006;
    c.exhaustVolume = 0.25;      // long exhaust pipe
    c.blastNozzleArea = 0.0314;  // 200 mm pipe end
    c.whistleArea = 8.0e-4;
    c.blowerArea = 0.0;
    c.injectorFlow = 0.9;        // feed pump

    c.acoustic.chimneyLength = 7.0;     // exhaust pipe through the engine-house roof
    c.acoustic.chimneyDiameter = 0.20;
    c.acoustic.smokeboxVolume = 0.25;
    c.acoustic.gasTemperature = 385.0;
    c.acoustic.whistleBellLength = 0.55;
    c.acoustic.whistleChimeRatios = {1.0, 1.19};
    c.acoustic.rodKnockFreq = 140.0;
    c.acoustic.listenerDistance = 12.0;
    return c;
}

EngineConfig Presets::byName(const std::string& name) {
    if (name == "mill" || name == "stationary") return millEngine();
    return locomotive();
}

} // namespace steam

#pragma once
// Custom ImGui widgets: dial gauges, gauge glass, lamps, p-V diagram, spectrum.

#include <imgui.h>

#include <vector>

namespace steam::ui {

// Colour helpers
ImU32 pressureColor(double pAbs, double pMax, float alpha = 1.0f);   // atmospheric (blue) -> full (red)
ImVec4 blackbody(double T);                                          // approx. RGB of a black body at T [K]
ImU32 withAlpha(ImU32 c, float a);
ImU32 lerpColor(ImU32 a, ImU32 b, float t);

// Round dial gauge with an automatically chosen "nice" scale.
struct DialSpec {
    const char* label = "";
    const char* unit = "";
    float value = 0;
    float minV = 0, maxV = 1;
    float redAbove = 1e30f;   // red arc from here up to max
    float redBelow = -1e30f;  // red arc from min up to here
    float greenLo = 0, greenHi = 0;
    int decimals = 1;
};
void DialGauge(const DialSpec& d, float width);

// Vertical gauge glass. level/crown/top in fraction of boiler diameter.
void GaugeGlass(const char* label, float level, float apparent, float crown, float width, float height);

void Lamp(const char* label, bool on, ImU32 onColor);

// Vibrating-reed frequency meter, 45..55 Hz in 0.5 Hz steps.
void FrequencyReeds(const char* label, float freq, ImVec2 size);

struct PvPoint { float v, p; };
// Indicator diagram for up to 4 traces.
void PvDiagram(const char* id, const std::vector<PvPoint>* traces, int nTraces, const ImU32* colors,
               float vMax, float pMax, ImVec2 size);

// Mollier (h-s) chart with the saturation dome, the inlet and exhaust isobars and the
// live expansion line of a steam turbine: throttle (constant h), isentropic drop
// (dashed) and the actual expansion.
struct MollierState { double p0, p1, p2, h0, s0, s1, h2s, h2, s2; };
void MollierDiagram(const char* id, const MollierState& st, ImVec2 size);

// Magnitude spectrum of the given samples (power of two length), log-frequency axis.
void Spectrum(const char* id, const std::vector<float>& samples, float sampleRate, ImVec2 size);

} // namespace steam::ui

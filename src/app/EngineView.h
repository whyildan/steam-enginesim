#pragma once
// Sectional elevation of the power house, drawn in the style of an early
// 20th-century engineering drawing (cream paper, ink outlines, hatched
// sections, numbered callouts with a key and a title block), animated
// entirely from simulation state: water level and boiling, furnace fire,
// steam spaces tinted by pressure, moving valve gear / pistons / flywheel,
// governor, condenser, feed heater, belt-driven alternator, switchboard and
// lamps. Steam and smoke particles come from the simulated mass flows.

#include "physics/EngineConfig.h"
#include "physics/EngineSnapshot.h"

#include <imgui.h>

#include <cstdint>
#include <vector>

namespace steam {

class EngineView {
public:
    void reset();
    void draw(const Snapshot& s, const EngineConfig& cfg, ImVec2 size, float dt);

    bool showLabels = true;   // callouts + key
    bool showInset = true;    // cylinder detail views

    // Scene transform (metres -> pixels); public for the drawing helpers.
    struct Xf {
        ImVec2 origin;
        float s;
        ImVec2 P(float x, float y) const { return ImVec2(origin.x + x * s, origin.y - y * s); }
        float L(float m) const { return m * s; }
    };

private:
    enum class Kind : uint8_t { Steam, Smoke, Flame, Bubble };
    struct Particle {
        float x, y, vx, vy, age, life, size, grow;
        Kind kind;
        float shade;
    };

    void spawn(Kind k, float x, float y, float vx, float vy, float life, float size, float grow, float shade = 1.0f);
    float rnd();
    float rnds() { return rnd() * 2.0f - 1.0f; }
    void updateParticles(float dt);
    void drawParticles(ImDrawList* dl, const Xf& xf, Kind which, const Snapshot& s);
    void spawnFromFlows(const Snapshot& s, float dt);

    void drawPlant(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg);
    void drawBoilerLancashire(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg, float mainY, float flowAmt);
    void drawBoilerLocomotive(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg, float mainY, float flowAmt);
    void drawBoilerScotch(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg, float mainY, float flowAmt);
    void drawBoilerWaterTube(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg, float mainY, float flowAmt);
    void drawTurbine(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg, float mainY, float flowAmt, float valveX);
    void drawBoilerOnceThrough(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg, float mainY, float flowAmt);
    void drawKey(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg);
    void drawTitleBlock(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg);
    void drawCylinderDetail(ImDrawList* dl, ImVec2 p0, ImVec2 size, const Snapshot& s, const EngineConfig& cfg, int cyl);

    std::vector<Particle> parts_;
    uint32_t rng_ = 12345u;
    bool haveLast_ = false;
    double lastExhaust_ = 0, lastSafety_ = 0, lastWhistle_ = 0, lastDrain_ = 0;
    float accBubble_ = 0, accFlame_ = 0, accSmoke_ = 0;
    float time_ = 0, govSpin_ = 0, flowAnim_ = 0;
    float lw_ = 1.5f; // ink line width (px) for the current zoom

    // anchors (scene metres), set while drawing
    float exhaustX_ = 0, exhaustTop_ = -100, smokeX_ = 0, smokeTop_ = 0;
    float safetyX_ = 0, safetyY_ = 0, whistleX_ = 0, whistleY_ = 0;
    float drainFrontX_ = 0, drainRearX_ = 0, drainY_ = 0;
    float fireX0_ = 0, fireX1_ = 0, fireY0_ = 0, fireY1_ = 0;
    float waterX0_ = 0, waterX1_ = 0, waterY0_ = 0, waterTop_ = 0;
    float heatX0_ = 0, heatX1_ = 0, heatY0_ = 0, heatY1_ = 0;
    float feedInX_ = 0, feedInY_ = 0;      // feed check valve on the boiler
    float mainX_ = 6.5f;                   // where the boiler's steam pipe joins the main
    ImU32 mainCol_ = 0;
    float blastX_ = -1, blastY_ = 0;
    float turbExX_ = 17.2f, turbExY_ = 0.5f, turbShaftEnd_ = 18.2f;   // turbine exhaust hood, shaft end       // locomotive blast pipe (exhaust inlet), < 0: none
    // callout anchors (scene metres)
    struct Callout { int n; float ax, ay, bx, by; };
    std::vector<Callout> callouts_;
};

} // namespace steam

#pragma once
// Animated 2D cutaway of the power house, driven entirely by simulation state:
// boiler water level & boiling, furnace fire (black-body colour), superheater,
// steam spaces coloured by pressure, the engine (single / twin / tandem
// compound) with moving valves, pistons, rods and flywheel, the Watt governor,
// condenser and feed heater, the belt-driven alternator, the switchboard and
// the lamps of the load. Steam/smoke particles are spawned from the simulated
// mass flows, so the exhaust puffs are synchronised with the beats.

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

    bool showLabels = true;
    bool showInset = true;

private:
    enum class Kind : uint8_t { Steam, Smoke, Flame, Bubble, Spark };
    struct Particle {
        float x, y, vx, vy, age, life, size, grow;
        Kind kind;
        float shade;
    };
    struct Xf {
        ImVec2 origin; // screen position of scene (0,0)
        float s;       // pixels per metre
        ImVec2 P(float x, float y) const { return ImVec2(origin.x + x * s, origin.y - y * s); }
        float L(float m) const { return m * s; }
    };

    void spawn(Kind k, float x, float y, float vx, float vy, float life, float size, float grow, float shade = 1.0f);
    float rnd();
    float rnds() { return rnd() * 2.0f - 1.0f; }
    void updateParticles(float dt, float windX);
    void drawParticles(ImDrawList* dl, const Xf& xf, Kind which, const Snapshot& s);
    void spawnFromFlows(const Snapshot& s, float dt);

    void drawPlant(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg);
    void drawCylinder(ImDrawList* dl, const Xf& xf, const Snapshot& s, int idx, float x0, float x1, float y,
                      float r, float xPiston, double pMax, float alpha);
    void drawCylinderInset(ImDrawList* dl, ImVec2 p0, ImVec2 size, const Snapshot& s, const EngineConfig& cfg, int cyl);
    void drawWheel(ImDrawList* dl, const Xf& xf, float cx, float cy, float r, float angle, int spokes, ImU32 col);
    void drawPipe(ImDrawList* dl, const Xf& xf, const ImVec2* pts, int n, ImU32 col, float width, float flow);
    void drawMeter(ImDrawList* dl, ImVec2 c, float r, float frac, const char* label, ImU32 face);

    std::vector<Particle> parts_;
    uint32_t rng_ = 12345u;
    bool haveLast_ = false;
    double lastExhaust_ = 0, lastSafety_ = 0, lastWhistle_ = 0, lastDrain_ = 0;
    float accBubble_ = 0, accFlame_ = 0, accSmoke_ = 0;
    float time_ = 0, govSpin_ = 0, flowAnim_ = 0;

    // anchors (scene metres), set while drawing
    float exhaustX_ = 0, exhaustTop_ = 0, smokeX_ = 0, smokeTop_ = 0;
    float safetyX_ = 0, safetyY_ = 0, whistleX_ = 0, whistleY_ = 0;
    float drainFrontX_ = 0, drainRearX_ = 0, drainY_ = 0;
    float fireX0_ = 0, fireX1_ = 0, fireY0_ = 0, fireY1_ = 0;
    float waterX0_ = 0, waterX1_ = 0, waterY0_ = 0, waterTop_ = 0;
    float heatX0_ = 0, heatX1_ = 0, heatY0_ = 0, heatY1_ = 0;
    bool condensing_ = false;
};

} // namespace steam

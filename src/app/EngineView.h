#pragma once
// Animated 2D cutaway of the engine, driven entirely by simulation state:
// water level & boiling, fire (black-body coloured), steam spaces coloured by
// pressure, moving piston/valve/rods/wheels, and steam/smoke particles spawned
// from the simulated mass flows (so the puffs are synchronised with the chuffs).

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
    float rnd();                       // 0..1
    float rnds() { return rnd() * 2.0f - 1.0f; }
    void updateParticles(float dt, float windX);
    void drawParticles(ImDrawList* dl, const Xf& xf, Kind which, const Snapshot& s);
    void spawnFromFlows(const Snapshot& s, const EngineConfig& cfg, float dt);

    void drawLocomotive(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg);
    void drawMill(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg);
    void drawCylinderInset(ImDrawList* dl, ImVec2 p0, ImVec2 size, const Snapshot& s,
                           const EngineConfig& cfg, int cyl);
    void drawFeed(ImDrawList* dl, const Xf& xf, const Snapshot& s, const ImVec2* pts, int n);
    void drawWheel(ImDrawList* dl, const Xf& xf, float cx, float cy, float r, float angle, int spokes, ImU32 col);

    std::vector<Particle> parts_;
    uint32_t rng_ = 12345u;
    bool haveLast_ = false;
    double lastExhaust_ = 0, lastSafety_ = 0, lastWhistle_ = 0, lastDrain_ = 0;
    float accBubble_ = 0, accFlame_ = 0, accSmoke_ = 0, accSpark_ = 0, accBlower_ = 0;
    float time_ = 0;
    float govSpin_ = 0;
    EngineType lastType_ = EngineType::Locomotive;

    // geometry anchors (scene metres), set by the draw functions
    float chimneyX_ = 0, chimneyTop_ = 0, smokeX_ = 0, smokeTop_ = 0, safetyX_ = 0, safetyY_ = 0, whistleX_ = 0, whistleY_ = 0;
    float drainFrontX_ = 0, drainRearX_ = 0, drainY_ = 0;
    float fireX0_ = 0, fireX1_ = 0, fireY0_ = 0, fireY1_ = 0;      // fire space
    float waterX0_ = 0, waterX1_ = 0, waterY0_ = 0, waterTop_ = 0; // boiling region
    float heatX0_ = 0, heatX1_ = 0, heatY0_ = 0, heatY1_ = 0;      // heated surfaces (bubble source)
};

} // namespace steam

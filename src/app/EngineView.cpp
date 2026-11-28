#include "app/EngineView.h"

#include "app/Widgets.h"
#include "core/Constants.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace steam {

using ui::blackbody;
using ui::lerpColor;
using ui::pressureColor;
using ui::withAlpha;

namespace {
constexpr size_t kMaxParticles = 3500;
constexpr float kPiF = 3.14159265f;

ImU32 col(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }
ImU32 fromVec(const ImVec4& v, float a) { return ImGui::ColorConvertFloat4ToU32(ImVec4(v.x, v.y, v.z, a)); }

void rectM(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 fill, ImU32 outline = 0, float th = 1.5f, float rounding = 0) {
    const ImVec2 mn(std::min(a.x, b.x), std::min(a.y, b.y)), mx(std::max(a.x, b.x), std::max(a.y, b.y));
    if (fill) dl->AddRectFilled(mn, mx, fill, rounding);
    if (outline) dl->AddRect(mn, mx, outline, rounding, 0, th);
}

void label(ImDrawList* dl, ImVec2 p, const char* txt, ImU32 c = IM_COL32(255, 255, 255, 200)) {
    dl->AddText(ImVec2(p.x + 1, p.y + 1), IM_COL32(0, 0, 0, 160), txt);
    dl->AddText(p, c, txt);
}
} // namespace

void EngineView::reset() {
    parts_.clear();
    haveLast_ = false;
    accBubble_ = accFlame_ = accSmoke_ = accSpark_ = accBlower_ = 0;
}

float EngineView::rnd() {
    rng_ = rng_ * 1664525u + 1013904223u;
    return static_cast<float>(rng_ >> 8) * (1.0f / 16777216.0f);
}

void EngineView::spawn(Kind k, float x, float y, float vx, float vy, float life, float size, float grow, float shade) {
    if (parts_.size() >= kMaxParticles) return;
    parts_.push_back({x, y, vx, vy, 0.0f, life, size, grow, k, shade});
}

// ---------------------------------------------------------------------------
void EngineView::spawnFromFlows(const Snapshot& s, const EngineConfig& cfg, float dt) {
    if (!haveLast_ || s.totalExhaust < lastExhaust_) {
        lastExhaust_ = s.totalExhaust; lastSafety_ = s.totalSafety;
        lastWhistle_ = s.totalWhistle; lastDrain_ = s.totalDrain;
        haveLast_ = true;
        return;
    }
    const bool loco = s.type == EngineType::Locomotive;
    const float wind = loco ? static_cast<float>(-s.speed) - 0.6f : -0.5f;

    // --- exhaust steam (synchronised with the beats) ---------------------------------
    const float dmEx = static_cast<float>(s.totalExhaust - lastExhaust_);
    const int nEx = static_cast<int>(dmEx * (loco ? 90.0f : 140.0f) + rnd());
    const float jet = static_cast<float>(s.exhaustJetVel);
    const float halfW = loco ? 0.18f : 0.1f;
    for (int i = 0; i < nEx; ++i) {
        const float vy = 2.5f + std::min(jet * 0.045f, 14.0f) * (0.7f + 0.6f * rnd());
        spawn(Kind::Steam, chimneyX_ + rnds() * halfW, chimneyTop_, wind * 0.15f + rnds() * 0.8f, vy,
              2.5f + 1.5f * rnd(), 0.18f, 0.55f + 0.3f * rnd());
    }
    // --- smoke: rate with coal burnt, darker when short of air ---------------------------
    const float smokeX = smokeX_;
    const float smokeTop = smokeTop_;
    accSmoke_ += static_cast<float>(s.burnRate) * dt * (loco ? 160.0f : 300.0f);
    const float shade = static_cast<float>(std::clamp(0.18 + 0.35 * (s.airExcess - 1.0), 0.08, 0.6));
    while (accSmoke_ >= 1.0f) {
        accSmoke_ -= 1.0f;
        const float vy = loco ? 2.0f + std::min(jet * 0.03f, 9.0f) : 1.4f + rnd();
        spawn(Kind::Smoke, smokeX + rnds() * halfW, smokeTop, wind * 0.15f + rnds() * 0.5f, vy,
              4.0f + 2.0f * rnd(), 0.2f, 0.5f + 0.3f * rnd(), shade);
    }
    // --- sparks when working hard ----------------------------------------------------------
    if (loco && jet > 200.0f && s.burnRate > 0.12) {
        accSpark_ += (jet - 200.0f) / 60.0f * 12.0f * dt;
        while (accSpark_ >= 1.0f) {
            accSpark_ -= 1.0f;
            spawn(Kind::Spark, chimneyX_ + rnds() * 0.1f, chimneyTop_, wind * 0.2f + rnds() * 1.5f,
                  6.0f + 6.0f * rnd(), 0.6f + 0.6f * rnd(), 0.03f, 0.0f);
        }
    }
    // --- blower wisps ---------------------------------------------------------------------
    accBlower_ += static_cast<float>(s.blowerFlow) * dt * 250.0f;
    while (accBlower_ >= 1.0f) {
        accBlower_ -= 1.0f;
        spawn(Kind::Steam, chimneyX_ + rnds() * halfW, chimneyTop_, wind * 0.2f, 2.0f + rnd(), 1.8f, 0.12f, 0.4f);
    }
    // --- safety valve ----------------------------------------------------------------------
    const int nSv = static_cast<int>(static_cast<float>(s.totalSafety - lastSafety_) * 220.0f + rnd());
    for (int i = 0; i < nSv; ++i)
        spawn(Kind::Steam, safetyX_ + rnds() * 0.06f, safetyY_, rnds() * 1.6f + wind * 0.1f, 10.0f + 6.0f * rnd(),
              1.6f + rnd(), 0.07f, 0.9f);
    // --- whistle ------------------------------------------------------------------------------
    const int nWh = static_cast<int>(static_cast<float>(s.totalWhistle - lastWhistle_) * 900.0f + rnd());
    for (int i = 0; i < nWh; ++i)
        spawn(Kind::Steam, whistleX_ + rnds() * 0.04f, whistleY_, 1.0f + 2.0f * rnd() + wind * 0.1f,
              4.0f + 3.0f * rnd(), 1.4f + rnd(), 0.05f, 0.7f);
    // --- cylinder drain cocks -------------------------------------------------------------
    const int nDr = static_cast<int>(static_cast<float>(s.totalDrain - lastDrain_) * 500.0f + rnd());
    for (int i = 0; i < nDr; ++i) {
        const bool front = rnd() < 0.5f;
        const float x = front ? drainFrontX_ : drainRearX_;
        const float dir = front ? 1.0f : -1.0f;
        spawn(Kind::Steam, x, drainY_, dir * (4.0f + 5.0f * rnd()) + wind * 0.3f, -0.6f + rnd() * 0.8f,
              1.1f + 0.6f * rnd(), 0.05f, 0.75f);
    }
    // --- fire -------------------------------------------------------------------------------------
    accFlame_ += static_cast<float>(s.heatRelease / 1.0e6) * dt * 45.0f;
    accFlame_ = std::min(accFlame_, 30.0f);
    const float bedTop = fireY0_ + std::min(0.45f, static_cast<float>(s.bedMass / 500.0) * 0.9f + 0.05f);
    while (accFlame_ >= 1.0f) {
        accFlame_ -= 1.0f;
        spawn(Kind::Flame, fireX0_ + rnd() * (fireX1_ - fireX0_), bedTop, rnds() * 0.25f, 0.6f + 1.1f * rnd(),
              0.35f + 0.4f * rnd(), 0.10f + 0.12f * rnd(), -0.12f, 0.85f + 0.25f * rnd());
    }
    // --- boiling ------------------------------------------------------------------------------
    accBubble_ += static_cast<float>(std::max(0.0, s.steamGen) * 35.0 + (s.heatToWater > 1e5 ? 4.0 : 0.0)) * dt;
    accBubble_ = std::min(accBubble_, 40.0f);
    while (accBubble_ >= 1.0f) {
        accBubble_ -= 1.0f;
        spawn(Kind::Bubble, heatX0_ + rnd() * (heatX1_ - heatX0_), heatY0_ + rnd() * (heatY1_ - heatY0_),
              rnds() * 0.05f, 0.45f + 0.45f * rnd(), 3.0f, 0.025f + 0.03f * rnd(), 0.004f);
    }

    lastExhaust_ = s.totalExhaust; lastSafety_ = s.totalSafety;
    lastWhistle_ = s.totalWhistle; lastDrain_ = s.totalDrain;
    (void)cfg;
}

void EngineView::updateParticles(float dt, float windX) {
    for (auto& p : parts_) {
        p.age += dt;
        switch (p.kind) {
            case Kind::Steam:
            case Kind::Smoke: {
                const float drag = std::exp(-1.4f * dt);
                p.vx = windX + (p.vx - windX) * std::exp(-0.9f * dt);
                p.vy = p.vy * drag + 0.9f * dt; // buoyancy
                p.size += p.grow * dt;
                break;
            }
            case Kind::Flame:
                p.vy += 1.5f * dt;
                p.size = std::max(0.02f, p.size + p.grow * dt);
                break;
            case Kind::Bubble:
                p.vx += 0.3f * std::sin(p.age * 20.0f + p.shade * 10.0f) * dt;
                p.size += p.grow * dt;
                if (p.y >= waterTop_ - 0.01f || p.y < waterY0_ || p.x < waterX0_ || p.x > waterX1_) p.age = p.life;
                break;
            case Kind::Spark:
                p.vy -= 9.81f * dt;
                p.vx += (windX - p.vx) * (1.0f - std::exp(-1.5f * dt));
                break;
        }
        p.x += p.vx * dt;
        p.y += p.vy * dt;
    }
    parts_.erase(std::remove_if(parts_.begin(), parts_.end(), [](const Particle& p) { return p.age >= p.life; }),
                 parts_.end());
}

void EngineView::drawParticles(ImDrawList* dl, const Xf& xf, Kind which, const Snapshot& s) {
    for (const auto& p : parts_) {
        if (p.kind != which) continue;
        const float t = p.age / p.life;
        const ImVec2 c = xf.P(p.x, p.y);
        const float r = std::max(1.0f, xf.L(p.size));
        switch (p.kind) {
            case Kind::Steam: {
                const float a = 0.55f * std::pow(1.0f - t, 1.6f) * std::min(1.0f, p.age * 8.0f);
                dl->AddCircleFilled(c, r, col(245, 245, 248, static_cast<int>(a * 255)), 14);
                break;
            }
            case Kind::Smoke: {
                const float a = 0.45f * std::pow(1.0f - t, 1.3f);
                const int g = static_cast<int>(p.shade * 255);
                dl->AddCircleFilled(c, r, col(g, g, g + 5, static_cast<int>(a * 255)), 14);
                break;
            }
            case Kind::Flame: {
                const ImVec4 bb = blackbody(s.gasTemp * p.shade * (1.0 - 0.35 * t));
                dl->AddCircleFilled(c, r * 1.6f, fromVec(bb, 0.18f * (1.0f - t)), 12);
                dl->AddCircleFilled(c, r, fromVec(bb, 0.75f * (1.0f - t)), 12);
                break;
            }
            case Kind::Bubble:
                dl->AddCircle(c, r, col(220, 240, 255, 200), 10, 1.2f);
                break;
            case Kind::Spark:
                dl->AddCircleFilled(c, 1.8f, col(255, 170, 60, static_cast<int>(255 * (1.0f - t))));
                break;
        }
    }
}

void EngineView::drawFeed(ImDrawList* dl, const Xf& xf, const Snapshot& s, const ImVec2* pts, int n) {
    // feed pipe; animated water when the injector / pump is delivering
    const float flow = static_cast<float>(s.injectorFeed);
    const ImU32 pipe = flow > 0 ? col(60, 130, 220) : col(70, 75, 85);
    for (int i = 1; i < n; ++i) dl->AddLine(xf.P(pts[i - 1].x, pts[i - 1].y), xf.P(pts[i].x, pts[i].y), pipe, xf.L(0.07f));
    if (flow <= 0) return;
    const float speed = 1.0f + flow;
    for (int i = 1; i < n; ++i) {
        const ImVec2 a = pts[i - 1], b = pts[i];
        const float len = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
        for (float d = std::fmod(time_ * speed, 0.3f); d < len; d += 0.3f) {
            const float t = d / len;
            dl->AddCircleFilled(xf.P(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t), xf.L(0.035f), col(190, 225, 255));
        }
    }
    // cold water entering the boiler
    const ImVec2 end = pts[n - 1];
    const float r = xf.L(0.08f + 0.06f * std::min(1.0f, flow / 2.0f));
    dl->AddCircleFilled(xf.P(end.x, end.y), r * (1.0f + 0.15f * std::sin(time_ * 12.0f)), col(150, 200, 255, 170));
}

void EngineView::drawWheel(ImDrawList* dl, const Xf& xf, float cx, float cy, float r, float angle, int spokes, ImU32 c) {
    const ImVec2 cc = xf.P(cx, cy);
    const float R = xf.L(r);
    dl->AddCircleFilled(cc, R, col(25, 25, 28), 40);
    dl->AddCircle(cc, R - 1.5f, c, 40, std::max(2.0f, R * 0.12f));
    for (int i = 0; i < spokes; ++i) {
        const float a = angle + kPiF * 2.0f * i / spokes;
        dl->AddLine(cc, ImVec2(cc.x + std::cos(a) * R * 0.88f, cc.y - std::sin(a) * R * 0.88f), c, std::max(1.0f, R * 0.06f));
    }
    dl->AddCircleFilled(cc, R * 0.18f, c, 20);
}

// ---------------------------------------------------------------------------
void EngineView::draw(const Snapshot& s, const EngineConfig& cfg, ImVec2 size, float dt) {
    if (s.type != lastType_) { reset(); lastType_ = s.type; }
    dt = std::clamp(dt, 0.0f, 0.05f);
    time_ += dt;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + size.x, p0.y + size.y);
    const bool loco = s.type == EngineType::Locomotive;

    // scene extents in metres
    const float x0 = loco ? -0.2f : -0.6f, x1 = loco ? 13.2f : 23.4f;
    const float y0 = loco ? -0.5f : -2.3f, y1 = loco ? 5.6f : 9.6f;
    const float sc = std::min(size.x / (x1 - x0), size.y / (y1 - y0));
    Xf xf;
    xf.s = sc;
    const float usedW = (x1 - x0) * sc, usedH = (y1 - y0) * sc;
    xf.origin = ImVec2(p0.x + (size.x - usedW) * 0.5f - x0 * sc, p0.y + (size.y - usedH) * 0.5f + y1 * sc);

    dl->PushClipRect(p0, p1, true);
    // sky / background
    dl->AddRectFilledMultiColor(p0, p1, col(120, 150, 185), col(120, 150, 185), col(195, 205, 210), col(195, 205, 210));

    if (loco) drawLocomotive(dl, xf, s, cfg);
    else drawMill(dl, xf, s, cfg);

    spawnFromFlows(s, cfg, dt);
    const float wind = loco ? static_cast<float>(-s.speed) - 0.6f : -0.5f;
    updateParticles(dt, wind);
    drawParticles(dl, xf, Kind::Smoke, s);
    drawParticles(dl, xf, Kind::Steam, s);
    drawParticles(dl, xf, Kind::Spark, s);

    if (showInset) {
        const float iw = std::min(330.0f, size.x * 0.34f), ih = 118.0f;
        for (int i = 0; i < s.nCyl; ++i)
            drawCylinderInset(dl, ImVec2(p0.x + 8, p0.y + 8 + i * (ih + 6)), ImVec2(iw, ih), s, cfg, i);
    }
    dl->PopClipRect();
    ImGui::Dummy(size);
}

// ---------------------------------------------------------------------------
void EngineView::drawLocomotive(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg) {
    const double pMax = s.safetySetAbs * 1.05;
    // ---- anchors ----
    const float bcY = 2.55f, bR = 0.80f;               // barrel centre / radius
    const float bx0 = 6.9f, bx1 = 10.95f;              // barrel ends
    const float crownY = (bcY - bR) + static_cast<float>(cfg.boiler.crownSheetLevel) * 2.0f * bR;
    const float waterY = (bcY - bR) + static_cast<float>(s.levelApparent) * 2.0f * bR;
    chimneyX_ = 11.75f; chimneyTop_ = 4.15f;
    smokeX_ = chimneyX_; smokeTop_ = chimneyTop_;
    safetyX_ = 6.25f; safetyY_ = 3.78f;
    whistleX_ = 5.25f; whistleY_ = 3.95f;
    fireX0_ = 5.18f; fireX1_ = 6.72f; fireY0_ = 1.22f; fireY1_ = crownY;
    waterX0_ = 5.02f; waterX1_ = bx1; waterY0_ = 1.0f; waterTop_ = waterY;
    heatX0_ = 5.1f; heatX1_ = bx1 - 0.2f; heatY0_ = 1.85f; heatY1_ = crownY;

    // ---- ground, track (scrolling with the distance travelled) ----
    const ImVec2 g0 = xf.P(-1.0f, 0.0f);
    dl->AddRectFilled(ImVec2(g0.x - 2000, g0.y), ImVec2(g0.x + 4000, g0.y + 2000), col(92, 84, 70));
    const float dist = static_cast<float>(s.distance);
    // distant telegraph poles (parallax)
    for (int i = -1; i < 4; ++i) {
        const float px = i * 6.0f - std::fmod(dist * 0.35f, 6.0f);
        dl->AddLine(xf.P(px, 0.3f), xf.P(px, 4.6f), col(80, 70, 60, 150), 2.0f);
        dl->AddLine(xf.P(px - 0.4f, 4.3f), xf.P(px + 0.4f, 4.3f), col(80, 70, 60, 150), 2.0f);
    }
    for (int i = -2; i < 22; ++i) {
        const float sx = i * 0.7f - std::fmod(dist, 0.7f);
        rectM(dl, xf.P(sx - 0.13f, -0.05f), xf.P(sx + 0.13f, -0.2f), col(70, 52, 36));
    }
    dl->AddLine(xf.P(-1.0f, -0.02f), xf.P(14.0f, -0.02f), col(150, 150, 155), std::max(2.0f, xf.L(0.06f)));

    const double theta = s.crank;
    const float wheelAng = static_cast<float>(-theta);           // forward = clockwise on screen
    const float rc = static_cast<float>(cfg.cylinder.stroke * 0.5);
    const float Lrod = static_cast<float>(cfg.cylinder.rodLength);
    const float drivers[3] = {5.6f, 7.4f, 9.2f};
    const float wR = static_cast<float>(cfg.loco.wheelRadius), wY = wR;
    const float ph1 = static_cast<float>(cfg.cylinderPhases.size() > 1 ? cfg.cylinderPhases[1] : 0.0);

    // ---- far-side motion (behind the wheels) ----
    {
        const float a = wheelAng - ph1;
        ImVec2 pins[3];
        for (int i = 0; i < 3; ++i) pins[i] = xf.P(drivers[i] + rc * std::cos(a), wY + rc * std::sin(a));
        dl->AddLine(pins[0], pins[2], col(60, 60, 64), xf.L(0.09f));
        const float xc = drivers[1] + rc * std::cos(a) + std::sqrt(Lrod * Lrod - (rc * std::sin(a)) * (rc * std::sin(a)));
        dl->AddLine(pins[1], xf.P(static_cast<float>(xc), wY), col(60, 60, 64), xf.L(0.08f));
    }

    // ---- tender ----
    rectM(dl, xf.P(0.2f, 0.95f), xf.P(3.75f, 2.65f), col(45, 70, 50), col(20, 30, 22), 2.0f, 3.0f);
    dl->AddTriangleFilled(xf.P(0.5f, 2.65f), xf.P(3.4f, 2.65f), xf.P(1.9f, 3.05f), col(25, 25, 25));
    for (float tx : {0.9f, 2.0f, 3.1f}) drawWheel(dl, xf, tx, 0.5f, 0.5f, wheelAng * (wR / 0.5f), 8, col(70, 70, 75));

    // ---- footplate & frames ----
    rectM(dl, xf.P(3.8f, 1.38f), xf.P(12.45f, 1.5f), col(30, 30, 34));
    rectM(dl, xf.P(12.3f, 0.9f), xf.P(12.5f, 1.5f), col(160, 30, 30));          // buffer beam

    // ---- boiler: water, steam space, tubes, firebox ----
    const ImU32 steamCol = pressureColor(s.pBoiler, pMax, 0.45f);
    const ImU32 waterCol = col(40, 95, 175, 235);
    // firebox outer wrapper water space
    rectM(dl, xf.P(5.0f, 1.0f), xf.P(6.9f, 3.4f), steamCol);
    rectM(dl, xf.P(5.0f, 1.0f), xf.P(6.9f, std::min(3.4f, waterY)), waterCol);
    // barrel
    rectM(dl, xf.P(bx0, bcY - bR), xf.P(bx1, bcY + bR), steamCol);
    rectM(dl, xf.P(bx0, bcY - bR), xf.P(bx1, std::min(bcY + bR, waterY)), waterCol);
    // water surface ripple
    {
        const float amp = 0.012f + 0.02f * static_cast<float>(std::min(1.0, std::max(0.0, s.steamGen) / 2.0));
        ImVec2 prev = xf.P(5.0f, waterY);
        for (float x = 5.0f; x <= bx1; x += 0.1f) {
            const ImVec2 pt = xf.P(x, waterY + amp * std::sin(x * 7.0f + time_ * 6.0f) + amp * 0.5f * std::sin(x * 13.0f - time_ * 9.0f));
            dl->AddLine(prev, pt, col(170, 210, 255, 220), 1.5f);
            prev = pt;
        }
    }
    // fire tubes (hot gas colour)
    const ImVec4 gasC = blackbody(s.gasTemp * 0.75);
    for (int i = 0; i < 6; ++i) {
        const float ty = 1.88f + i * 0.12f;
        if (ty > crownY - 0.05f) break;
        dl->AddRectFilledMultiColor(xf.P(6.72f, ty + 0.035f), xf.P(bx1, ty - 0.035f),
                                    fromVec(gasC, 0.9f), fromVec(blackbody(s.stackTemp), 0.6f),
                                    fromVec(blackbody(s.stackTemp), 0.6f), fromVec(gasC, 0.9f));
    }
    // inner firebox (fire space)
    rectM(dl, xf.P(fireX0_, fireY0_), xf.P(fireX1_, fireY1_), col(20, 10, 8), col(110, 80, 60), 2.0f);
    {
        // glow
        const ImVec4 bb = blackbody(s.gasTemp);
        const float glow = static_cast<float>(std::clamp(s.heatRelease / 6e6, 0.05, 1.0));
        rectM(dl, xf.P(fireX0_, fireY0_), xf.P(fireX1_, fireY1_), fromVec(bb, 0.35f * glow));
        // coal bed
        const float bedH = std::min(0.45f, static_cast<float>(s.bedMass / 500.0) * 0.9f + 0.05f);
        dl->AddRectFilledMultiColor(xf.P(fireX0_, fireY0_ + bedH), xf.P(fireX1_, fireY0_),
                                    fromVec(bb, 0.95f), fromVec(bb, 0.95f), col(40, 15, 5), col(40, 15, 5));
        // brick arch
        dl->AddLine(xf.P(fireX1_, fireY0_ + 0.6f), xf.P(fireX0_ + 0.5f, fireY0_ + 0.85f), col(150, 70, 40), xf.L(0.07f));
        dl->PushClipRect(xf.P(fireX0_, fireY1_), xf.P(fireX1_, fireY0_), true);
        drawParticles(dl, xf, Kind::Flame, s);
        dl->PopClipRect();
    }
    // bubbles
    dl->PushClipRect(xf.P(5.0f, waterY), xf.P(bx1, 1.0f), true);
    drawParticles(dl, xf, Kind::Bubble, s);
    dl->PopClipRect();
    {
        // injector under the cab -> delivery pipe -> clack valve on the barrel
        const ImVec2 feed[] = {{4.7f, 1.2f}, {4.7f, 1.55f}, {7.9f, 1.55f}, {7.9f, 1.95f}};
        drawFeed(dl, xf, s, feed, 4);
        if (showLabels && s.injectorFeed > 0) label(dl, xf.P(8.0f, 2.2f), "feedwater in", col(190, 225, 255));
    }
    // shell outlines (cutaway)
    const ImU32 shell = col(25, 28, 34);
    dl->AddRect(xf.P(bx0, bcY + bR), xf.P(bx1, bcY - bR), shell, 0, 0, xf.L(0.05f));
    dl->AddRect(xf.P(5.0f, 3.4f), xf.P(6.9f, 1.0f), shell, 0, 0, xf.L(0.05f));
    // smokebox
    rectM(dl, xf.P(bx1, bcY - 0.85f), xf.P(12.3f, bcY + 0.85f), col(30, 30, 33), shell, 2.0f);
    // blast pipe & jet into the chimney
    rectM(dl, xf.P(chimneyX_ - 0.07f, 1.7f), xf.P(chimneyX_ + 0.07f, 2.4f), pressureColor(s.pExhaust, 2.5e5));
    {
        const float jetA = static_cast<float>(std::clamp(s.exhaustFlow / 3.0, 0.0, 1.0));
        dl->AddTriangleFilled(xf.P(chimneyX_ - 0.06f, 2.4f), xf.P(chimneyX_ + 0.06f, 2.4f),
                              xf.P(chimneyX_ + 0.2f, 3.4f), col(240, 240, 245, static_cast<int>(200 * jetA)));
        dl->AddTriangleFilled(xf.P(chimneyX_ - 0.06f, 2.4f), xf.P(chimneyX_ + 0.2f, 3.4f),
                              xf.P(chimneyX_ - 0.2f, 3.4f), col(240, 240, 245, static_cast<int>(200 * jetA)));
    }
    // chimney, dome, safety valve, whistle
    rectM(dl, xf.P(chimneyX_ - 0.22f, 3.35f), xf.P(chimneyX_ + 0.22f, chimneyTop_ - 0.08f), col(30, 30, 33));
    rectM(dl, xf.P(chimneyX_ - 0.28f, chimneyTop_ - 0.1f), xf.P(chimneyX_ + 0.28f, chimneyTop_), col(30, 30, 33));
    dl->AddRectFilled(xf.P(8.25f, 3.75f), xf.P(8.95f, 3.3f), col(150, 120, 60), xf.L(0.25f));
    rectM(dl, xf.P(safetyX_ - 0.08f, 3.4f), xf.P(safetyX_ + 0.08f, safetyY_), s.safetyOpen ? col(255, 200, 80) : col(170, 140, 70));
    rectM(dl, xf.P(whistleX_ - 0.05f, 3.4f), xf.P(whistleX_ + 0.05f, whistleY_), s.controls.whistle > 0.01f ? col(255, 220, 120) : col(180, 150, 70));
    // cab
    rectM(dl, xf.P(3.85f, 1.5f), xf.P(5.0f, 3.95f), col(45, 70, 50, 235), col(20, 30, 22), 2.0f);
    rectM(dl, xf.P(3.7f, 3.95f), xf.P(5.2f, 4.08f), col(30, 40, 32));
    rectM(dl, xf.P(4.15f, 2.9f), xf.P(4.75f, 3.55f), col(170, 190, 200, 200));
    {
        // firehole glow on the backhead
        const ImVec4 bb = blackbody(s.gasTemp);
        dl->AddCircleFilled(xf.P(5.0f, 1.8f), xf.L(0.15f), fromVec(bb, 0.8f));
    }

    // ---- driving wheels ----
    for (float dx : drivers) drawWheel(dl, xf, dx, wY, wR, wheelAng, 14, col(70, 70, 76));
    // balance weights
    for (float dx : drivers) {
        const float a = wheelAng + kPiF;
        dl->AddCircleFilled(xf.P(dx + 0.45f * wR * std::cos(a), wY + 0.45f * wR * std::sin(a)), xf.L(0.18f), col(60, 60, 64));
    }

    // ---- near-side cylinder & motion ----
    const CylinderSnap& c0 = s.cyl[0];
    const float a0 = wheelAng;
    const float xCross = drivers[1] + rc * std::cos(a0) + std::sqrt(Lrod * Lrod - (rc * std::sin(a0)) * (rc * std::sin(a0)));
    const float pistonRod = 1.25f;
    const float xPiston = xCross + pistonRod;
    const float cylIn0 = drivers[1] + Lrod - rc + pistonRod - 0.06f - 0.05f;
    const float cylIn1 = drivers[1] + Lrod + rc + pistonRod + 0.06f + 0.05f;
    const float cyR = 0.28f;
    drainFrontX_ = cylIn1 - 0.05f; drainRearX_ = cylIn0 + 0.05f; drainY_ = wY - cyR - 0.05f;
    // steam pipe from smokebox to steam chest (pressure coloured)
    dl->AddLine(xf.P(bx1 + 0.3f, bcY + 0.4f), xf.P(cylIn0 + 0.4f, wY + cyR + 0.3f), pressureColor(s.pChest, pMax), xf.L(0.09f));
    // exhaust passage to the blast pipe
    dl->AddLine(xf.P((cylIn0 + cylIn1) * 0.5f, wY + cyR + 0.1f), xf.P(chimneyX_, 1.72f), pressureColor(s.pExhaust, 2.5e5), xf.L(0.08f));
    // cylinder body
    rectM(dl, xf.P(cylIn0 - 0.08f, wY - cyR - 0.06f), xf.P(cylIn1 + 0.08f, wY + cyR + 0.06f), col(40, 40, 46), 0, 0, 3.0f);
    rectM(dl, xf.P(cylIn0, wY - cyR), xf.P(xPiston - 0.06f, wY + cyR), pressureColor(c0.pCrank, pMax));
    rectM(dl, xf.P(xPiston + 0.06f, wY - cyR), xf.P(cylIn1, wY + cyR), pressureColor(c0.pHead, pMax));
    rectM(dl, xf.P(xPiston - 0.06f, wY - cyR), xf.P(xPiston + 0.06f, wY + cyR), col(150, 150, 160));
    // steam chest + slide valve (travel exaggerated x2.5)
    const float chY0 = wY + cyR + 0.06f, chY1 = chY0 + 0.32f;
    rectM(dl, xf.P(cylIn0 + 0.05f, chY0), xf.P(cylIn1 - 0.05f, chY1), pressureColor(s.pChest, pMax), col(40, 40, 46), 2.0f);
    const float vMid = (cylIn0 + cylIn1) * 0.5f - static_cast<float>(c0.valve) * 2.5f;
    rectM(dl, xf.P(vMid - 0.22f, chY0), xf.P(vMid + 0.22f, chY0 + 0.16f), col(190, 150, 70), col(90, 70, 30), 1.5f);
    // piston rod, crosshead, connecting rod, coupling rod
    dl->AddLine(xf.P(xCross, wY), xf.P(xPiston, wY), col(200, 200, 210), xf.L(0.06f));
    rectM(dl, xf.P(xCross - 0.12f, wY - 0.1f), xf.P(xCross + 0.12f, wY + 0.1f), col(170, 170, 180));
    dl->AddLine(xf.P(xCross - 0.6f, wY + 0.16f), xf.P(cylIn0 - 0.1f, wY + 0.16f), col(110, 110, 120), 2.0f); // slide bars
    dl->AddLine(xf.P(xCross - 0.6f, wY - 0.16f), xf.P(cylIn0 - 0.1f, wY - 0.16f), col(110, 110, 120), 2.0f);
    ImVec2 pins[3];
    for (int i = 0; i < 3; ++i) pins[i] = xf.P(drivers[i] + rc * std::cos(a0), wY + rc * std::sin(a0));
    dl->AddLine(pins[0], pins[2], col(185, 185, 195), xf.L(0.1f));
    dl->AddLine(pins[1], xf.P(xCross, wY), col(205, 205, 215), xf.L(0.09f));
    for (auto& p : pins) dl->AddCircleFilled(p, xf.L(0.06f), col(230, 230, 235));
    // valve gear eccentric rod (simplified)
    dl->AddLine(xf.P(drivers[1] + 0.12f * std::cos(a0 + 1.6f), wY + 0.12f * std::sin(a0 + 1.6f)),
                xf.P(vMid - 0.5f, chY0 + 0.08f), col(140, 140, 150), 1.5f);

    if (showLabels) {
        char b[64];
        std::snprintf(b, sizeof b, "Steam %.1f bar", (s.pBoiler - kPatm) / 1e5);
        label(dl, xf.P(8.0f, bcY + bR - 0.05f), b);
        label(dl, xf.P(7.3f, std::min(waterY, bcY + 0.3f) - 0.15f), "Water");
        label(dl, xf.P(fireX0_ + 0.05f, fireY1_ - 0.05f), "Firebox");
        std::snprintf(b, sizeof b, "%.0f C", s.gasTemp - 273.15);
        label(dl, xf.P(fireX0_ + 0.05f, fireY1_ - 0.30f), b, col(255, 210, 160));
        label(dl, xf.P(bx1 + 0.08f, bcY + 0.75f), "Smokebox");
        label(dl, xf.P(cylIn0 - 0.2f, wY - cyR - 0.12f), "Cylinder");
        std::snprintf(b, sizeof b, "%.0f km/h", std::abs(s.speed * 3.6));
        label(dl, xf.P(5.6f, 5.2f), b, col(255, 255, 255, 230));
    }
}

// ---------------------------------------------------------------------------
void EngineView::drawMill(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg) {
    const double pMax = s.safetySetAbs * 1.05;
    const float bcY = 1.9f, bR = static_cast<float>(cfg.boiler.barrelRadius);
    const float bx0 = 0.5f, bx1 = 8.5f;
    const float crownY = (bcY - bR) + static_cast<float>(cfg.boiler.crownSheetLevel) * 2.0f * bR;
    const float flueR = 0.42f, flueY = crownY - flueR;
    const float waterY = (bcY - bR) + static_cast<float>(s.levelApparent) * 2.0f * bR;
    chimneyX_ = 9.8f; chimneyTop_ = 9.4f;
    smokeX_ = chimneyX_; smokeTop_ = chimneyTop_;
    safetyX_ = 3.0f; safetyY_ = bcY + bR + 0.4f;
    whistleX_ = 5.2f; whistleY_ = bcY + bR + 0.55f;
    fireX0_ = 0.65f; fireX1_ = 2.6f; fireY0_ = flueY - flueR + 0.1f; fireY1_ = crownY;
    waterX0_ = bx0; waterX1_ = bx1; waterY0_ = bcY - bR; waterTop_ = waterY;
    heatX0_ = 0.6f; heatX1_ = 6.0f; heatY0_ = crownY - 0.05f; heatY1_ = crownY + 0.15f;

    // ground, flywheel pit, floor
    const ImVec2 g0 = xf.P(-2.0f, 0.0f);
    dl->AddRectFilled(ImVec2(g0.x - 2000, g0.y), ImVec2(g0.x + 4000, g0.y + 2000), col(95, 85, 72));
    rectM(dl, xf.P(9.9f, 0.0f), xf.P(16.1f, -2.1f), col(55, 50, 45));
    // engine house (translucent)
    rectM(dl, xf.P(11.0f, 0.0f), xf.P(19.6f, 6.2f), col(150, 110, 90, 60), col(120, 80, 60, 200), 2.0f);
    dl->AddTriangleFilled(xf.P(10.6f, 6.2f), xf.P(20.0f, 6.2f), xf.P(15.3f, 7.3f), col(90, 70, 70, 150));

    // brick setting and chimney
    rectM(dl, xf.P(0.2f, 0.0f), xf.P(8.8f, bcY + 0.2f), col(140, 70, 50), col(90, 45, 35), 2.0f);
    rectM(dl, xf.P(9.3f, 0.0f), xf.P(10.3f, chimneyTop_), col(150, 75, 55), col(90, 45, 35), 2.0f);
    for (float y = 0.3f; y < chimneyTop_; y += 0.3f) dl->AddLine(xf.P(9.3f, y), xf.P(10.3f, y), col(110, 55, 40), 1.0f);
    // flue gases from boiler to chimney (colour by stack temperature)
    rectM(dl, xf.P(8.5f, 0.3f), xf.P(9.3f, 0.9f), fromVec(blackbody(s.stackTemp + 250.0), 0.7f));

    // boiler shell: steam space + water
    const ImU32 steamCol = pressureColor(s.pBoiler, pMax, 0.45f);
    dl->AddRectFilled(xf.P(bx0, bcY + bR), xf.P(bx1, bcY - bR), steamCol, xf.L(0.3f));
    rectM(dl, xf.P(bx0, bcY - bR), xf.P(bx1, std::min(bcY + bR, waterY)), col(40, 95, 175, 235));
    {
        const float amp = 0.012f + 0.02f * static_cast<float>(std::min(1.0, std::max(0.0, s.steamGen) / 1.0));
        ImVec2 prev = xf.P(bx0, waterY);
        for (float x = bx0; x <= bx1; x += 0.15f) {
            const ImVec2 pt = xf.P(x, waterY + amp * std::sin(x * 5.0f + time_ * 5.0f));
            dl->AddLine(prev, pt, col(170, 210, 255, 220), 1.5f);
            prev = pt;
        }
    }
    // furnace flue with fire at the front and hot gas along it
    const ImVec4 bb = blackbody(s.gasTemp);
    dl->AddRectFilledMultiColor(xf.P(bx0, flueY + flueR), xf.P(bx1, flueY - flueR), fromVec(bb, 0.95f),
                                fromVec(blackbody(s.stackTemp + 300.0), 0.8f), fromVec(blackbody(s.stackTemp + 300.0), 0.8f),
                                fromVec(bb, 0.95f));
    rectM(dl, xf.P(fireX0_, fireY0_), xf.P(fireX1_, fireY1_), col(20, 10, 8, 170));
    {
        const float bedH = std::min(0.3f, static_cast<float>(s.bedMass / 500.0) * 0.8f + 0.04f);
        dl->AddRectFilledMultiColor(xf.P(fireX0_, fireY0_ + bedH), xf.P(fireX1_, fireY0_), fromVec(bb, 0.95f),
                                    fromVec(bb, 0.95f), col(40, 15, 5), col(40, 15, 5));
        dl->PushClipRect(xf.P(fireX0_, fireY1_), xf.P(bx1, fireY0_), true);
        drawParticles(dl, xf, Kind::Flame, s);
        dl->PopClipRect();
    }
    dl->AddRect(xf.P(bx0, flueY + flueR), xf.P(bx1, flueY - flueR), col(30, 30, 30), 0, 0, 2.0f);
    dl->PushClipRect(xf.P(bx0, waterY), xf.P(bx1, bcY - bR), true);
    drawParticles(dl, xf, Kind::Bubble, s);
    dl->PopClipRect();
    {
        // feed pump -> pipe -> into the boiler front end below the water line
        const ImVec2 feed[] = {{-0.4f, 0.2f}, {-0.4f, 2.1f}, {0.9f, 2.1f}};
        drawFeed(dl, xf, s, feed, 3);
        if (showLabels && s.injectorFeed > 0) label(dl, xf.P(-0.5f, 2.6f), "feedwater", col(190, 225, 255));
    }
    dl->AddRect(xf.P(bx0, bcY + bR), xf.P(bx1, bcY - bR), col(25, 28, 34), xf.L(0.3f), 0, xf.L(0.05f));
    // safety valve + whistle
    rectM(dl, xf.P(safetyX_ - 0.1f, bcY + bR), xf.P(safetyX_ + 0.1f, safetyY_), s.safetyOpen ? col(255, 200, 80) : col(170, 140, 70));
    rectM(dl, xf.P(whistleX_ - 0.07f, bcY + bR), xf.P(whistleX_ + 0.07f, whistleY_), s.controls.whistle > 0.01f ? col(255, 220, 120) : col(180, 150, 70));

    // ---- engine ----
    const float crankX = 13.0f, crankY = 1.3f;
    const float rc = static_cast<float>(cfg.cylinder.stroke * 0.5), Lrod = static_cast<float>(cfg.cylinder.rodLength);
    const float a = static_cast<float>(-s.crank);
    const float xCross = crankX + rc * std::cos(a) + std::sqrt(Lrod * Lrod - (rc * std::sin(a)) * (rc * std::sin(a)));
    const float pistonRod = 1.5f;
    const float xPiston = xCross + pistonRod;
    const float cylIn0 = crankX + Lrod - rc + pistonRod - 0.06f - 0.05f;
    const float cylIn1 = crankX + Lrod + rc + pistonRod + 0.06f + 0.05f;
    const float cyR = 0.32f;
    drainFrontX_ = cylIn1 - 0.05f; drainRearX_ = cylIn0 + 0.05f; drainY_ = crankY - cyR - 0.05f;
    const CylinderSnap& c0 = s.cyl[0];

    // steam main from boiler to engine
    const ImU32 mainCol = pressureColor(s.pChest, pMax);
    const float chY0 = crankY + cyR + 0.06f, chY1 = chY0 + 0.36f;
    dl->AddLine(xf.P(6.5f, bcY + bR), xf.P(6.5f, 4.4f), pressureColor(s.pBoiler, pMax), xf.L(0.14f));
    dl->AddLine(xf.P(6.5f, 4.4f), xf.P(11.8f, 4.4f), pressureColor(s.pBoiler, pMax), xf.L(0.14f));
    dl->AddLine(xf.P(11.8f, 4.4f), xf.P(16.9f, 4.4f), mainCol, xf.L(0.14f));   // after stop valve / governor valve
    dl->AddLine(xf.P(16.9f, 4.4f), xf.P(16.9f, chY1), mainCol, xf.L(0.14f));
    dl->AddCircleFilled(xf.P(11.8f, 4.4f), xf.L(0.18f), col(150, 120, 60));

    // flywheel (in the pit) + rope drive
    const float fwR = 2.8f;
    drawWheel(dl, xf, crankX, crankY, fwR, a, 8, col(80, 80, 88));
    for (int i = 0; i < 4; ++i) {
        const float off = -0.3f + i * 0.2f;
        const ImVec2 r0 = xf.P(crankX + off, crankY + fwR), r1 = xf.P(11.3f + off * 0.5f, 9.6f);
        dl->AddLine(r0, r1, col(200, 190, 160, 160), 1.5f);
        // moving dashes to show rope travel
        const float travel = std::fmod(static_cast<float>(s.crank) * fwR * 0.25f + i * 0.13f, 1.0f);
        for (float t = travel * 0.2f; t < 1.0f; t += 0.2f) {
            const ImVec2 q(r0.x + (r1.x - r0.x) * t, r0.y + (r1.y - r0.y) * t);
            dl->AddCircleFilled(q, 1.8f, col(120, 110, 90));
        }
    }
    // engine bed
    rectM(dl, xf.P(12.3f, 0.0f), xf.P(18.2f, 0.85f), col(110, 100, 90), col(70, 60, 50), 1.5f);
    // cylinder
    rectM(dl, xf.P(cylIn0 - 0.08f, crankY - cyR - 0.07f), xf.P(cylIn1 + 0.08f, crankY + cyR + 0.07f), col(40, 40, 46));
    rectM(dl, xf.P(cylIn0, crankY - cyR), xf.P(xPiston - 0.06f, crankY + cyR), pressureColor(c0.pCrank, pMax));
    rectM(dl, xf.P(xPiston + 0.06f, crankY - cyR), xf.P(cylIn1, crankY + cyR), pressureColor(c0.pHead, pMax));
    rectM(dl, xf.P(xPiston - 0.06f, crankY - cyR), xf.P(xPiston + 0.06f, crankY + cyR), col(150, 150, 160));
    rectM(dl, xf.P(cylIn0 + 0.05f, chY0), xf.P(cylIn1 - 0.05f, chY1), pressureColor(s.pChest, pMax), col(40, 40, 46), 2.0f);
    const float vMid = (cylIn0 + cylIn1) * 0.5f - static_cast<float>(c0.valve) * 3.0f;
    rectM(dl, xf.P(vMid - 0.22f, chY0), xf.P(vMid + 0.22f, chY0 + 0.17f), col(190, 150, 70), col(90, 70, 30), 1.5f);
    // exhaust pipe up through the roof
    const float exX = cylIn1 + 0.35f;
    dl->AddLine(xf.P((cylIn0 + cylIn1) * 0.5f, crankY - cyR - 0.05f), xf.P(exX, crankY - cyR - 0.05f), pressureColor(s.pExhaust, 2.5e5), xf.L(0.12f));
    dl->AddLine(xf.P(exX, crankY - cyR - 0.05f), xf.P(exX, 8.0f), pressureColor(s.pExhaust, 2.5e5), xf.L(0.18f));
    // motion
    dl->AddLine(xf.P(xCross, crankY), xf.P(xPiston, crankY), col(200, 200, 210), xf.L(0.07f));
    rectM(dl, xf.P(xCross - 0.15f, crankY - 0.12f), xf.P(xCross + 0.15f, crankY + 0.12f), col(170, 170, 180));
    dl->AddLine(xf.P(crankX + Lrod - rc - 0.2f, crankY + 0.18f), xf.P(cylIn0 - 0.1f, crankY + 0.18f), col(110, 110, 120), 2.0f);
    dl->AddLine(xf.P(crankX + Lrod - rc - 0.2f, crankY - 0.18f), xf.P(cylIn0 - 0.1f, crankY - 0.18f), col(110, 110, 120), 2.0f);
    const ImVec2 pin = xf.P(crankX + rc * std::cos(a), crankY + rc * std::sin(a));
    dl->AddLine(xf.P(crankX, crankY), pin, col(150, 150, 160), xf.L(0.18f));
    dl->AddLine(pin, xf.P(xCross, crankY), col(205, 205, 215), xf.L(0.11f));
    dl->AddCircleFilled(pin, xf.L(0.08f), col(230, 230, 235));

    // Watt governor
    govSpin_ += static_cast<float>(s.omega * cfg.stationary.governorRatio) * ImGui::GetIO().DeltaTime;
    const float gx = 15.6f, gTop = 3.3f, armL = 0.6f;
    const float phi = static_cast<float>(s.governorPhi);
    dl->AddLine(xf.P(gx, 0.85f), xf.P(gx, gTop + 0.2f), col(160, 140, 90), xf.L(0.05f));
    for (int side = -1; side <= 1; side += 2) {
        const float cs = std::cos(govSpin_) * static_cast<float>(side);
        const ImVec2 ball = xf.P(gx + armL * std::sin(phi) * cs, gTop - armL * std::cos(phi));
        dl->AddLine(xf.P(gx, gTop), ball, col(180, 160, 100), 2.0f);
        dl->AddLine(ball, xf.P(gx, gTop - 2.0f * armL * std::cos(phi) * 0.75f), col(140, 120, 80), 1.2f);
        dl->AddCircleFilled(ball, xf.L(0.11f) * (1.0f + 0.15f * std::sin(govSpin_) * static_cast<float>(side)), col(200, 170, 80));
    }
    // linkage from governor sleeve to the throttle valve on the steam main
    dl->AddLine(xf.P(gx, gTop - 2.0f * armL * std::cos(phi) * 0.75f), xf.P(11.8f, 4.2f), col(120, 100, 70), 1.0f);

    if (showLabels) {
        char b[64];
        std::snprintf(b, sizeof b, "Steam %.1f bar", (s.pBoiler - kPatm) / 1e5);
        label(dl, xf.P(2.0f, bcY + bR - 0.1f), b);
        label(dl, xf.P(5.8f, std::min(waterY, bcY + 0.4f) - 0.12f), "Water");
        label(dl, xf.P(fireX0_ + 0.1f, crownY + 0.05f + 0.3f), "Furnace flue", col(255, 220, 180));
        std::snprintf(b, sizeof b, "%.0f rpm", s.rpm);
        label(dl, xf.P(12.0f, 5.6f), b);
        label(dl, xf.P(gx + 0.3f, gTop + 0.25f), "Governor");
        label(dl, xf.P(11.2f, 4.75f), "Throttle valve");
        label(dl, xf.P(exX + 0.15f, 7.8f), "Exhaust");
    }
    // the exhaust puffs leave the exhaust pipe; smoke leaves the chimney
    chimneyX_ = exX; chimneyTop_ = 8.0f;
}

// ---------------------------------------------------------------------------
void EngineView::drawCylinderInset(ImDrawList* dl, ImVec2 p0, ImVec2 size, const Snapshot& s,
                                   const EngineConfig& cfg, int cyl) {
    const CylinderSnap& c = s.cyl[cyl];
    const double pMax = s.safetySetAbs * 1.05;
    const ValveGearConfig& vg = cfg.cylinder.valve;
    const ImVec2 p1(p0.x + size.x, p0.y + size.y);
    dl->AddRectFilled(p0, p1, col(15, 18, 24, 225), 6.0f);
    dl->AddRect(p0, p1, col(255, 255, 255, 60), 6.0f);

    const float m = 10.0f;
    const float cx0 = p0.x + m + 26.0f, cx1 = p1.x - m - 6.0f;
    const float cyT = p0.y + size.y * 0.55f, cyB = p1.y - 12.0f;
    const float stroke = static_cast<float>(cfg.cylinder.stroke);
    const float pist = 10.0f;
    const float inner = (cx1 - cx0) - pist;
    // piston: x measured from head-end (right) dead centre
    const float xp = cx1 - pist * 0.5f - static_cast<float>(c.piston / stroke) * inner * 0.9f - inner * 0.05f;
    dl->AddRectFilled(ImVec2(cx0, cyT), ImVec2(xp - pist * 0.5f, cyB), pressureColor(c.pCrank, pMax));
    dl->AddRectFilled(ImVec2(xp + pist * 0.5f, cyT), ImVec2(cx1, cyB), pressureColor(c.pHead, pMax));
    dl->AddRectFilled(ImVec2(xp - pist * 0.5f, cyT), ImVec2(xp + pist * 0.5f, cyB), col(160, 160, 170));
    dl->AddLine(ImVec2(p0.x + m, (cyT + cyB) * 0.5f), ImVec2(xp, (cyT + cyB) * 0.5f), col(200, 200, 210), 3.0f);
    dl->AddRect(ImVec2(cx0, cyT), ImVec2(cx1, cyB), col(200, 200, 200, 120), 0, 0, 2.0f);

    // valve face: ports scaled
    const float k = std::min(420.0f, (cx1 - cx0) * 0.55f / static_cast<float>(2.0 * (vg.portWidth + vg.steamLap) + 0.05));
    const float cxm = (cx0 + cx1) * 0.5f;
    const float e = 0.022f * k, b = 0.010f * k, pw = static_cast<float>(vg.portWidth) * k, lap = static_cast<float>(vg.steamLap) * k;
    const float face = cyT - 16.0f;
    const float chestTop = p0.y + 18.0f;
    // chest
    dl->AddRectFilled(ImVec2(cxm - e / 2 - b - pw - lap - 34, chestTop), ImVec2(cxm + e / 2 + b + pw + lap + 34, face),
                      pressureColor(s.pChest, pMax));
    // ports: crank-end (left) and head-end (right) passages down to the cylinder ends, exhaust in the middle
    const ImU32 portC = pressureColor(c.pCrank, pMax), portH = pressureColor(c.pHead, pMax);
    dl->AddRectFilled(ImVec2(cxm - e / 2 - b - pw, face), ImVec2(cxm - e / 2 - b, face + 6), portC);
    dl->AddLine(ImVec2(cxm - e / 2 - b - pw * 0.5f, face + 6), ImVec2(cx0 + 4, cyT + 2), portC, std::max(3.0f, pw * 0.6f));
    dl->AddRectFilled(ImVec2(cxm + e / 2 + b, face), ImVec2(cxm + e / 2 + b + pw, face + 6), portH);
    dl->AddLine(ImVec2(cxm + e / 2 + b + pw * 0.5f, face + 6), ImVec2(cx1 - 4, cyT + 2), portH, std::max(3.0f, pw * 0.6f));
    const ImU32 exC = pressureColor(s.pExhaust, 2.5e5);
    dl->AddRectFilled(ImVec2(cxm - e / 2, face), ImVec2(cxm + e / 2, face + 14), exC);
    dl->AddText(ImVec2(cxm + e / 2 + 2, face + 4), col(220, 220, 220, 160), "exh");
    dl->AddLine(ImVec2(cx0 - 2, face), ImVec2(cx1 + 2, face), col(220, 220, 220, 120), 1.0f);
    // D slide valve: positive valve position moves it left (opens head-end port outer edge)
    const float shift = -static_cast<float>(c.valve) * k;
    const float outer = e / 2 + b + pw + lap, cav = e / 2 + b + static_cast<float>(vg.exhaustLap) * k;
    const ImVec2 v0(cxm - outer + shift, face - 20), v1(cxm + outer + shift, face);
    dl->AddRectFilled(v0, v1, col(190, 150, 70), 3.0f);
    dl->AddRectFilled(ImVec2(cxm - cav + shift, face - 10), ImVec2(cxm + cav + shift, face), exC);
    dl->AddRect(v0, v1, col(90, 70, 30), 3.0f);

    char buf[96];
    std::snprintf(buf, sizeof buf, "Cyl %d  crank %.1f  head %.1f  bar g", cyl + 1, (c.pCrank - kPatm) / 1e5, (c.pHead - kPatm) / 1e5);
    dl->AddText(ImVec2(p0.x + 8, p0.y + 3), col(230, 230, 230), buf);
    std::snprintf(buf, sizeof buf, "chest %.1f  exhaust %.2f", (s.pChest - kPatm) / 1e5, (s.pExhaust - kPatm) / 1e5);
    dl->AddText(ImVec2(p0.x + 8, p1.y - 14 - ImGui::GetTextLineHeight()), col(200, 200, 200, 0), buf);
}

} // namespace steam

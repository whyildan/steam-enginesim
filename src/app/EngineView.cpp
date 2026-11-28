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
using Xf = EngineView::Xf;

namespace {
constexpr size_t kMaxParticles = 3000;
constexpr float kPiF = 3.14159265f;

// ---- drawing-sheet palette -------------------------------------------------
const ImU32 kPaper     = IM_COL32(239, 231, 212, 255);
const ImU32 kPaperDark = IM_COL32(226, 216, 192, 255);
const ImU32 kInk       = IM_COL32(43, 38, 32, 255);
const ImU32 kInkSoft   = IM_COL32(43, 38, 32, 150);
const ImU32 kHatch     = IM_COL32(43, 38, 32, 85);
const ImU32 kBrick     = IM_COL32(205, 160, 128, 255);
const ImU32 kMetal     = IM_COL32(196, 192, 182, 255);
const ImU32 kConcrete  = IM_COL32(214, 206, 188, 255);
const ImU32 kWater     = IM_COL32(112, 158, 200, 230);
const ImU32 kCopper    = IM_COL32(190, 120, 70, 255);
const ImU32 kBrass     = IM_COL32(196, 160, 80, 255);

ImU32 fromVec(const ImVec4& v, float a) { return ImGui::ColorConvertFloat4ToU32(ImVec4(v.x, v.y, v.z, a)); }

// Pressure tint softened towards the paper so fluids read like a coloured drawing.
ImU32 fluid(double pAbs, double pMax, float alpha = 1.0f) {
    return ui::withAlpha(lerpColor(pressureColor(pAbs, pMax), kPaper, 0.3f), alpha);
}

ImU32 feedColor(double T) {
    const float t = static_cast<float>(std::clamp((T - 288.0) / 80.0, 0.0, 1.0));
    return lerpColor(kWater, IM_COL32(214, 132, 82, 255), t);
}

ImVec2 mn(ImVec2 a, ImVec2 b) { return ImVec2(std::min(a.x, b.x), std::min(a.y, b.y)); }
ImVec2 mx(ImVec2 a, ImVec2 b) { return ImVec2(std::max(a.x, b.x), std::max(a.y, b.y)); }

// 45 degree section hatching inside a screen rectangle.
void hatch(ImDrawList* dl, ImVec2 a, ImVec2 b, float spacing, ImU32 c, bool cross = false) {
    const ImVec2 lo = mn(a, b), hi = mx(a, b);
    dl->PushClipRect(lo, hi, true);
    const float h = hi.y - lo.y;
    for (float x = lo.x - h; x < hi.x; x += spacing) {
        dl->AddLine(ImVec2(x, hi.y), ImVec2(x + h, lo.y), c, 1.0f);
        if (cross) dl->AddLine(ImVec2(x, lo.y), ImVec2(x + h, hi.y), c, 1.0f);
    }
    dl->PopClipRect();
}

void box(ImDrawList* dl, const Xf& xf, float x0, float y0, float x1, float y1, ImU32 fill, float lw, ImU32 line = kInk, float round = 0) {
    const ImVec2 a = mn(xf.P(x0, y0), xf.P(x1, y1)), b = mx(xf.P(x0, y0), xf.P(x1, y1));
    if (fill) dl->AddRectFilled(a, b, fill, round);
    if (lw > 0) dl->AddRect(a, b, line, round, 0, lw);
}

// A sectioned solid: fill + hatch + ink outline.
void section(ImDrawList* dl, const Xf& xf, float x0, float y0, float x1, float y1, ImU32 fill, float lw, float spacing = 5.0f, bool cross = false) {
    box(dl, xf, x0, y0, x1, y1, fill, 0);
    hatch(dl, xf.P(x0, y0), xf.P(x1, y1), spacing, kHatch, cross);
    box(dl, xf, x0, y0, x1, y1, 0, lw);
}

// Brickwork: fill, courses and a light diagonal.
void brick(ImDrawList* dl, const Xf& xf, float x0, float y0, float x1, float y1, float lw) {
    box(dl, xf, x0, y0, x1, y1, kBrick, 0);
    const ImVec2 lo = mn(xf.P(x0, y0), xf.P(x1, y1)), hi = mx(xf.P(x0, y0), xf.P(x1, y1));
    dl->PushClipRect(lo, hi, true);
    const float course = std::max(3.0f, xf.L(0.15f));
    int row = 0;
    for (float y = hi.y; y > lo.y; y -= course, ++row) {
        dl->AddLine(ImVec2(lo.x, y), ImVec2(hi.x, y), IM_COL32(120, 80, 60, 90), 1.0f);
        const float brickW = course * 2.0f;
        for (float x = lo.x + (row % 2 ? brickW * 0.5f : 0.0f); x < hi.x; x += brickW)
            dl->AddLine(ImVec2(x, y), ImVec2(x, y - course), IM_COL32(120, 80, 60, 70), 1.0f);
    }
    dl->PopClipRect();
    box(dl, xf, x0, y0, x1, y1, 0, lw);
}

// Pipe: ink casing, fluid core, moving flow chevrons.
void pipe(ImDrawList* dl, const Xf& xf, const ImVec2* pts, int n, ImU32 fluidCol, float widthM, float flow, float t, float lw) {
    const float w = std::max(3.0f, xf.L(widthM));
    for (int i = 1; i < n; ++i) dl->AddLine(xf.P(pts[i - 1].x, pts[i - 1].y), xf.P(pts[i].x, pts[i].y), kInk, w + 2.0f * lw);
    for (int i = 0; i < n; ++i) dl->AddCircleFilled(xf.P(pts[i].x, pts[i].y), (w + 2.0f * lw) * 0.5f, kInk, 12);
    for (int i = 1; i < n; ++i) dl->AddLine(xf.P(pts[i - 1].x, pts[i - 1].y), xf.P(pts[i].x, pts[i].y), fluidCol, w);
    for (int i = 0; i < n; ++i) dl->AddCircleFilled(xf.P(pts[i].x, pts[i].y), w * 0.5f, fluidCol, 12);
    if (flow <= 0.0f) return;
    const float spacing = 0.6f;
    for (int i = 1; i < n; ++i) {
        const ImVec2 a = pts[i - 1], b = pts[i];
        const float len = std::hypot(b.x - a.x, b.y - a.y);
        if (len < 1e-3f) continue;
        const float ux = (b.x - a.x) / len, uy = (b.y - a.y) / len;
        for (float d = std::fmod(t * (0.4f + 1.2f * std::min(flow, 1.0f)), spacing); d < len; d += spacing) {
            const ImVec2 c = xf.P(a.x + ux * d, a.y + uy * d);
            const float k = w * 0.32f;
            // chevron pointing along the flow (screen y is flipped)
            const ImVec2 dir(ux, -uy), nrm(uy, ux);
            dl->AddLine(ImVec2(c.x - dir.x * k + nrm.x * k, c.y - dir.y * k + nrm.y * k), c, kInkSoft, 1.2f);
            dl->AddLine(ImVec2(c.x - dir.x * k - nrm.x * k, c.y - dir.y * k - nrm.y * k), c, kInkSoft, 1.2f);
        }
    }
}

// Standard globe/gate valve symbol: two triangles nose to nose.
void valveSymbol(ImDrawList* dl, const Xf& xf, float x, float y, float sz, bool vertical, ImU32 fill, float lw) {
    const ImVec2 c = xf.P(x, y);
    const float s = xf.L(sz);
    ImVec2 a1, a2, b1, b2;
    if (!vertical) { a1 = {c.x - s, c.y - s * 0.6f}; a2 = {c.x - s, c.y + s * 0.6f}; b1 = {c.x + s, c.y - s * 0.6f}; b2 = {c.x + s, c.y + s * 0.6f}; }
    else { a1 = {c.x - s * 0.6f, c.y - s}; a2 = {c.x + s * 0.6f, c.y - s}; b1 = {c.x - s * 0.6f, c.y + s}; b2 = {c.x + s * 0.6f, c.y + s}; }
    dl->AddTriangleFilled(a1, a2, c, fill);
    dl->AddTriangleFilled(b1, b2, c, fill);
    dl->AddTriangle(a1, a2, c, kInk, lw);
    dl->AddTriangle(b1, b2, c, kInk, lw);
    // stem + handwheel
    dl->AddLine(c, ImVec2(c.x, c.y - s * 1.6f), kInk, lw);
    dl->AddLine(ImVec2(c.x - s * 0.7f, c.y - s * 1.6f), ImVec2(c.x + s * 0.7f, c.y - s * 1.6f), kInk, lw * 1.5f);
}

void wheel(ImDrawList* dl, const Xf& xf, float cx, float cy, float r, float angle, int spokes, float rimM, float lw) {
    const ImVec2 c = xf.P(cx, cy);
    const float R = xf.L(r), rim = std::max(3.0f, xf.L(rimM));
    dl->AddCircleFilled(c, R, kMetal, 64);
    dl->AddCircleFilled(c, R - rim, kPaperDark, 64);
    for (int i = 0; i < spokes; ++i) {
        const float a = angle + 2.0f * kPiF * i / spokes;
        const ImVec2 e(c.x + std::cos(a) * (R - rim), c.y - std::sin(a) * (R - rim));
        dl->AddLine(c, e, kInk, std::max(lw, R * 0.045f) + 1.5f);
        dl->AddLine(c, e, kMetal, std::max(lw, R * 0.045f));
    }
    dl->AddCircle(c, R, kInk, 64, lw);
    dl->AddCircle(c, R - rim, kInk, 64, lw);
    dl->AddCircleFilled(c, R * 0.13f, kMetal, 24);
    dl->AddCircle(c, R * 0.13f, kInk, 24, lw);
    dl->AddCircleFilled(c, std::max(1.5f, R * 0.04f), kInk, 12);
}

void text(ImDrawList* dl, ImVec2 p, const char* s, ImU32 c = kInk, float size = 0.0f) {
    ImFont* f = ImGui::GetFont();
    dl->AddText(f, size > 0 ? size : ImGui::GetFontSize(), p, c, s);
}

float sliderX(float crankX, float rc, float L, float a) {
    return crankX + rc * std::cos(a) + std::sqrt(L * L - (rc * std::sin(a)) * (rc * std::sin(a)));
}

// Sectioned double-acting cylinder with its valve chest and D slide valve.
void cylinderSection(ImDrawList* dl, const Xf& xf, const CylinderSnap& c, double pChestSrc, double pMax,
                     float x0, float x1, float y, float r, float xPiston, float lw, float alpha) {
    const float wall = 0.07f;
    const ImU32 metal = ui::withAlpha(kMetal, alpha);
    // casing (sectioned walls and covers)
    section(dl, xf, x0 - wall, y + r, x1 + wall, y + r + wall, metal, lw * alpha, 4.0f);
    section(dl, xf, x0 - wall, y - r - wall, x1 + wall, y - r, metal, lw * alpha, 4.0f);
    section(dl, xf, x0 - wall, y - r, x0, y + r, metal, lw * alpha, 4.0f);
    section(dl, xf, x1, y - r, x1 + wall, y + r, metal, lw * alpha, 4.0f);
    // the two working spaces, tinted by their pressure
    box(dl, xf, x0, y - r, xPiston - 0.06f, y + r, fluid(c.pCrank, pMax, alpha), 0);
    box(dl, xf, xPiston + 0.06f, y - r, x1, y + r, fluid(c.pHead, pMax, alpha), 0);
    // piston
    section(dl, xf, xPiston - 0.06f, y - r, xPiston + 0.06f, y + r, metal, lw * alpha, 3.0f);
    // valve chest above, with the D valve (travel exaggerated x3 for visibility)
    const float cy0 = y + r + wall, cy1 = cy0 + 0.34f;
    box(dl, xf, x0 + 0.05f, cy0, x1 - 0.05f, cy1, fluid(pChestSrc, pMax, alpha), lw * alpha);
    const float vMid = (x0 + x1) * 0.5f - static_cast<float>(c.valve) * 3.0f;
    section(dl, xf, vMid - 0.2f, cy0, vMid + 0.2f, cy0 + 0.16f, ui::withAlpha(kBrass, alpha), lw * alpha, 3.0f);
}

void callout(ImDrawList* dl, const Xf& xf, int n, float ax, float ay, float bx, float by, float lw) {
    const ImVec2 a = xf.P(ax, ay), b = xf.P(bx, by);
    const float r = std::max(8.0f, ImGui::GetFontSize() * 0.75f);
    const ImVec2 d(a.x - b.x, a.y - b.y);
    const float len = std::max(1.0f, std::hypot(d.x, d.y));
    dl->AddLine(ImVec2(b.x + d.x / len * r, b.y + d.y / len * r), a, kInk, 1.0f);
    dl->AddCircleFilled(a, 2.2f, kInk, 8);
    dl->AddCircleFilled(b, r, kPaper, 20);
    dl->AddCircle(b, r, kInk, 20, lw);
    char buf[8];
    std::snprintf(buf, sizeof buf, "%d", n);
    const float fs = r * 1.15f;
    const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0.0f, buf);
    text(dl, ImVec2(b.x - ts.x * 0.5f, b.y - ts.y * 0.5f), buf, kInk, fs);
}
} // namespace

// ---------------------------------------------------------------------------
void EngineView::reset() {
    parts_.clear();
    haveLast_ = false;
    accBubble_ = accFlame_ = accSmoke_ = 0;
}

float EngineView::rnd() {
    rng_ = rng_ * 1664525u + 1013904223u;
    return static_cast<float>(rng_ >> 8) * (1.0f / 16777216.0f);
}

void EngineView::spawn(Kind k, float x, float y, float vx, float vy, float life, float size, float grow, float shade) {
    if (parts_.size() >= kMaxParticles) return;
    parts_.push_back({x, y, vx, vy, 0.0f, life, size, grow, k, shade});
}

void EngineView::spawnFromFlows(const Snapshot& s, float dt) {
    if (!haveLast_ || s.totalDrain < lastDrain_) {
        lastExhaust_ = s.totalExhaust; lastSafety_ = s.totalSafety;
        lastWhistle_ = s.totalWhistle; lastDrain_ = s.totalDrain;
        haveLast_ = true;
        return;
    }
    const int nEx = static_cast<int>(static_cast<float>(s.totalExhaust - lastExhaust_) * 120.0f + rnd());
    const float jet = static_cast<float>(s.exhaustJetVel);
    for (int i = 0; i < nEx; ++i)
        spawn(Kind::Steam, exhaustX_ + rnds() * 0.08f, exhaustTop_, rnds() * 0.5f,
              2.0f + std::min(jet * 0.05f, 9.0f) * (0.7f + 0.6f * rnd()), 2.2f + 1.2f * rnd(), 0.15f, 0.45f + 0.25f * rnd());
    accSmoke_ += static_cast<float>(s.burnRate) * dt * 200.0f;
    const float shade = static_cast<float>(std::clamp(0.55 + 0.25 * (s.airExcess - 1.0), 0.15, 0.8));
    while (accSmoke_ >= 1.0f) {
        accSmoke_ -= 1.0f;
        spawn(Kind::Smoke, smokeX_ + rnds() * 0.25f, smokeTop_, -0.3f + rnds() * 0.3f, 1.2f + rnd(), 4.5f + 2.0f * rnd(),
              0.3f, 0.5f + 0.25f * rnd(), shade);
    }
    const int nSv = static_cast<int>(static_cast<float>(s.totalSafety - lastSafety_) * 200.0f + rnd());
    for (int i = 0; i < nSv; ++i)
        spawn(Kind::Steam, safetyX_ + rnds() * 0.05f, safetyY_, rnds() * 1.2f, 8.0f + 5.0f * rnd(), 1.5f + rnd(), 0.07f, 0.8f);
    const int nWh = static_cast<int>(static_cast<float>(s.totalWhistle - lastWhistle_) * 800.0f + rnd());
    for (int i = 0; i < nWh; ++i)
        spawn(Kind::Steam, whistleX_ + rnds() * 0.04f, whistleY_, 0.3f + rnds() * 0.6f, 3.5f + 3.0f * rnd(), 1.3f + rnd(), 0.05f, 0.6f);
    const int nDr = static_cast<int>(static_cast<float>(s.totalDrain - lastDrain_) * 450.0f + rnd());
    for (int i = 0; i < nDr; ++i) {
        const bool front = rnd() < 0.5f;
        spawn(Kind::Steam, front ? drainFrontX_ : drainRearX_, drainY_, (front ? 1.0f : -1.0f) * (2.5f + 3.0f * rnd()),
              -0.4f + rnd() * 0.6f, 1.0f + 0.5f * rnd(), 0.05f, 0.6f);
    }
    accFlame_ = std::min(accFlame_ + static_cast<float>(s.heatRelease / 1.0e6) * dt * 40.0f, 30.0f);
    const float bedTop = fireY0_ + std::min(0.25f, static_cast<float>(s.bedMass / 500.0) * 0.6f + 0.04f);
    while (accFlame_ >= 1.0f) {
        accFlame_ -= 1.0f;
        spawn(Kind::Flame, fireX0_ + rnd() * (fireX1_ - fireX0_), bedTop, 0.6f + rnd() * 0.8f, 0.2f + 0.4f * rnd(),
              0.4f + 0.4f * rnd(), 0.08f + 0.08f * rnd(), -0.08f, 0.85f + 0.25f * rnd());
    }
    accBubble_ = std::min(accBubble_ + static_cast<float>(std::max(0.0, s.steamGen) * 30.0 + (s.heatToWater > 1e5 ? 3.0 : 0.0)) * dt, 40.0f);
    while (accBubble_ >= 1.0f) {
        accBubble_ -= 1.0f;
        spawn(Kind::Bubble, heatX0_ + rnd() * (heatX1_ - heatX0_), heatY0_ + rnd() * (heatY1_ - heatY0_), rnds() * 0.04f,
              0.4f + 0.4f * rnd(), 3.0f, 0.025f + 0.025f * rnd(), 0.004f);
    }
    lastExhaust_ = s.totalExhaust; lastSafety_ = s.totalSafety;
    lastWhistle_ = s.totalWhistle; lastDrain_ = s.totalDrain;
}

void EngineView::updateParticles(float dt) {
    const float wind = -0.4f;
    for (auto& p : parts_) {
        p.age += dt;
        switch (p.kind) {
            case Kind::Steam:
            case Kind::Smoke:
                p.vx = wind + (p.vx - wind) * std::exp(-0.9f * dt);
                p.vy = p.vy * std::exp(-1.4f * dt) + 0.8f * dt;
                p.size += p.grow * dt;
                break;
            case Kind::Flame:
                p.vy += 0.6f * dt;
                p.size = std::max(0.02f, p.size + p.grow * dt);
                break;
            case Kind::Bubble:
                p.vx += 0.3f * std::sin(p.age * 20.0f + p.shade * 10.0f) * dt;
                p.size += p.grow * dt;
                if (p.y >= waterTop_ - 0.01f || p.y < waterY0_ || p.x < waterX0_ || p.x > waterX1_) p.age = p.life;
                break;
        }
        p.x += p.vx * dt;
        p.y += p.vy * dt;
    }
    parts_.erase(std::remove_if(parts_.begin(), parts_.end(), [](const Particle& p) { return p.age >= p.life; }), parts_.end());
}

void EngineView::drawParticles(ImDrawList* dl, const Xf& xf, Kind which, const Snapshot& s) {
    for (const auto& p : parts_) {
        if (p.kind != which) continue;
        const float t = p.age / p.life;
        const ImVec2 c = xf.P(p.x, p.y);
        const float r = std::max(1.0f, xf.L(p.size));
        switch (p.kind) {
            case Kind::Steam: {
                const float a = std::pow(1.0f - t, 1.5f) * std::min(1.0f, p.age * 8.0f);
                dl->AddCircleFilled(c, r, IM_COL32(252, 250, 246, static_cast<int>(200 * a)), 16);
                dl->AddCircle(c, r, IM_COL32(43, 38, 32, static_cast<int>(45 * a)), 16, 1.0f);
                break;
            }
            case Kind::Smoke: {
                const int g = static_cast<int>(p.shade * 200);
                const float a = 0.5f * std::pow(1.0f - t, 1.3f);
                dl->AddCircleFilled(c, r, IM_COL32(g, g - 5, g - 12, static_cast<int>(255 * a)), 16);
                break;
            }
            case Kind::Flame: {
                const ImVec4 bb = blackbody(s.gasTemp * p.shade * (1.0 - 0.3 * t));
                dl->AddCircleFilled(c, r * 1.5f, fromVec(bb, 0.2f * (1.0f - t)), 12);
                dl->AddCircleFilled(c, r, fromVec(bb, 0.8f * (1.0f - t)), 12);
                break;
            }
            case Kind::Bubble:
                dl->AddCircle(c, r, IM_COL32(245, 250, 255, 220), 10, 1.0f);
                break;
        }
    }
}

// ---------------------------------------------------------------------------
void EngineView::draw(const Snapshot& s, const EngineConfig& cfg, ImVec2 size, float dt) {
    dt = std::clamp(dt, 0.0f, 0.05f);
    time_ += dt;
    flowAnim_ += dt;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + size.x, p0.y + size.y);
    // drawing sheet extents in metres
    const float x0 = -2.2f, x1 = 27.8f, y0 = -3.2f, y1 = 11.2f;
    const float sc = std::min(size.x / (x1 - x0), size.y / (y1 - y0));
    Xf xf;
    xf.s = sc;
    const float usedW = (x1 - x0) * sc, usedH = (y1 - y0) * sc;
    xf.origin = ImVec2(p0.x + (size.x - usedW) * 0.5f - x0 * sc, p0.y + (size.y - usedH) * 0.5f + y1 * sc);
    lw_ = std::clamp(sc * 0.05f, 1.0f, 2.2f);

    dl->PushClipRect(p0, p1, true);
    dl->AddRectFilled(p0, p1, kPaperDark);
    // sheet with a double border
    const ImVec2 s0 = xf.P(x0 + 0.1f, y1 - 0.1f), s1 = xf.P(x1 - 0.1f, y0 + 0.1f);
    dl->AddRectFilled(s0, s1, kPaper);
    dl->AddRect(s0, s1, kInk, 0, 0, lw_ * 1.5f);
    dl->AddRect(ImVec2(s0.x + 4, s0.y + 4), ImVec2(s1.x - 4, s1.y - 4), kInk, 0, 0, 1.0f);
    dl->PushClipRect(ImVec2(s0.x + 5, s0.y + 5), ImVec2(s1.x - 5, s1.y - 5), true);

    callouts_.clear();
    drawPlant(dl, xf, s, cfg);
    spawnFromFlows(s, dt);
    updateParticles(dt);
    drawParticles(dl, xf, Kind::Smoke, s);
    drawParticles(dl, xf, Kind::Steam, s);
    if (showLabels) {
        for (const auto& c : callouts_) callout(dl, xf, c.n, c.ax, c.ay, c.bx, c.by, lw_);
        drawKey(dl, xf, s, cfg);
    }
    drawTitleBlock(dl, xf, s, cfg);
    if (showInset) {
        // detail views in the free upper-right corner of the sheet
        const ImVec2 d0 = xf.P(21.8f, 10.9f), d1 = xf.P(27.5f, 4.9f);
        const float gap = 6.0f;
        const float h = std::min((d1.y - d0.y - gap) * 0.5f, (d1.y - d0.y - gap * (s.nCyl - 1)) / std::max(1, s.nCyl));
        for (int i = 0; i < s.nCyl; ++i)
            drawCylinderDetail(dl, ImVec2(d0.x, d0.y + i * (h + gap)), ImVec2(d1.x - d0.x, h), s, cfg, i);
    }
    dl->PopClipRect();
    dl->PopClipRect();
    ImGui::Dummy(size);
}

// ---------------------------------------------------------------------------
void EngineView::drawPlant(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg) {
    const float lw = lw_, thin = std::max(1.0f, lw * 0.6f);
    const double pMax = s.safetySetAbs * 1.05;
    const bool compound = s.layout == Layout::TandemCompound;

    // ===== ground, foundations and pits ======================================
    const float groundY = 0.0f;
    const float pitFwX0 = 11.6f, pitFwX1 = 16.4f, pitFwY = -1.35f;
    const float pitCdX0 = 16.4f, pitCdX1 = 21.0f, pitCdY = -2.9f;
    // earth (hatched) with the pits cut out
    {
        const ImVec2 a = xf.P(-2.1f, groundY), b = xf.P(27.7f, -3.1f);
        dl->AddRectFilled(mn(a, b), mx(a, b), IM_COL32(222, 210, 186, 255));
        hatch(dl, a, b, 9.0f, IM_COL32(43, 38, 32, 45));
        box(dl, xf, pitFwX0, groundY, pitFwX1, pitFwY, kPaper, 0);
        if (s.condensing) box(dl, xf, pitCdX0, groundY, pitCdX1, pitCdY, kPaper, 0);
        // pit linings
        section(dl, xf, pitFwX0 - 0.2f, groundY, pitFwX0, pitFwY - 0.2f, kConcrete, thin, 5.0f);
        section(dl, xf, pitFwX0 - 0.2f, pitFwY - 0.2f, pitFwX1, pitFwY, kConcrete, thin, 5.0f);
        if (s.condensing) {
            section(dl, xf, pitCdX0, pitCdY - 0.2f, pitCdX1 + 0.2f, pitCdY, kConcrete, thin, 5.0f);
            section(dl, xf, pitCdX1, groundY, pitCdX1 + 0.2f, pitCdY - 0.2f, kConcrete, thin, 5.0f);
        } else {
            section(dl, xf, pitFwX1, groundY, pitFwX1 + 0.2f, pitFwY - 0.2f, kConcrete, thin, 5.0f);
        }
        dl->AddLine(xf.P(-2.1f, groundY), xf.P(pitFwX0 - 0.2f, groundY), kInk, lw * 1.4f);
        dl->AddLine(xf.P(s.condensing ? pitCdX1 + 0.2f : pitFwX1 + 0.2f, groundY), xf.P(27.7f, groundY), kInk, lw * 1.4f);
    }

    // ===== engine house (section through walls and roof) =====================
    const float wallL = 11.0f, wallR = 21.3f, eaves = 6.6f, apex = 7.9f;
    brick(dl, xf, wallL - 0.35f, groundY, wallL, eaves, thin);
    brick(dl, xf, wallR, groundY, wallR + 0.35f, eaves, thin);
    section(dl, xf, wallL - 0.5f, eaves, wallR + 0.5f, eaves + 0.18f, IM_COL32(170, 140, 100, 255), thin, 5.0f); // tie beam
    dl->AddLine(xf.P(wallL - 0.7f, eaves + 0.18f), xf.P((wallL + wallR) * 0.5f, apex), kInk, lw);
    dl->AddLine(xf.P(wallR + 0.7f, eaves + 0.18f), xf.P((wallL + wallR) * 0.5f, apex), kInk, lw);
    for (int i = 1; i < 6; ++i) { // roof truss struts
        const float x = wallL + (wallR - wallL) * i / 6.0f;
        const float yTop = eaves + 0.18f + (apex - eaves - 0.18f) * (1.0f - std::abs(x - (wallL + wallR) * 0.5f) / ((wallR - wallL) * 0.5f + 0.7f));
        dl->AddLine(xf.P(x, eaves + 0.18f), xf.P(x, yTop), kInkSoft, 1.0f);
    }

    // ===== boiler house: one drawing per boiler type ============================
    const float mainY = 4.7f;
    const float flowAmt = static_cast<float>(std::clamp(s.regulatorFlow / 0.5, 0.0, 1.0));
    const float valveX = 12.3f;
    blastX_ = -1.0f;
    switch (cfg.boilerType) {
        case BoilerType::Locomotive: drawBoilerLocomotive(dl, xf, s, cfg, mainY, flowAmt); break;
        case BoilerType::ScotchMarine: drawBoilerScotch(dl, xf, s, cfg, mainY, flowAmt); break;
        case BoilerType::WaterTube: drawBoilerWaterTube(dl, xf, s, cfg, mainY, flowAmt); break;
        case BoilerType::OnceThrough: drawBoilerOnceThrough(dl, xf, s, cfg, mainY, flowAmt); break;
        default: drawBoilerLancashire(dl, xf, s, cfg, mainY, flowAmt); break;
    }

    // ===== feedwater: pump -> feed heater -> boiler ==========================
    const float feedFlow = static_cast<float>(s.injectorFeed);
    const ImU32 feedCol = feedColor(s.feedTemp);
    // pump (circle) with motor block
    dl->AddCircleFilled(xf.P(-1.55f, 0.45f), xf.L(0.28f), kMetal, 24);
    dl->AddCircle(xf.P(-1.55f, 0.45f), xf.L(0.28f), kInk, 24, lw);
    dl->AddCircleFilled(xf.P(-1.55f, 0.45f), xf.L(0.08f), kInk, 12);
    section(dl, xf, -1.95f, groundY, -1.15f, 0.12f, kConcrete, thin, 4.0f);
    {
        const ImVec2 fp[] = {{-1.55f, 0.73f}, {-1.55f, 1.0f}, {-0.95f, 1.0f}};
        pipe(dl, xf, fp, 3, kWater, 0.08f, feedFlow, flowAnim_, thin);
    }
    if (cfg.feedHeater.enabled) {
        box(dl, xf, -0.95f, 0.5f, -0.35f, 3.0f, feedCol, lw, kInk, xf.L(0.18f));
        dl->AddLine(xf.P(-0.65f, 0.65f), xf.P(-0.65f, 2.85f), kInkSoft, 1.0f);
        const ImVec2 ex[] = {{-0.65f, 3.0f}, {-0.65f, 3.5f}};
        pipe(dl, xf, ex, 2, fluid(s.pExhaust, 2.5e5), 0.07f, 0.0f, flowAnim_, thin);
        const ImVec2 fp[] = {{-0.35f, 2.75f}, {0.1f, 2.75f}, {0.1f, feedInY_}, {feedInX_, feedInY_}};
        pipe(dl, xf, fp, 4, feedCol, 0.08f, feedFlow, flowAnim_, thin);
        callouts_.push_back({9, -0.65f, 2.0f, -0.65f, 4.4f});
    } else {
        const ImVec2 fp[] = {{-0.95f, 1.0f}, {0.1f, 1.0f}, {0.1f, feedInY_}, {feedInX_, feedInY_}};
        pipe(dl, xf, fp, 4, feedCol, 0.08f, feedFlow, flowAnim_, thin);
    }
    valveSymbol(dl, xf, -0.2f + (cfg.feedHeater.enabled ? 0.3f : 0.0f), cfg.feedHeater.enabled ? 2.75f : 1.0f, 0.12f, false,
                feedFlow > 0 ? kWater : kPaperDark, thin);

    // ===== steam main: boiler (junction) -> stop valve -> engine ================
    {
        const ImVec2 m[] = {{mainX_, mainY}, {valveX, mainY}};
        pipe(dl, xf, m, 2, mainCol_, 0.13f, flowAmt, flowAnim_, thin);
    }

    // ===== engine ============================================================
    const float crankX = 14.0f, crankY = 1.6f;
    const float rc = static_cast<float>(cfg.hp.stroke * 0.5), Lrod = static_cast<float>(cfg.hp.rodLength);
    const float ang = static_cast<float>(-s.crank);
    const float pistonRod = 1.4f;
    const float xCross = sliderX(crankX, rc, Lrod, ang);
    const float cylA0 = crankX + Lrod - rc + pistonRod - 0.11f;
    const float cylA1 = crankX + Lrod + rc + pistonRod + 0.11f;
    const float rNear = compound ? 0.40f : 0.32f;
    // flywheel drawn to the inertia fitted (J ~ m r^2, rim mass ~ r^3 -> r ~ J^(1/5))
    const float fwR = std::clamp(2.6f * std::pow(static_cast<float>(cfg.mech.flywheelInertia / 8.0e4), 0.2f), 0.9f, 2.8f);
    float lastCylEnd = s.isTurbine ? turbExX_ : cylA1;

    if (!s.isTurbine) {
    // engine bed (masonry) and the alternator plinth
    const float bedX1 = compound ? cylA1 + 0.5f + (cylA1 - cylA0) + 0.3f : cylA1 + 0.5f;
    section(dl, xf, crankX - 0.6f, groundY, bedX1, 0.95f, kConcrete, thin, 7.0f);
    // flywheel (in its pit) - also the belt pulley for the alternator
    wheel(dl, xf, crankX, crankY, fwR, ang, 8, 0.22f, lw);
    // crank, connecting rod, crosshead and guides
    const ImVec2 pin = xf.P(crankX + rc * std::cos(ang), crankY + rc * std::sin(ang));
    dl->AddLine(xf.P(crankX, crankY), pin, kInk, xf.L(0.2f) + 2.0f);
    dl->AddLine(xf.P(crankX, crankY), pin, kMetal, xf.L(0.2f));
    const float guide0 = crankX + Lrod - rc - 0.25f;
    box(dl, xf, guide0, crankY + 0.16f, cylA0 - 0.08f, crankY + 0.22f, kMetal, thin);
    box(dl, xf, guide0, crankY - 0.22f, cylA0 - 0.08f, crankY - 0.16f, kMetal, thin);

    if (s.layout == Layout::Twin) {
        // far-side engine drawn faintly behind (cranks at 90 degrees)
        const float a2 = ang - 0.5f * kPiF;
        const float xc2 = sliderX(crankX, rc, Lrod, a2);
        cylinderSection(dl, xf, s.cyl[1], s.pChest, pMax, cylA0, cylA1, crankY + 0.3f, rNear, xc2 + pistonRod, thin, 0.45f);
    }
    const float xP1 = xCross + pistonRod;
    cylinderSection(dl, xf, s.cyl[compound ? 1 : 0], compound ? s.pReceiver : s.pChest, pMax, cylA0, cylA1, crankY, rNear, xP1, lw, 1.0f);
    drainFrontX_ = cylA1 - 0.05f; drainRearX_ = cylA0 + 0.05f; drainY_ = crankY - rNear - 0.1f;
    float chestX = (cylA0 + cylA1) * 0.5f, chestTop = crankY + rNear + 0.07f + 0.34f;
    if (compound) {
        const float gap = 0.5f;
        const float hp0 = cylA1 + gap, hp1 = hp0 + (cylA1 - cylA0);
        const float xP2 = xP1 + (cylA1 - cylA0) + gap;
        dl->AddLine(xf.P(xP1, crankY), xf.P(xP2, crankY), kInk, xf.L(0.07f) + 2.0f);
        dl->AddLine(xf.P(xP1, crankY), xf.P(xP2, crankY), kMetal, xf.L(0.07f));
        cylinderSection(dl, xf, s.cyl[0], s.pChest, pMax, hp0, hp1, crankY, 0.26f, xP2, lw, 1.0f);
        // receiver from the HP exhaust to the LP valve chest
        const float recY = crankY + rNear + 0.75f;
        const ImVec2 rec[] = {{(hp0 + hp1) * 0.5f, crankY - 0.33f}, {(hp0 + hp1) * 0.5f, crankY - 0.6f}, {hp0 - 0.25f, crankY - 0.6f},
                              {hp0 - 0.25f, recY}, {(cylA0 + cylA1) * 0.5f, recY}, {(cylA0 + cylA1) * 0.5f, crankY + rNear + 0.41f}};
        pipe(dl, xf, rec, 6, fluid(s.pReceiver, pMax), 0.12f, flowAmt, flowAnim_, thin);
        lastCylEnd = hp1;
        chestX = (hp0 + hp1) * 0.5f;
        chestTop = crankY + 0.26f + 0.07f + 0.34f;
        callouts_.push_back({6, (hp0 + hp1) * 0.5f, crankY + 0.2f, (hp0 + hp1) * 0.5f, 3.6f});
        callouts_.push_back({5, (cylA0 + cylA1) * 0.5f, crankY + 0.2f, cylA0 - 0.3f, 3.6f});
    } else {
        callouts_.push_back({5, (cylA0 + cylA1) * 0.5f, crankY + 0.2f, (cylA0 + cylA1) * 0.5f, 3.6f});
    }
    // piston rod and crosshead, connecting rod on top
    dl->AddLine(xf.P(xCross, crankY), xf.P(xP1, crankY), kInk, xf.L(0.07f) + 2.0f);
    dl->AddLine(xf.P(xCross, crankY), xf.P(xP1, crankY), kMetal, xf.L(0.07f));
    section(dl, xf, xCross - 0.15f, crankY - 0.15f, xCross + 0.15f, crankY + 0.15f, kMetal, lw, 3.0f);
    dl->AddLine(pin, xf.P(xCross, crankY), kInk, xf.L(0.12f) + 2.0f);
    dl->AddLine(pin, xf.P(xCross, crankY), kMetal, xf.L(0.12f));
    dl->AddCircleFilled(pin, xf.L(0.07f), kInk, 12);
    // steam main down to the (HP) valve chest through the stop valve
    {
        const ImU32 mainCol = fluid(s.pChest, pMax);
        const ImVec2 m[] = {{valveX, mainY}, {chestX, mainY}, {chestX, chestTop}};
        pipe(dl, xf, m, 3, mainCol, 0.13f, flowAmt, flowAnim_, thin);
        valveSymbol(dl, xf, valveX, mainY, 0.2f, false, s.overspeedTrip ? IM_COL32(220, 70, 50, 255) : kBrass, lw);
        callouts_.push_back({4, valveX - 0.15f, mainY - 0.1f, 11.55f, 3.9f});
    }
    callouts_.push_back({7, crankX - fwR * 0.66f, crankY - fwR * 0.66f, 12.2f, -0.75f});

    // Watt governor on its column, linked to the stop valve
    govSpin_ += static_cast<float>(s.omega * cfg.mech.governorRatio) * ImGui::GetIO().DeltaTime;
    {
        const float gx = guide0 + 0.6f, gTop = 3.7f, armL = 0.55f;
        const float phi = static_cast<float>(s.governorPhi);
        dl->AddLine(xf.P(gx, 0.95f), xf.P(gx, gTop + 0.2f), kInk, xf.L(0.06f) + 2.0f);
        dl->AddLine(xf.P(gx, 0.95f), xf.P(gx, gTop + 0.2f), kMetal, xf.L(0.06f));
        const float sleeveY = gTop - 1.35f * armL * std::cos(phi);
        for (int side = -1; side <= 1; side += 2) {
            const float cs = std::cos(govSpin_) * static_cast<float>(side);
            const ImVec2 ball = xf.P(gx + armL * std::sin(phi) * cs, gTop - armL * std::cos(phi));
            dl->AddLine(xf.P(gx, gTop), ball, kInk, 1.6f);
            dl->AddLine(ball, xf.P(gx, sleeveY), kInkSoft, 1.0f);
            dl->AddCircleFilled(ball, xf.L(0.1f), kBrass, 16);
            dl->AddCircle(ball, xf.L(0.1f), kInk, 16, thin);
        }
        // bell crank to the throttle (dashed linkage)
        const ImVec2 la = xf.P(gx, sleeveY), lb = xf.P(valveX, mainY - 0.15f);
        for (float t = 0; t < 1.0f; t += 0.08f) {
            const float t2 = std::min(1.0f, t + 0.04f);
            dl->AddLine(ImVec2(la.x + (lb.x - la.x) * t, la.y + (lb.y - la.y) * t), ImVec2(la.x + (lb.x - la.x) * t2, la.y + (lb.y - la.y) * t2), kInkSoft, 1.0f);
        }
    }

    } else {
        drawTurbine(dl, xf, s, cfg, mainY, flowAmt, valveX);
    }

    // ===== exhaust: through the roof, or down to the condenser ===============
    const ImU32 exCol = fluid(s.pExhaust, 2.5e5);
    const float exX = lastCylEnd + 0.4f;
    const float cylMid = s.isTurbine ? turbExX_ : (cylA0 + cylA1) * 0.5f;
    const float exY0 = s.isTurbine ? turbExY_ : crankY - rNear - 0.07f;
    if (!s.condensing && blastX_ > 0.0f) {
        // locomotive-type boiler: the exhaust goes up the blast pipe and out of its chimney
        const ImVec2 e[] = {{cylMid, exY0}, {cylMid, 0.25f}, {blastX_, 0.25f}, {blastX_, blastY_}};
        pipe(dl, xf, e, 4, exCol, 0.16f, flowAmt, flowAnim_, thin);
        exhaustX_ = smokeX_;
        exhaustTop_ = smokeTop_;
        callouts_.push_back({8, (cylMid + blastX_) * 0.5f, 0.25f, 10.6f, -1.6f});
    } else if (!s.condensing) {
        const ImVec2 e[] = {{cylMid, exY0}, {cylMid, 0.5f}, {exX, 0.5f}, {exX, apex + 0.6f}};
        pipe(dl, xf, e, 4, exCol, 0.16f, flowAmt, flowAnim_, thin);
        exhaustX_ = exX;
        exhaustTop_ = apex + 0.6f;
        callouts_.push_back({8, exX, apex + 0.3f, exX + 1.0f, apex + 1.3f});
    } else {
        exhaustX_ = exX;
        exhaustTop_ = -100.0f;
        const float cx0 = 16.9f, cx1 = 20.4f, cy0 = -2.6f, cy1 = -0.9f;
        const ImVec2 e[] = {{cylMid, exY0}, {cylMid, 0.5f}, {(cx0 + cx1) * 0.5f, 0.5f}, {(cx0 + cx1) * 0.5f, cy1}};
        pipe(dl, xf, e, 4, exCol, s.isTurbine ? 0.4f : 0.18f, flowAmt, flowAnim_, thin);
        // condenser shell, tube nest, water boxes
        box(dl, xf, cx0, cy0, cx1, cy1, fluid(s.pCondenser, 2.5e5), lw, kInk, xf.L(0.25f));
        for (int i = 0; i < 6; ++i) {
            const float y = cy0 + 0.25f + i * 0.24f;
            for (float x = cx0 + 0.35f; x < cx1 - 0.3f; x += 0.22f) dl->AddCircle(xf.P(x, y), std::max(1.5f, xf.L(0.05f)), kInkSoft, 8, 1.0f);
        }
        section(dl, xf, cx0 - 0.25f, cy0 + 0.1f, cx0, cy1 - 0.1f, kMetal, thin, 4.0f);
        section(dl, xf, cx1, cy0 + 0.1f, cx1 + 0.25f, cy1 - 0.1f, kMetal, thin, 4.0f);
        const float cw = static_cast<float>(s.controls.coolingWater);
        const float warm = static_cast<float>(std::clamp((s.coolingOutT - 288.0) / 20.0, 0.0, 1.0));
        const ImVec2 cin[] = {{20.95f, cy0 + 0.4f}, {cx1 + 0.25f, cy0 + 0.4f}};
        pipe(dl, xf, cin, 2, kWater, 0.1f, cw, flowAnim_, thin);
        const ImVec2 cout[] = {{cx1 + 0.25f, cy1 - 0.4f}, {20.95f, cy1 - 0.4f}, {20.95f, -0.2f}};
        pipe(dl, xf, cout, 3, lerpColor(kWater, IM_COL32(214, 132, 82, 255), warm), 0.1f, cw, flowAnim_, thin);
        // air pump, driven off the crank
        const float pumpY = -1.75f + 0.25f * std::sin(s.isTurbine ? time_ * 2.5f : static_cast<float>(s.crank));
        box(dl, xf, 16.5f, -2.6f, 16.8f, -0.9f, kMetal, lw);
        section(dl, xf, 16.52f, pumpY - 0.08f, 16.78f, pumpY + 0.08f, kMetal, thin, 3.0f);
        // condensate back to the feed pump, along the floor of the pit and under the boiler
        const ImVec2 back[] = {{cx0 + 0.2f, cy0}, {cx0 + 0.2f, -2.95f}, {-1.55f, -2.95f}, {-1.55f, 0.17f}};
        pipe(dl, xf, back, 4, feedColor(s.hotwellT), 0.06f, static_cast<float>(std::min(1.0, s.condensate / 0.4)), flowAnim_, thin);
        callouts_.push_back({8, cx0 + 1.0f, cy1, cx0 + 1.0f, -0.35f});
    }

    // ===== alternator (belt driven or direct-coupled) and switchboard ===========
    const float pulX = 22.2f, pulY = 1.55f, pulR = 0.42f;
    if (s.isTurbine) {
        // solid coupling: turbine shaft straight into the alternator
        dl->AddLine(xf.P(turbShaftEnd_, pulY), xf.P(22.45f, pulY), kInk, xf.L(0.14f) + 2.0f);
        dl->AddLine(xf.P(turbShaftEnd_, pulY), xf.P(22.45f, pulY), kMetal, xf.L(0.14f));
        box(dl, xf, 20.1f, pulY - 0.22f, 20.25f, pulY + 0.22f, kMetal, thin);   // flexible coupling
        box(dl, xf, 20.25f, pulY - 0.22f, 20.4f, pulY + 0.22f, kMetal, thin);
    } else if (cfg.directCoupled()) {
        // alternator on the crankshaft: drawn displaced along a chain-dotted
        // centre line (drawing convention for "same shaft, shown elsewhere")
        const ImVec2 a0 = xf.P(pulX - 3.2f, pulY), a1 = xf.P(pulX - pulR - 0.1f, pulY);
        for (float x = a0.x; x < a1.x; x += 22.0f) {
            dl->AddLine(ImVec2(x, a0.y), ImVec2(std::min(x + 12.0f, a1.x), a0.y), kInkSoft, 1.2f);
            if (x + 17.0f < a1.x) dl->AddCircleFilled(ImVec2(x + 17.0f, a0.y), 1.3f, kInkSoft, 6);
        }
        const float fs = std::clamp(xf.s * 0.32f, 8.0f, ImGui::GetFontSize());
        for (int i = 0; i < 2; ++i) {
            const char* t = i == 0 ? "ON CRANKSHAFT" : "(DIRECT)";
            const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0.0f, t);
            text(dl, ImVec2(a1.x - 6.0f - ts.x, a0.y - (2 - i) * (fs + 2.0f) - 3.0f), t, kInkSoft, fs);
        }
    } else {
        // open belt: tangent lines from the flywheel rim to the pulley
        const float dx = pulX - crankX, dy = pulY - crankY;
        const float d = std::hypot(dx, dy), base = std::atan2(dy, dx);
        const float off = std::acos(std::clamp((fwR - pulR) / d, -1.0f, 1.0f));
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            const float a = base + sgn * off;
            const ImVec2 p0 = xf.P(crankX + fwR * std::cos(a), crankY + fwR * std::sin(a));
            const ImVec2 p1 = xf.P(pulX + pulR * std::cos(a), pulY + pulR * std::sin(a));
            dl->AddLine(p0, p1, kInk, xf.L(0.07f) + 2.0f);
            dl->AddLine(p0, p1, IM_COL32(150, 110, 70, 255), xf.L(0.07f));
            // belt lacing marks moving with the belt
            const float len = std::hypot(p1.x - p0.x, p1.y - p0.y);
            const float travel = std::fmod(static_cast<float>(s.genAngle) * xf.L(pulR) * 0.5f, 40.0f);
            for (float q = travel; q < len; q += 40.0f) {
                const ImVec2 m(p0.x + (p1.x - p0.x) * q / len, p0.y + (p1.y - p0.y) * q / len);
                dl->AddCircleFilled(m, 1.6f, kInk, 6);
            }
        }
    }
    // ===== alternator: revolving-field machine, drawn in half section ========
    // (upper half cut on the shaft centre line, lower half in elevation)
    {
        const float sh = pulY;                 // shaft centre height
        const float R = 1.05f;                 // stator frame radius
        const float fx0 = 23.35f, fx1 = 25.45f; // frame ends
        const float gI = static_cast<float>(std::min(1.5, s.genCurrentPu));
        const ImU32 copper = lerpColor(kCopper, IM_COL32(235, 95, 45, 255), std::clamp((gI - 0.8f) / 0.7f, 0.0f, 1.0f));
        const ImU32 frameCol = IM_COL32(164, 170, 172, 255);

        section(dl, xf, 21.9f, groundY, 27.3f, 0.3f, kConcrete, thin, 6.0f);   // foundation block
        box(dl, xf, 22.05f, 0.3f, 27.15f, 0.42f, kMetal, thin);                 // cast bedplate

        // pedestal bearings
        auto pedestal = [&](float x) {
            const ImVec2 q[4] = {xf.P(x - 0.30f, 0.42f), xf.P(x + 0.30f, 0.42f), xf.P(x + 0.13f, sh - 0.14f),
                                 xf.P(x - 0.13f, sh - 0.14f)};
            dl->AddConvexPolyFilled(q, 4, kMetal);
            dl->AddPolyline(q, 4, kInk, ImDrawFlags_Closed, thin);
            box(dl, xf, x - 0.18f, sh - 0.16f, x + 0.18f, sh + 0.17f, kMetal, thin, kInk, xf.L(0.03f));
            box(dl, xf, x - 0.05f, sh + 0.17f, x + 0.05f, sh + 0.27f, kBrass, thin);   // oil cup
        };
        pedestal(22.95f);
        pedestal(26.0f);

        // shaft (from the belt pulley through both bearings to the exciter)
        dl->AddLine(xf.P(cfg.directCoupled() ? 22.4f : pulX, sh), xf.P(26.6f, sh), kInk, xf.L(0.10f) + 2.0f);
        dl->AddLine(xf.P(cfg.directCoupled() ? 22.4f : pulX, sh), xf.P(26.6f, sh), kMetal, xf.L(0.10f));

        // belt pulley (outboard of the bearing) or the coupling flange
        if (cfg.directCoupled()) box(dl, xf, 22.40f, sh - 0.28f, 22.52f, sh + 0.28f, kMetal, thin);
        else wheel(dl, xf, pulX, pulY, pulR, static_cast<float>(-s.genAngle), 5, 0.08f, thin);

        // --- lower half: exterior of the cast frame, feet and ventilating openings
        box(dl, xf, fx0, sh - R, fx1, sh, frameCol, lw, kInk, xf.L(0.10f));
        box(dl, xf, fx0 + 0.05f, 0.42f, fx0 + 0.38f, sh - R + 0.12f, frameCol, thin);   // feet
        box(dl, xf, fx1 - 0.38f, 0.42f, fx1 - 0.05f, sh - R + 0.12f, frameCol, thin);
        for (int i = 0; i < 6; ++i) {
            const float x = fx0 + 0.27f + i * 0.28f;
            box(dl, xf, x, sh - R + 0.22f, x + 0.16f, sh - 0.18f, IM_COL32(70, 72, 74, 255), 1.0f, kInk, xf.L(0.05f));
        }
        // ribs
        for (float x : {fx0 + 0.12f, fx1 - 0.12f})
            dl->AddLine(xf.P(x, sh - R + 0.04f), xf.P(x, sh), kInkSoft, 1.0f);

        // --- upper half in section
        section(dl, xf, fx0, sh + R - 0.12f, fx1, sh + R, frameCol, thin, 4.0f);   // frame wall (cut)
        section(dl, xf, fx0, sh + 0.06f, fx0 + 0.1f, sh + R - 0.12f, frameCol, thin, 4.0f); // end shields
        section(dl, xf, fx1 - 0.1f, sh + 0.06f, fx1, sh + R - 0.12f, frameCol, thin, 4.0f);
        // stator core: laminations
        {
            const float c0 = fx0 + 0.32f, c1 = fx1 - 0.32f, y0 = sh + 0.52f, y1 = sh + R - 0.12f;
            box(dl, xf, c0, y0, c1, y1, IM_COL32(150, 150, 158, 255), thin);
            for (float x = c0 + 0.04f; x < c1; x += 0.06f)
                dl->AddLine(xf.P(x, y0), xf.P(x, y1), IM_COL32(43, 38, 32, 70), 1.0f);
            // stator winding: end turns bulging out of the core, warming with current
            box(dl, xf, fx0 + 0.13f, y0 - 0.02f, c0, y0 + 0.30f, copper, thin, kInk, xf.L(0.06f));
            box(dl, xf, c1, y0 - 0.02f, fx1 - 0.13f, y0 + 0.30f, copper, thin, kInk, xf.L(0.06f));
            dl->AddLine(xf.P(c0, y0 + 0.07f), xf.P(c1, y0 + 0.07f), copper, 2.0f);   // slot conductors
        }
        // rotor: spider and salient poles moving past (projection of the rotation)
        {
            const float r0 = fx0 + 0.36f, r1 = fx1 - 0.36f, rr = 0.44f;
            box(dl, xf, r0 + 0.1f, sh, r1 - 0.1f, sh + 0.15f, kMetal, thin);   // hub / spider
            const int np = std::clamp(2 * cfg.alternator.polePairs, 4, 24);
            const float th = static_cast<float>(s.genAngle);
            const float field = static_cast<float>(std::clamp(s.genField / 1.5, 0.0, 1.0));
            for (int k = 0; k < np; ++k) {
                const float a = th + k * (2.0f * kPiF) / np;
                const float z = std::cos(a);                // towards the viewer
                const float y = rr * std::sin(a);
                if (z < 0.0f || y < 0.02f) continue;        // hidden, or in the lower (uncut) half
                const float hh = 0.06f + 0.06f * z;
                box(dl, xf, r0, sh + y - hh, r1, sh + y + hh,
                    lerpColor(IM_COL32(120, 90, 60, 255), kCopper, 0.4f + 0.6f * field), 1.0f);
            }
        }
        // shaft centre line
        for (float x = fx0 - 0.25f; x < fx1 + 0.25f; x += 0.45f)
            dl->AddLine(xf.P(x, sh), xf.P(std::min(x + 0.28f, fx1 + 0.25f), sh), kInkSoft, 1.0f);
        // outline of the whole machine on top
        dl->AddRect(xf.P(fx0, sh + R), xf.P(fx1, sh - R), kInk, xf.L(0.10f), 0, lw);

        // slip rings + brushes, and the overhung exciter
        for (int i = 0; i < 2; ++i) box(dl, xf, 25.58f + i * 0.09f, sh - 0.2f, 25.64f + i * 0.09f, sh + 0.2f, kBrass, 1.0f);
        box(dl, xf, 25.56f, sh + 0.2f, 25.75f, sh + 0.34f, IM_COL32(70, 66, 60, 255), 1.0f);
        box(dl, xf, 26.35f, sh - 0.45f, 27.05f, sh + 0.45f, frameCol, thin, kInk, xf.L(0.08f));
        for (int i = 0; i < 5; ++i) {   // commutator bars sweeping round
            const float a = static_cast<float>(-s.genAngle) * 1.0f + i * (2.0f * kPiF) / 5.0f;
            const float y = 0.2f * std::sin(a);
            if (std::cos(a) > 0.0f) dl->AddLine(xf.P(26.42f, sh + y), xf.P(26.58f, sh + y), kCopper, 2.0f);
        }

        // terminal box and the three-phase cables to the switchboard (off the sheet)
        const float tbx = fx0 + 0.9f;
        box(dl, xf, tbx, sh + R, tbx + 0.36f, sh + R + 0.26f, frameCol, thin);
        const bool live = s.breakerClosed;
        const ImU32 cc = live ? lerpColor(kInk, kCopper, 0.55f) : kInkSoft;
        const float yTop = sh + R + 0.26f;
        for (int i = 0; i < 3; ++i) {
            const float x = tbx + 0.08f + i * 0.10f;
            const float yr = yTop + 0.45f + i * 0.10f;
            dl->AddLine(xf.P(x, yTop), xf.P(x, yr), cc, 1.6f);
            dl->AddLine(xf.P(x, yr), xf.P(27.2f, yr), cc, 1.6f);
        }
        const float yMid = yTop + 0.55f;
        const ImVec2 tip = xf.P(27.5f, yMid);
        dl->AddTriangleFilled(tip, xf.P(27.2f, yMid + 0.14f), xf.P(27.2f, yMid - 0.14f), kInk);
        const float fs = std::clamp(xf.s * 0.30f, 8.0f, ImGui::GetFontSize());
        const char* lbl = live ? "TO SWITCHBOARD (LIVE)" : "TO SWITCHBOARD";
        const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0.0f, lbl);
        const ImVec2 lp = xf.P(27.2f, yTop + 0.80f);
        text(dl, ImVec2(lp.x - ts.x, lp.y - ts.y - 2.0f), lbl, kInkSoft, fs);

        callouts_.push_back({10, fx0 + 0.45f, sh + R, fx0 + 0.15f, 3.6f});
    }

    // ===== lighting load: lamps hung from the tie beam =======================
    {
        const float v2 = s.breakerClosed && s.controls.lamps ? static_cast<float>(s.genVoltPu * s.genVoltPu) : 0.0f;
        const float b = std::clamp(v2, 0.0f, 1.3f);
        for (int i = 0; i < 7; ++i) {
            const float x = wallL + 0.9f + i * (wallR - wallL - 1.8f) / 6.0f;
            const ImVec2 c = xf.P(x, eaves - 0.75f);
            dl->AddLine(xf.P(x, eaves), ImVec2(c.x, c.y - xf.L(0.12f)), kInk, 1.0f);
            if (b > 0.02f) {
                const ImVec4 lc = blackbody(1300.0 + 1600.0 * std::min(1.0f, b));
                dl->AddCircleFilled(c, xf.L(0.6f) * b, fromVec(lc, 0.16f * b), 24);
                dl->AddCircleFilled(c, xf.L(0.11f), fromVec(lc, std::min(1.0f, 0.45f + 0.55f * b)), 12);
            } else {
                dl->AddCircleFilled(c, xf.L(0.11f), kPaperDark, 12);
            }
            dl->AddCircle(c, xf.L(0.11f), kInk, 12, 1.0f);
        }
        callouts_.push_back({11, wallL + 0.9f, eaves - 0.86f, wallL + 0.6f, eaves - 1.5f});
    }

}

// ---------------------------------------------------------------------------
// Boiler drawings. Each sets the particle anchors, the feed inlet and draws the
// steam pipe(s) up to the junction (mainX_, mainY) of the main steam pipe.
namespace {
// gauge glass mounted on a vertical face at x
void gaugeGlass(ImDrawList* dl, const Xf& xf, float x, float yMid, float waterY, float thin) {
    box(dl, xf, x - 0.06f, yMid - 0.4f, x + 0.06f, yMid + 0.4f, IM_COL32(235, 240, 245, 255), thin);
    box(dl, xf, x - 0.06f, yMid - 0.4f, x + 0.06f, std::clamp(waterY, yMid - 0.4f, yMid + 0.4f), kWater, thin);
}
// economizer tube bank, warming with the feed it heats
void econBank(ImDrawList* dl, const Xf& xf, float x0, float y0, float x1, float y1, const Snapshot& s, float thin, bool vertical) {
    box(dl, xf, x0, y0, x1, y1, IM_COL32(205, 195, 175, 255), thin);
    const ImU32 c = feedColor(s.feedTempBoiler);
    if (vertical) {
        for (float y = y0 + 0.12f; y < y1 - 0.05f; y += 0.16f)
            dl->AddLine(xf.P(x0 + 0.04f, y), xf.P(x1 - 0.04f, y), c, std::max(2.0f, xf.L(0.06f)));
    } else {
        for (float x = x0 + 0.1f; x < x1 - 0.05f; x += 0.14f)
            dl->AddLine(xf.P(x, y0 + 0.04f), xf.P(x, y1 - 0.04f), c, std::max(2.0f, xf.L(0.06f)));
    }
}
void fan(ImDrawList* dl, const Xf& xf, float x, float y, float r, float angle, float thin) {
    dl->AddCircleFilled(xf.P(x, y), xf.L(r), kMetal, 20);
    dl->AddCircle(xf.P(x, y), xf.L(r), kInk, 20, thin);
    for (int i = 0; i < 4; ++i) {
        const float a = angle + i * 0.5f * kPiF;
        dl->AddLine(xf.P(x, y), xf.P(x + 0.8f * r * std::cos(a), y + 0.8f * r * std::sin(a)), kInk, 1.4f);
    }
}
} // namespace

void EngineView::drawBoilerLancashire(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg, float mainY, float flowAmt) {
    const float lw = lw_, thin = std::max(1.0f, lw * 0.6f);
    const double pMax = s.safetySetAbs * 1.05;
    const float groundY = 0.0f;
    const float bcY = 2.0f, bR = 1.05f;
    const float bx0 = 0.5f, bx1 = 8.5f, shell = 0.07f;
    const float crownY = (bcY - bR) + static_cast<float>(cfg.boiler.crownSheetLevel) * 2.0f * bR;
    const float flueR = 0.42f, flueY = crownY - flueR;
    const float waterY = (bcY - bR) + static_cast<float>(s.levelApparent) * 2.0f * bR;
    smokeX_ = 9.7f; smokeTop_ = 9.9f;
    safetyX_ = 3.0f; safetyY_ = bcY + bR + 0.45f;
    whistleX_ = 5.0f; whistleY_ = bcY + bR + 0.6f;
    fireX0_ = 0.7f; fireX1_ = 2.6f; fireY0_ = flueY - flueR + 0.08f; fireY1_ = crownY - 0.02f;
    waterX0_ = bx0; waterX1_ = bx1; waterY0_ = bcY - bR; waterTop_ = waterY;
    heatX0_ = 0.7f; heatX1_ = 6.5f; heatY0_ = crownY; heatY1_ = crownY + 0.15f;
    feedInX_ = bx0 + 0.05f; feedInY_ = 2.2f;

    // brick setting with the side flues, downtake and chimney
    brick(dl, xf, 0.15f, groundY, 8.85f, bcY - 0.1f, thin);
    const ImVec4 gasHot = blackbody(s.gasTemp), gasCool = blackbody(s.stackTemp + 280.0);
    box(dl, xf, 0.5f, 0.25f, 8.5f, 0.75f, fromVec(gasCool, 0.75f), thin);            // bottom flue (return gases)
    box(dl, xf, 8.85f, groundY + 0.25f, 9.25f, 3.2f, fromVec(gasCool, 0.85f), thin);  // downtake
    brick(dl, xf, 9.25f, groundY, 10.15f, smokeTop_ - 0.2f, thin);                    // chimney stack
    section(dl, xf, 9.15f, smokeTop_ - 0.2f, 10.25f, smokeTop_, kConcrete, thin, 4.0f); // cap
    if (cfg.firebox.economizer.enabled) {
        econBank(dl, xf, 8.88f, 0.3f, 9.22f, 1.5f, s, thin, true);   // Green's economiser in the downtake
        callouts_.push_back({12, 9.05f, 0.9f, 10.9f, -1.0f});
    }
    if (cfg.firebox.superheater.enabled) {
        const ImU32 shc = fromVec(blackbody(s.steamTemp + 380.0), 1.0f);
        for (int i = 0; i < 4; ++i) {
            const float y = 1.7f + i * 0.38f;
            dl->AddLine(xf.P(8.92f, y), xf.P(9.18f, y), kInk, xf.L(0.07f) + 2.0f);
            dl->AddLine(xf.P(8.92f, y), xf.P(9.18f, y), shc, xf.L(0.07f));
        }
    }

    // boiler shell (sectioned plate), steam space, water, furnace flue
    box(dl, xf, bx0, bcY - bR, bx1, bcY + bR, fluid(s.pBoiler, pMax, 0.85f), 0, kInk, xf.L(0.25f));
    {
        const ImVec2 a = xf.P(bx0 + shell, bcY - bR + shell), b = xf.P(bx1 - shell, std::min(waterY, bcY + bR - shell));
        dl->AddRectFilled(mn(a, b), mx(a, b), kWater);
        const float amp = 0.01f + 0.018f * static_cast<float>(std::min(1.0, std::max(0.0, s.steamGen)));
        ImVec2 prev = xf.P(bx0 + shell, waterY);
        for (float x = bx0 + shell; x <= bx1 - shell; x += 0.12f) {
            const ImVec2 pt = xf.P(x, waterY + amp * std::sin(x * 5.0f + time_ * 4.0f));
            dl->AddLine(prev, pt, IM_COL32(60, 95, 140, 255), 1.2f);
            prev = pt;
        }
    }
    {
        const ImVec2 a = xf.P(bx0, flueY + flueR), b = xf.P(bx1, flueY - flueR);
        dl->AddRectFilledMultiColor(mn(a, b), mx(a, b), fromVec(gasHot, 0.9f), fromVec(gasCool, 0.85f), fromVec(gasCool, 0.85f), fromVec(gasHot, 0.9f));
        section(dl, xf, bx0, flueY + flueR, bx1, flueY + flueR + shell, kMetal, thin, 3.0f);
        section(dl, xf, bx0, flueY - flueR - shell, bx1, flueY - flueR, kMetal, thin, 3.0f);
        const float bedH = std::min(0.25f, static_cast<float>(s.bedMass / 500.0) * 0.6f + 0.04f);
        const ImVec2 f0 = xf.P(fireX0_, fireY0_ + bedH), f1 = xf.P(fireX1_, fireY0_);
        dl->AddRectFilledMultiColor(mn(f0, f1), mx(f0, f1), fromVec(gasHot, 1.0f), fromVec(gasHot, 1.0f), IM_COL32(60, 25, 10, 255), IM_COL32(60, 25, 10, 255));
        for (float x = fireX0_; x <= fireX1_; x += 0.12f) dl->AddLine(xf.P(x, fireY0_ - 0.06f), xf.P(x, fireY0_), kInk, 1.0f);
        section(dl, xf, fireX1_, fireY0_, fireX1_ + 0.15f, fireY0_ + 0.35f, kBrick, thin, 4.0f); // bridge wall
        dl->PushClipRect(mn(a, b), mx(a, b), true);
        drawParticles(dl, xf, Kind::Flame, s);
        dl->PopClipRect();
    }
    dl->PushClipRect(mn(xf.P(bx0, waterY), xf.P(bx1, bcY - bR)), mx(xf.P(bx0, waterY), xf.P(bx1, bcY - bR)), true);
    drawParticles(dl, xf, Kind::Bubble, s);
    dl->PopClipRect();
    dl->AddRect(xf.P(bx0, bcY + bR), xf.P(bx1, bcY - bR), kInk, xf.L(0.25f), 0, lw * 1.3f);
    dl->AddRect(xf.P(bx0 + shell, bcY + bR - shell), xf.P(bx1 - shell, bcY - bR + shell), kInkSoft, xf.L(0.22f), 0, 1.0f);
    section(dl, xf, 6.2f, bcY + bR - 0.02f, 6.8f, bcY + bR + 0.35f, kMetal, thin, 4.0f);
    box(dl, xf, safetyX_ - 0.09f, bcY + bR, safetyX_ + 0.09f, safetyY_, s.safetyOpen ? IM_COL32(240, 190, 90, 255) : kBrass, thin);
    box(dl, xf, whistleX_ - 0.06f, bcY + bR, whistleX_ + 0.06f, whistleY_, s.controls.whistle > 0.01f ? IM_COL32(240, 200, 110, 255) : kBrass, thin);
    gaugeGlass(dl, xf, 0.36f, bcY, waterY, thin);

    // steam out of the dome, via the superheater in the downtake
    const ImU32 boilerSteam = fluid(s.pBoiler, pMax);
    if (cfg.firebox.superheater.enabled) {
        const ImVec2 a[] = {{6.5f, bcY + bR + 0.35f}, {6.5f, 3.6f}, {8.95f, 3.6f}, {8.95f, 3.25f}};
        pipe(dl, xf, a, 4, boilerSteam, 0.13f, flowAmt, flowAnim_, thin);
        const ImU32 sh = lerpColor(boilerSteam, IM_COL32(222, 140, 90, 255), static_cast<float>(std::min(1.0, s.superheat / 150.0)));
        const ImVec2 b[] = {{9.18f, 3.25f}, {9.18f, 3.45f}, {10.6f, 3.45f}, {10.6f, mainY}};
        pipe(dl, xf, b, 4, sh, 0.13f, flowAmt, flowAnim_, thin);
        mainX_ = 10.6f; mainCol_ = sh;
        callouts_.push_back({3, 9.05f, 2.4f, 7.9f, -1.0f});
    } else {
        const ImVec2 a[] = {{6.5f, bcY + bR + 0.35f}, {6.5f, mainY}};
        pipe(dl, xf, a, 2, boilerSteam, 0.13f, flowAmt, flowAnim_, thin);
        mainX_ = 6.5f; mainCol_ = boilerSteam;
    }
    callouts_.push_back({1, 4.0f, bcY + bR, 4.0f, 3.9f});
    callouts_.push_back({2, 1.6f, flueY, 1.6f, -1.0f});
}

void EngineView::drawBoilerLocomotive(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg, float mainY, float flowAmt) {
    const float lw = lw_, thin = std::max(1.0f, lw * 0.6f);
    const double pMax = s.safetySetAbs * 1.05;
    const float groundY = 0.0f;
    const float bR = 0.8f, bcY = 2.3f;                 // barrel
    const float fb0 = 0.6f, fb1 = 2.5f;                // firebox (outer wrapper)
    const float br0 = fb1, br1 = 7.4f;                 // barrel
    const float sb0 = br1, sb1 = 8.6f;                 // smokebox
    const float yBot = bcY - bR, yTop = bcY + bR;
    const float crownY = yBot + static_cast<float>(cfg.boiler.crownSheetLevel) * 2.0f * bR;
    const float waterY = yBot + static_cast<float>(s.levelApparent) * 2.0f * bR;
    const float grateY = 0.75f;
    const ImVec4 gasHot = blackbody(s.gasTemp), gasCool = blackbody(s.stackTemp + 280.0);
    smokeX_ = 8.0f; smokeTop_ = yTop + 1.1f;
    safetyX_ = 1.6f; safetyY_ = yTop + 0.45f;
    whistleX_ = 2.1f; whistleY_ = yTop + 0.55f;
    fireX0_ = fb0 + 0.25f; fireX1_ = fb1 - 0.2f; fireY0_ = grateY; fireY1_ = crownY - 0.05f;
    waterX0_ = fb0; waterX1_ = br1; waterY0_ = grateY; waterTop_ = waterY;
    heatX0_ = fb0 + 0.2f; heatX1_ = br1 - 0.3f; heatY0_ = crownY; heatY1_ = crownY + 0.12f;
    feedInX_ = fb0; feedInY_ = 1.2f;   // clack valve on the firebox water leg
    blastX_ = 8.0f; blastY_ = yBot + 0.15f;

    // brick piers and saddles
    brick(dl, xf, fb0 + 0.1f, groundY, fb1 - 0.1f, 0.45f, thin);
    for (float x : {4.0f, 6.6f}) brick(dl, xf, x - 0.35f, groundY, x + 0.35f, yBot, thin);
    brick(dl, xf, sb0 + 0.1f, groundY, sb1 - 0.1f, yBot - 0.05f, thin);

    // water space: outer firebox wrapper + barrel
    const ImU32 steamSp = fluid(s.pBoiler, pMax, 0.85f);
    box(dl, xf, fb0, 0.45f, fb1, yTop + 0.1f, steamSp, 0, kInk, xf.L(0.2f));
    box(dl, xf, br0, yBot, br1, yTop, steamSp, 0);
    dl->PushClipRect(mn(xf.P(fb0, yTop + 0.1f), xf.P(br1, 0.45f)), mx(xf.P(fb0, yTop + 0.1f), xf.P(br1, 0.45f)), true);
    box(dl, xf, fb0, 0.45f, fb1, waterY, kWater, 0);
    box(dl, xf, br0, yBot, br1, waterY, kWater, 0);
    dl->PopClipRect();
    // inner firebox (the fire) with the crown sheet
    const float ib0 = fb0 + 0.18f, ib1 = fb1 - 0.12f;
    {
        const ImVec2 a = xf.P(ib0, crownY), b = xf.P(ib1, grateY);
        dl->AddRectFilledMultiColor(mn(a, b), mx(a, b), fromVec(gasHot, 0.95f), fromVec(gasHot, 0.9f), fromVec(gasHot, 0.7f), fromVec(gasHot, 0.75f));
        section(dl, xf, ib0 - 0.06f, grateY, ib0, crownY + 0.06f, IM_COL32(200, 120, 80, 255), thin, 3.0f);   // copper firebox
        section(dl, xf, ib0, crownY, ib1, crownY + 0.06f, IM_COL32(200, 120, 80, 255), thin, 3.0f);
        section(dl, xf, ib1, grateY, ib1 + 0.06f, crownY + 0.06f, IM_COL32(200, 120, 80, 255), thin, 3.0f);
        // brick arch
        const ImVec2 arch[] = {xf.P(ib1, crownY - 0.55f), xf.P(ib0 + 0.6f, crownY - 0.25f)};
        dl->AddLine(arch[0], arch[1], kBrick, xf.L(0.12f));
        const float bedH = std::min(0.25f, static_cast<float>(s.bedMass / 500.0) * 0.6f + 0.04f);
        const ImVec2 f0 = xf.P(ib0 + 0.05f, grateY + bedH), f1 = xf.P(ib1 - 0.05f, grateY);
        dl->AddRectFilledMultiColor(mn(f0, f1), mx(f0, f1), fromVec(gasHot, 1.0f), fromVec(gasHot, 1.0f), IM_COL32(60, 25, 10, 255), IM_COL32(60, 25, 10, 255));
        for (float x = ib0; x <= ib1; x += 0.12f) dl->AddLine(xf.P(x, grateY - 0.06f), xf.P(x, grateY), kInk, 1.0f);
        dl->PushClipRect(mn(a, b), mx(a, b), true);
        drawParticles(dl, xf, Kind::Flame, s);
        dl->PopClipRect();
    }
    // fire tubes from the firebox tube plate to the smokebox
    for (float y = yBot + 0.2f; y < crownY - 0.05f; y += 0.13f) {
        const ImVec2 a = xf.P(ib1 + 0.06f, y), b = xf.P(br1, y);
        dl->AddLine(a, b, kInk, std::max(2.0f, xf.L(0.07f)));
        dl->AddLine(a, b, lerpColor(fromVec(gasHot, 1.0f), fromVec(gasCool, 1.0f), 0.5f), std::max(1.0f, xf.L(0.04f)));
    }
    dl->PushClipRect(mn(xf.P(fb0, waterY), xf.P(br1, grateY)), mx(xf.P(fb0, waterY), xf.P(br1, grateY)), true);
    drawParticles(dl, xf, Kind::Bubble, s);
    dl->PopClipRect();
    // shell outlines
    dl->AddRect(xf.P(fb0, yTop + 0.1f), xf.P(fb1, 0.45f), kInk, xf.L(0.2f), 0, lw * 1.3f);
    dl->AddRect(xf.P(br0, yTop), xf.P(br1, yBot), kInk, 0, 0, lw * 1.3f);
    // smokebox, blast pipe and chimney
    box(dl, xf, sb0, yBot - 0.05f, sb1, yTop + 0.05f, fromVec(gasCool, 0.9f), lw, kInk, xf.L(0.15f));
    box(dl, xf, 7.82f, yTop + 0.05f, 8.18f, smokeTop_, IM_COL32(70, 66, 60, 255), lw);
    box(dl, xf, 7.76f, smokeTop_ - 0.1f, 8.24f, smokeTop_, IM_COL32(70, 66, 60, 255), thin);
    box(dl, xf, 7.94f, yBot, 8.06f, bcY + 0.15f, fluid(s.pExhaust, 2.5e5), thin);   // blast pipe
    if (cfg.firebox.economizer.enabled) {
        econBank(dl, xf, sb1, yBot + 0.1f, sb1 + 0.45f, yTop - 0.2f, s, thin, true);
        callouts_.push_back({12, sb1 + 0.22f, yBot + 0.4f, 10.9f, -1.0f});
    }
    // mountings: dome, safety valves on the firebox, whistle, gauge glass on the backhead
    section(dl, xf, 4.6f, yTop - 0.02f, 5.2f, yTop + 0.38f, kMetal, thin, 4.0f);
    box(dl, xf, safetyX_ - 0.09f, yTop + 0.1f, safetyX_ + 0.09f, safetyY_, s.safetyOpen ? IM_COL32(240, 190, 90, 255) : kBrass, thin);
    box(dl, xf, whistleX_ - 0.06f, yTop + 0.1f, whistleX_ + 0.06f, whistleY_, s.controls.whistle > 0.01f ? IM_COL32(240, 200, 110, 255) : kBrass, thin);
    gaugeGlass(dl, xf, fb0 - 0.08f, crownY + 0.3f, waterY, thin);

    const ImU32 boilerSteam = fluid(s.pBoiler, pMax);
    if (cfg.firebox.superheater.enabled) {
        // superheater elements in the large flues, header in the smokebox
        const ImU32 shc = fromVec(blackbody(s.steamTemp + 380.0), 1.0f);
        for (int i = 0; i < 2; ++i) {
            const float y = crownY - 0.25f - i * 0.13f;
            dl->AddLine(xf.P(fb1 + 0.3f, y), xf.P(br1, y), shc, std::max(1.5f, xf.L(0.05f)));
        }
        const ImVec2 a[] = {{4.9f, yTop + 0.38f}, {4.9f, 3.7f}, {7.6f, 3.7f}, {7.6f, yTop + 0.05f}};
        pipe(dl, xf, a, 4, boilerSteam, 0.12f, flowAmt, flowAnim_, thin);
        const ImU32 sh = lerpColor(boilerSteam, IM_COL32(222, 140, 90, 255), static_cast<float>(std::min(1.0, s.superheat / 150.0)));
        const ImVec2 b[] = {{8.45f, yTop + 0.05f}, {8.45f, 3.45f}, {10.6f, 3.45f}, {10.6f, mainY}};
        pipe(dl, xf, b, 4, sh, 0.12f, flowAmt, flowAnim_, thin);
        mainX_ = 10.6f; mainCol_ = sh;
        callouts_.push_back({3, 5.5f, crownY - 0.3f, 7.9f, -1.0f});
    } else {
        const ImVec2 a[] = {{4.9f, yTop + 0.38f}, {4.9f, mainY}};
        pipe(dl, xf, a, 2, boilerSteam, 0.12f, flowAmt, flowAnim_, thin);
        mainX_ = 4.9f; mainCol_ = boilerSteam;
    }
    callouts_.push_back({1, 3.4f, yTop, 3.4f, 3.9f});
    callouts_.push_back({2, 1.0f, grateY + 0.3f, 1.6f, -1.0f});
}

void EngineView::drawBoilerScotch(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg, float mainY, float flowAmt) {
    const float lw = lw_, thin = std::max(1.0f, lw * 0.6f);
    const double pMax = s.safetySetAbs * 1.05;
    const float groundY = 0.0f;
    const float bR = 1.5f, bcY = 2.05f;                // shell drawn a little smaller than the 1.7 m model radius
    const float back = 2.6f, front = 6.6f;             // shell ends (fire door at the front, right)
    const float yBot = bcY - bR, yTop = bcY + bR;
    const float crownY = yBot + static_cast<float>(cfg.boiler.crownSheetLevel) * 2.0f * bR;
    const float waterY = yBot + static_cast<float>(s.levelApparent) * 2.0f * bR;
    const float furnR = 0.48f, furnY = yBot + 0.75f;   // corrugated furnace
    const float cc0 = back + 0.15f, cc1 = back + 0.95f; // wet-back combustion chamber
    const ImVec4 gasHot = blackbody(s.gasTemp), gasCool = blackbody(s.stackTemp + 280.0);
    smokeX_ = 9.7f; smokeTop_ = 9.9f;
    safetyX_ = 3.6f; safetyY_ = yTop + 0.45f;
    whistleX_ = 5.6f; whistleY_ = yTop + 0.55f;
    fireX0_ = front - 1.3f; fireX1_ = front - 0.1f; fireY0_ = furnY - furnR + 0.1f; fireY1_ = furnY + furnR - 0.05f;
    waterX0_ = back; waterX1_ = front; waterY0_ = yBot; waterTop_ = waterY;
    heatX0_ = back + 0.3f; heatX1_ = front - 0.3f; heatY0_ = crownY; heatY1_ = crownY + 0.12f;
    feedInX_ = back + 0.03f; feedInY_ = bcY + 0.4f;

    // cradles
    for (float x : {back + 0.7f, front - 0.7f}) brick(dl, xf, x - 0.4f, groundY, x + 0.4f, yBot + 0.35f, thin);
    // shell with water
    box(dl, xf, back, yBot, front, yTop, fluid(s.pBoiler, pMax, 0.85f), 0, kInk, xf.L(0.6f));
    dl->PushClipRect(mn(xf.P(back, waterY), xf.P(front, yBot)), mx(xf.P(back, waterY), xf.P(front, yBot)), true);
    box(dl, xf, back, yBot, front, waterY, kWater, 0, kWater, xf.L(0.6f));
    dl->PopClipRect();
    // furnace (corrugated) from the front to the combustion chamber
    {
        const ImVec2 a = xf.P(cc1, furnY + furnR), b = xf.P(front, furnY - furnR);
        dl->AddRectFilledMultiColor(mn(a, b), mx(a, b), fromVec(gasHot, 0.8f), fromVec(gasHot, 0.95f), fromVec(gasHot, 0.95f), fromVec(gasHot, 0.8f));
        for (float x = cc1; x < front; x += 0.18f) {   // corrugations
            dl->AddLine(xf.P(x, furnY + furnR), xf.P(x + 0.09f, furnY + furnR + 0.05f), kInk, 1.0f);
            dl->AddLine(xf.P(x + 0.09f, furnY + furnR + 0.05f), xf.P(x + 0.18f, furnY + furnR), kInk, 1.0f);
            dl->AddLine(xf.P(x, furnY - furnR), xf.P(x + 0.09f, furnY - furnR - 0.05f), kInk, 1.0f);
            dl->AddLine(xf.P(x + 0.09f, furnY - furnR - 0.05f), xf.P(x + 0.18f, furnY - furnR), kInk, 1.0f);
        }
        const float bedH = std::min(0.22f, static_cast<float>(s.bedMass / 500.0) * 0.5f + 0.04f);
        const ImVec2 f0 = xf.P(fireX0_, fireY0_ + bedH), f1 = xf.P(fireX1_, fireY0_);
        dl->AddRectFilledMultiColor(mn(f0, f1), mx(f0, f1), fromVec(gasHot, 1.0f), fromVec(gasHot, 1.0f), IM_COL32(60, 25, 10, 255), IM_COL32(60, 25, 10, 255));
        dl->PushClipRect(mn(a, b), mx(a, b), true);
        drawParticles(dl, xf, Kind::Flame, s);
        dl->PopClipRect();
    }
    // wet-back combustion chamber
    {
        const ImVec2 a = xf.P(cc0, crownY), b = xf.P(cc1, furnY - furnR);
        const ImU32 mid = lerpColor(fromVec(gasHot, 0.9f), fromVec(gasCool, 0.9f), 0.35f);
        dl->AddRectFilled(mn(a, b), mx(a, b), mid);
        dl->AddRect(mn(a, b), mx(a, b), kInk, 0, 0, lw);
    }
    // return tubes (second pass) from the chamber back to the front smokebox
    for (float y = furnY + furnR + 0.2f; y < crownY - 0.03f; y += 0.12f) {
        const ImVec2 a = xf.P(cc1, y), b = xf.P(front, y);
        dl->AddLine(a, b, kInk, std::max(2.0f, xf.L(0.06f)));
        dl->AddLine(a, b, lerpColor(fromVec(gasHot, 1.0f), fromVec(gasCool, 1.0f), 0.65f), std::max(1.0f, xf.L(0.035f)));
    }
    dl->PushClipRect(mn(xf.P(back, waterY), xf.P(front, yBot)), mx(xf.P(back, waterY), xf.P(front, yBot)), true);
    drawParticles(dl, xf, Kind::Bubble, s);
    dl->PopClipRect();
    dl->AddRect(xf.P(back, yTop), xf.P(front, yBot), kInk, xf.L(0.6f), 0, lw * 1.3f);
    // front smokebox and uptake to the chimney
    box(dl, xf, front, furnY + furnR + 0.1f, front + 0.7f, crownY + 0.35f, fromVec(gasCool, 0.9f), lw);
    box(dl, xf, front + 0.15f, crownY + 0.35f, front + 0.55f, 3.75f, fromVec(gasCool, 0.85f), thin);
    box(dl, xf, front + 0.15f, 3.35f, 9.25f, 3.75f, fromVec(gasCool, 0.85f), thin);
    brick(dl, xf, 9.25f, groundY, 10.15f, smokeTop_ - 0.2f, thin);
    section(dl, xf, 9.15f, smokeTop_ - 0.2f, 10.25f, smokeTop_, kConcrete, thin, 4.0f);
    if (cfg.firebox.economizer.enabled) {
        econBank(dl, xf, 7.9f, 3.38f, 9.2f, 3.72f, s, thin, false);
        callouts_.push_back({12, 8.6f, 3.4f, 10.9f, -1.0f});
    }
    // forced-draught fan blowing into the ash pit under the furnace
    fan(dl, xf, front + 0.75f, 0.45f, 0.3f, static_cast<float>(time_ * 25.0 * std::min(1.0, s.fanPower / 3000.0)), thin);
    { const ImVec2 d[] = {{front + 0.45f, 0.45f}, {front - 0.2f, 0.45f}, {front - 0.2f, furnY - furnR}};
      pipe(dl, xf, d, 3, IM_COL32(210, 205, 195, 255), 0.18f, static_cast<float>(std::min(1.0, s.airFlow)), flowAnim_, thin); }
    // mountings
    section(dl, xf, 4.3f, yTop - 0.02f, 4.9f, yTop + 0.3f, kMetal, thin, 4.0f);
    box(dl, xf, safetyX_ - 0.09f, yTop - 0.1f, safetyX_ + 0.09f, safetyY_, s.safetyOpen ? IM_COL32(240, 190, 90, 255) : kBrass, thin);
    box(dl, xf, whistleX_ - 0.06f, yTop - 0.1f, whistleX_ + 0.06f, whistleY_, s.controls.whistle > 0.01f ? IM_COL32(240, 200, 110, 255) : kBrass, thin);
    gaugeGlass(dl, xf, front + 0.08f, crownY + 0.55f, waterY, thin);

    const ImU32 boilerSteam = fluid(s.pBoiler, pMax);
    if (cfg.firebox.superheater.enabled) {
        // superheater loops in the smokebox
        const ImU32 shc = fromVec(blackbody(s.steamTemp + 380.0), 1.0f);
        for (int i = 0; i < 4; ++i) {
            const float y = furnY + furnR + 0.3f + i * 0.2f;
            dl->AddLine(xf.P(front + 0.1f, y), xf.P(front + 0.6f, y), shc, std::max(1.5f, xf.L(0.05f)));
        }
        const ImVec2 a[] = {{4.6f, yTop + 0.3f}, {4.6f, 4.05f}, {front + 0.9f, 4.05f}, {front + 0.9f, crownY}, {front + 0.6f, crownY}};
        pipe(dl, xf, a, 5, boilerSteam, 0.12f, flowAmt, flowAnim_, thin);
        const ImU32 sh = lerpColor(boilerSteam, IM_COL32(222, 140, 90, 255), static_cast<float>(std::min(1.0, s.superheat / 150.0)));
        const ImVec2 b[] = {{front + 0.6f, furnY + furnR + 0.3f}, {front + 1.1f, furnY + furnR + 0.3f}, {front + 1.1f, 3.1f}, {10.6f, 3.1f}, {10.6f, mainY}};
        pipe(dl, xf, b, 5, sh, 0.12f, flowAmt, flowAnim_, thin);
        mainX_ = 10.6f; mainCol_ = sh;
        callouts_.push_back({3, front + 0.35f, furnY + furnR + 0.5f, 7.9f, -1.0f});
    } else {
        const ImVec2 a[] = {{4.6f, yTop + 0.3f}, {4.6f, mainY}};
        pipe(dl, xf, a, 2, boilerSteam, 0.12f, flowAmt, flowAnim_, thin);
        mainX_ = 4.6f; mainCol_ = boilerSteam;
    }
    callouts_.push_back({1, back + 0.4f, yTop - 0.3f, 1.6f, 3.9f});
    callouts_.push_back({2, front - 0.6f, furnY - furnR, 4.2f, -1.0f});
}

void EngineView::drawBoilerWaterTube(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg, float mainY, float flowAmt) {
    const float lw = lw_, thin = std::max(1.0f, lw * 0.6f);
    const double pMax = s.safetySetAbs * 1.05;
    const float groundY = 0.0f;
    const float set0 = 0.3f, set1 = 8.5f, setTop = 2.95f;   // brick setting
    const float dR = 0.5f, dY = 3.42f, d0 = 0.9f, d1 = 7.4f; // steam drum
    const float waterY = (dY - dR) + static_cast<float>(s.levelApparent) * 2.0f * dR;
    const float fh = 1.05f, rh = 7.7f;                       // front / rear headers
    const ImVec4 gasHot = blackbody(s.gasTemp), gasCool = blackbody(s.stackTemp + 280.0);
    smokeX_ = 9.7f; smokeTop_ = 9.9f;
    safetyX_ = 3.2f; safetyY_ = dY + dR + 0.4f;
    whistleX_ = 4.6f; whistleY_ = dY + dR + 0.5f;
    fireX0_ = 1.4f; fireX1_ = 4.2f; fireY0_ = 0.45f; fireY1_ = 1.3f;
    waterX0_ = d0; waterX1_ = d1; waterY0_ = dY - dR; waterTop_ = waterY;
    heatX0_ = d0 + 0.3f; heatX1_ = d1 - 0.3f; heatY0_ = dY - dR + 0.05f; heatY1_ = dY - dR + 0.2f;
    feedInX_ = d0 - 0.05f; feedInY_ = dY;

    // brick setting (sectioned) with the furnace and gas passes inside
    brick(dl, xf, set0, groundY, set1, setTop, thin);
    {
        const ImVec2 a = xf.P(set0 + 0.3f, setTop - 0.15f), b = xf.P(set1 - 0.3f, 0.35f);
        dl->AddRectFilledMultiColor(mn(a, b), mx(a, b), fromVec(gasHot, 0.85f), fromVec(gasCool, 0.85f), fromVec(gasCool, 0.8f), fromVec(gasHot, 0.9f));
    }
    // chain-grate stoker under the front of the tubes
    {
        const float bedH = std::min(0.22f, static_cast<float>(s.bedMass / 500.0) * 0.5f + 0.04f);
        const ImVec2 f0 = xf.P(fireX0_, fireY0_ + bedH), f1 = xf.P(fireX1_, fireY0_);
        dl->AddRectFilledMultiColor(mn(f0, f1), mx(f0, f1), fromVec(gasHot, 1.0f), fromVec(gasHot, 1.0f), IM_COL32(60, 25, 10, 255), IM_COL32(60, 25, 10, 255));
        for (float x = fireX0_; x <= fireX1_; x += 0.2f) {
            const float o = std::fmod(time_ * 0.05f, 0.2f);
            dl->AddCircle(xf.P(x + o, fireY0_ - 0.06f), 2.0f, kInk, 6, 1.0f);
        }
        dl->PushClipRect(mn(xf.P(set0 + 0.3f, 1.4f), xf.P(set1 - 0.3f, 0.35f)), mx(xf.P(set0 + 0.3f, 1.4f), xf.P(set1 - 0.3f, 0.35f)), true);
        drawParticles(dl, xf, Kind::Flame, s);
        dl->PopClipRect();
    }
    // inclined tube bank between the headers (always full of water, heated from below)
    const ImU32 tubeCol = lerpColor(kWater, IM_COL32(150, 190, 220, 255), 0.3f);
    for (int i = 0; i < 6; ++i) {
        const float yF = 2.45f - i * 0.17f, yR = 1.65f - i * 0.17f;
        dl->AddLine(xf.P(fh, yF), xf.P(rh, yR), kInk, std::max(2.5f, xf.L(0.08f)));
        dl->AddLine(xf.P(fh, yF), xf.P(rh, yR), tubeCol, std::max(1.5f, xf.L(0.05f)));
    }
    section(dl, xf, fh - 0.12f, 1.45f, fh + 0.05f, 2.6f, kMetal, thin, 3.0f);   // sinuous front header
    section(dl, xf, rh - 0.05f, 0.65f, rh + 0.12f, 1.8f, kMetal, thin, 3.0f);   // rear header
    // baffles making three gas passes
    for (float x : {3.2f, 5.6f}) {
        dl->AddLine(xf.P(x, 0.9f + (x - fh) * -0.12f), xf.P(x, setTop - 0.2f), kBrick, std::max(2.0f, xf.L(0.08f)));
    }
    // risers / downcomer to the drum
    {
        const ImVec2 r1[] = {{fh - 0.03f, 2.6f}, {fh - 0.03f, dY - dR}};
        pipe(dl, xf, r1, 2, kWater, 0.1f, 0.0f, flowAnim_, thin);
        const ImVec2 r2[] = {{rh + 0.03f, 1.8f}, {rh + 0.03f, dY}, {d1, dY}};
        pipe(dl, xf, r2, 3, kWater, 0.1f, 0.0f, flowAnim_, thin);
    }
    // steam drum
    box(dl, xf, d0, dY - dR, d1, dY + dR, fluid(s.pBoiler, pMax, 0.85f), 0, kInk, xf.L(dR));
    dl->PushClipRect(mn(xf.P(d0, waterY), xf.P(d1, dY - dR)), mx(xf.P(d0, waterY), xf.P(d1, dY - dR)), true);
    box(dl, xf, d0, dY - dR, d1, dY + dR, kWater, 0, kWater, xf.L(dR));
    drawParticles(dl, xf, Kind::Bubble, s);
    dl->PopClipRect();
    dl->AddRect(xf.P(d0, dY + dR), xf.P(d1, dY - dR), kInk, xf.L(dR), 0, lw * 1.3f);
    // gas outlet, economizer and chimney
    box(dl, xf, set1, 0.3f, set1 + 0.75f, 2.5f, fromVec(gasCool, 0.85f), thin);
    brick(dl, xf, 9.25f, groundY, 10.15f, smokeTop_ - 0.2f, thin);
    section(dl, xf, 9.15f, smokeTop_ - 0.2f, 10.25f, smokeTop_, kConcrete, thin, 4.0f);
    if (cfg.firebox.economizer.enabled) {
        econBank(dl, xf, set1 + 0.05f, 0.5f, set1 + 0.7f, 2.3f, s, thin, true);
        callouts_.push_back({12, set1 + 0.4f, 1.4f, 10.9f, -1.0f});
    }
    fan(dl, xf, 0.0f, 0.35f, 0.28f, static_cast<float>(time_ * 25.0 * std::min(1.0, s.fanPower / 3000.0)), thin);
    // mountings
    box(dl, xf, safetyX_ - 0.09f, dY + dR - 0.05f, safetyX_ + 0.09f, safetyY_, s.safetyOpen ? IM_COL32(240, 190, 90, 255) : kBrass, thin);
    box(dl, xf, whistleX_ - 0.06f, dY + dR - 0.05f, whistleX_ + 0.06f, whistleY_, s.controls.whistle > 0.01f ? IM_COL32(240, 200, 110, 255) : kBrass, thin);
    gaugeGlass(dl, xf, d0 - 0.12f, dY, waterY, thin);

    const ImU32 boilerSteam = fluid(s.pBoiler, pMax);
    if (cfg.firebox.superheater.enabled) {
        // superheater loops between the drum and the first gas pass
        const ImU32 shc = fromVec(blackbody(s.steamTemp + 380.0), 1.0f);
        for (int i = 0; i < 3; ++i) {
            const float y = 2.62f + i * 0.09f;
            dl->AddLine(xf.P(1.6f, y), xf.P(3.0f, y), shc, std::max(1.5f, xf.L(0.05f)));
        }
        const ImVec2 a[] = {{6.0f, dY + dR}, {6.0f, 4.15f}, {2.3f, 4.15f}, {2.3f, 2.8f}};
        pipe(dl, xf, a, 4, boilerSteam, 0.11f, flowAmt, flowAnim_, thin);
        const ImU32 sh = lerpColor(boilerSteam, IM_COL32(222, 140, 90, 255), static_cast<float>(std::min(1.0, s.superheat / 150.0)));
        const ImVec2 b[] = {{1.7f, 2.8f}, {1.7f, 2.95f}, {0.6f, 2.95f}, {0.6f, 3.98f}, {7.9f, 3.98f}, {7.9f, mainY}};
        pipe(dl, xf, b, 6, sh, 0.11f, flowAmt, flowAnim_, thin);
        mainX_ = 7.9f; mainCol_ = sh;
        callouts_.push_back({3, 2.4f, 2.7f, 7.9f, -1.0f});
    } else {
        const ImVec2 a[] = {{6.4f, dY + dR}, {6.4f, mainY}};
        pipe(dl, xf, a, 2, boilerSteam, 0.11f, flowAmt, flowAnim_, thin);
        mainX_ = 6.4f; mainCol_ = boilerSteam;
    }
    callouts_.push_back({1, 5.0f, dY - dR, 5.6f, -1.0f});
    callouts_.push_back({2, 2.6f, fireY0_ + 0.1f, 1.6f, -1.0f});
}

void EngineView::drawBoilerOnceThrough(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg, float mainY, float flowAmt) {
    // Two-pass (furnace + back pass) once-through boiler, drawn compressed in height:
    // water-wall tubes around a pulverised-coal furnace, pendant superheater at the
    // top, economizer in the back pass, start-up separator, no drum.
    const float lw = lw_, thin = std::max(1.0f, lw * 0.6f);
    const double pMax = s.safetySetAbs * 1.05;
    const float groundY = 0.0f;
    const float f0 = 0.9f, f1 = 4.2f, fBot = 0.35f, fTop = 3.6f;   // furnace
    const float b0 = 4.7f, b1 = 6.9f;                               // back pass
    const ImVec4 gasHot = blackbody(s.gasTemp), gasCool = blackbody(s.stackTemp + 280.0);
    smokeX_ = 9.7f; smokeTop_ = 9.9f;
    safetyX_ = 3.4f; safetyY_ = fTop + 0.75f;
    whistleX_ = 2.0f; whistleY_ = fTop + 0.7f;
    fireX0_ = f0 + 0.3f; fireX1_ = f1 - 0.3f; fireY0_ = 0.9f; fireY1_ = 2.6f;
    waterX0_ = waterX1_ = 0.0f; waterY0_ = 0.0f; waterTop_ = -1.0f;     // no water space: no bubbles
    heatX0_ = heatX1_ = 0.0f; heatY0_ = heatY1_ = -5.0f;
    feedInX_ = b0 + 0.05f; feedInY_ = 0.55f;

    // casing / steel structure
    box(dl, xf, f0 - 0.25f, groundY, b1 + 0.25f, fTop + 0.35f, IM_COL32(226, 220, 205, 255), lw);
    for (float x : {f0 - 0.25f, f1 + 0.25f, b1 + 0.25f})
        dl->AddLine(xf.P(x, groundY), xf.P(x, fTop + 0.35f), kInk, lw * 1.2f);
    // furnace gas space and back pass
    {
        const ImVec2 a = xf.P(f0, fTop), b = xf.P(f1, fBot);
        dl->AddRectFilledMultiColor(mn(a, b), mx(a, b), fromVec(gasHot, 0.75f), fromVec(gasHot, 0.75f),
                                    fromVec(gasHot, 0.95f), fromVec(gasHot, 0.95f));
        dl->PushClipRect(mn(a, b), mx(a, b), true);
        drawParticles(dl, xf, Kind::Flame, s);
        dl->PopClipRect();
        const ImVec2 c = xf.P(b0, fTop), d = xf.P(b1, fBot);
        dl->AddRectFilledMultiColor(mn(c, d), mx(c, d), fromVec(gasCool, 0.85f), fromVec(gasCool, 0.85f),
                                    fromVec(gasCool, 0.7f), fromVec(gasCool, 0.7f));
    }
    // water walls, glowing with the metal temperature
    const float hotness = static_cast<float>(std::clamp((s.otMetalT - 650.0) / 300.0, 0.0, 1.0));
    const ImU32 wallCol = lerpColor(IM_COL32(120, 130, 140, 255), IM_COL32(230, 90, 40, 255), hotness);
    for (int side = 0; side < 2; ++side) {
        const float xw = side == 0 ? f0 : f1;
        for (int k = 0; k < 4; ++k) {
            const float x = xw + (side == 0 ? 1.0f : -1.0f) * (0.04f + 0.06f * k);
            dl->AddLine(xf.P(x, fBot), xf.P(x, fTop), wallCol, std::max(1.5f, xf.L(0.04f)));
        }
    }
    for (int k = 0; k < 3; ++k) {   // spiral-wound lower furnace (hint)
        const float y = 0.6f + k * 0.35f;
        dl->AddLine(xf.P(f0, y), xf.P(f1, y + 0.25f), lerpColor(wallCol, kInk, 0.3f), 1.0f);
    }
    // pulverised-coal burners on the front wall
    const float fl = static_cast<float>(std::min(1.0, s.burnRate / std::max(1e-3, cfg.firebox.maxFiringRate)));
    for (int k = 0; k < 3; ++k) {
        const float y = 0.9f + k * 0.45f;
        box(dl, xf, f0 - 0.35f, y - 0.1f, f0, y + 0.1f, kMetal, thin);
        if (fl > 0.02f) {
            const ImVec2 a = xf.P(f0, y - 0.1f), b = xf.P(f0, y + 0.1f), c = xf.P(f0 + 0.4f + 1.4f * fl, y);
            dl->AddTriangleFilled(a, b, c, fromVec(gasHot, 0.9f));
        }
    }
    // pendant superheater from the roof, coloured by the steam outlet temperature
    const ImU32 shc = fromVec(blackbody(s.otOutletT + 350.0), 1.0f);
    for (int k = 0; k < 5; ++k) {
        const float x = 2.4f + k * 0.35f;
        dl->AddLine(xf.P(x, fTop), xf.P(x, fTop - 1.0f), kInk, std::max(2.5f, xf.L(0.07f)));
        dl->AddLine(xf.P(x, fTop), xf.P(x, fTop - 1.0f), shc, std::max(1.5f, xf.L(0.045f)));
    }
    // back pass: horizontal superheater bank and the economizer
    for (float y = 2.4f; y < fTop - 0.15f; y += 0.18f)
        dl->AddLine(xf.P(b0 + 0.1f, y), xf.P(b1 - 0.1f, y), shc, std::max(1.5f, xf.L(0.04f)));
    if (cfg.firebox.economizer.enabled) {
        econBank(dl, xf, b0 + 0.08f, fBot + 0.15f, b1 - 0.08f, 1.9f, s, thin, false);
        callouts_.push_back({12, b0 + 0.8f, 1.0f, 10.9f, -1.0f});
    }
    // division wall, flue to the chimney, fans
    section(dl, xf, f1 + 0.1f, fBot + 0.6f, b0 - 0.1f, fTop + 0.3f, IM_COL32(200, 190, 170, 255), thin, 4.0f);
    box(dl, xf, b1 + 0.25f, 0.3f, 9.25f, 0.9f, fromVec(gasCool, 0.85f), thin);
    brick(dl, xf, 9.25f, groundY, 10.15f, smokeTop_ - 0.2f, thin);
    section(dl, xf, 9.15f, smokeTop_ - 0.2f, 10.25f, smokeTop_, kConcrete, thin, 4.0f);
    const float fanAng = static_cast<float>(time_ * 25.0 * std::min(1.0, s.fanPower / 3000.0));
    fan(dl, xf, 8.2f, 0.6f, 0.26f, fanAng, thin);   // induced draught
    fan(dl, xf, 0.3f, 0.35f, 0.26f, fanAng, thin);  // forced draught
    // outlet header, relief valve, whistle, start-up separator with its bypass
    const ImU32 steamCol = fluid(s.pBoiler, pMax);
    box(dl, xf, 2.2f, fTop + 0.35f, 4.1f, fTop + 0.6f, steamCol, thin, kInk, xf.L(0.12f));
    box(dl, xf, safetyX_ - 0.09f, fTop + 0.6f, safetyX_ + 0.09f, safetyY_, s.safetyOpen ? IM_COL32(240, 190, 90, 255) : kBrass, thin);
    box(dl, xf, whistleX_ - 0.06f, fTop + 0.6f, whistleX_ + 0.06f, whistleY_, s.controls.whistle > 0.01f ? IM_COL32(240, 200, 110, 255) : kBrass, thin);
    box(dl, xf, 7.35f, 1.6f, 7.75f, 3.2f, s.otBypass > 1e-3 ? kWater : steamCol, thin, kInk, xf.L(0.18f));
    {
        const ImVec2 bp[] = {{7.55f, 1.6f}, {7.55f, 0.15f}, {8.6f, 0.15f}, {8.6f, -0.2f}};
        pipe(dl, xf, bp, 4, kWater, 0.06f, static_cast<float>(std::min(1.0, s.otBypass / 0.5)), flowAnim_, thin);
    }
    callouts_.push_back({1, 1.6f, fTop - 0.4f, 1.6f, 3.9f});
    callouts_.push_back({2, 1.5f, 1.35f, 1.6f, -1.0f});
    callouts_.push_back({3, 3.1f, fTop - 0.6f, 7.9f, -1.0f});

    // steam from the outlet header to the main
    const ImVec2 a[] = {{4.1f, fTop + 0.48f}, {7.55f, fTop + 0.48f}, {7.55f, 3.2f}};
    pipe(dl, xf, a, 3, steamCol, 0.12f, flowAmt, flowAnim_, thin);
    const ImVec2 b[] = {{7.55f, fTop + 0.48f}, {7.9f, fTop + 0.48f}, {7.9f, mainY}};
    pipe(dl, xf, b, 3, steamCol, 0.12f, flowAmt, flowAnim_, thin);
    mainX_ = 7.9f; mainCol_ = steamCol;
}

void EngineView::drawTurbine(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg, float mainY, float flowAmt, float valveX) {
    (void)cfg;
    const float lw = lw_, thin = std::max(1.0f, lw * 0.6f);
    const double pMax = s.safetySetAbs * 1.05;
    const float sh = 1.55f;                       // shaft centre (same as the alternator)
    const float x0 = 13.2f, x1 = 17.6f;           // HP inlet end, LP exhaust end
    const float r0 = 0.42f, r1 = 1.0f;            // casing radius at the ends
    auto rad = [&](float x) { return r0 + (r1 - r0) * (x - x0) / (x1 - x0); };
    turbExX_ = x1 - 0.35f; turbExY_ = sh - r1;
    turbShaftEnd_ = x1 + 0.6f;
    drainFrontX_ = drainRearX_ = x0; drainY_ = -100.0f;

    // foundation block over the pit, bearing pedestals
    section(dl, xf, 12.0f, -1.35f, 16.4f, sh - r1 - 0.05f, kConcrete, thin, 7.0f);
    for (float x : {x0 - 0.45f, x1 + 0.35f}) {
        box(dl, xf, x - 0.22f, sh - r1 - 0.05f, x + 0.22f, sh - 0.05f, kMetal, thin);
        box(dl, xf, x - 0.17f, sh - 0.12f, x + 0.17f, sh + 0.16f, kMetal, thin, kInk, xf.L(0.03f));
    }
    // shaft
    dl->AddLine(xf.P(x0 - 0.75f, sh), xf.P(turbShaftEnd_, sh), kInk, xf.L(0.12f) + 2.0f);
    dl->AddLine(xf.P(x0 - 0.75f, sh), xf.P(turbShaftEnd_, sh), kMetal, xf.L(0.12f));

    // steam path inside the casing: slices tinted from the inlet to the exhaust pressure
    const int nSl = 24;
    for (int i = 0; i < nSl; ++i) {
        const float xa = x0 + (x1 - x0) * i / nSl, xb = x0 + (x1 - x0) * (i + 1) / nSl;
        const double t = (i + 0.5) / nSl;
        const double p = s.turbP1 * std::pow(std::max(1e-3, s.turbP2 / std::max(1.0, s.turbP1)), t);   // ~ geometric drop
        const ImU32 c = fluid(p, pMax, 0.9f);
        const ImVec2 q[4] = {xf.P(xa, sh + rad(xa)), xf.P(xb, sh + rad(xb)), xf.P(xb, sh - rad(xb)), xf.P(xa, sh - rad(xa))};
        dl->AddConvexPolyFilled(q, 4, c);
    }
    // rotor drum, stepped
    for (int k = 0; k < 3; ++k) {
        const float a = x0 + 0.15f + k * (x1 - x0 - 0.3f) / 3.0f, b = x0 + 0.15f + (k + 1) * (x1 - x0 - 0.3f) / 3.0f;
        box(dl, xf, a, sh - 0.22f - 0.05f * k, b, sh + 0.22f + 0.05f * k, kMetal, thin);
    }
    // blade rows: fixed (on the casing) and moving (on the drum), longer towards the exhaust
    const int rows = 14;
    const float spin = static_cast<float>(s.genAngle);
    for (int i = 0; i < rows; ++i) {
        const float x = x0 + 0.3f + (x1 - x0 - 0.6f) * i / (rows - 1);
        const int k = std::min(2, static_cast<int>((x - x0 - 0.15f) / ((x1 - x0 - 0.3f) / 3.0f)));
        const float rr = 0.22f + 0.05f * k, rc = rad(x) - 0.04f;
        const bool moving = (i % 2) == 1;
        for (int side = -1; side <= 1; side += 2) {
            const float ya = sh + side * (moving ? rr : rc), yb = sh + side * (moving ? rc - 0.05f : rr + 0.05f);
            dl->AddLine(xf.P(x, ya), xf.P(x, yb), moving ? IM_COL32(110, 110, 120, 255) : kInk, std::max(1.5f, xf.L(0.05f)));
            if (moving) {   // shimmer of the passing blades
                const float ph = std::fmod(spin * 7.0f + i * 0.9f, 1.0f);
                const float ym = ya + (yb - ya) * ph;
                dl->AddCircleFilled(xf.P(x, ym), std::max(1.2f, xf.L(0.03f)), IM_COL32(230, 230, 240, 200), 6);
            }
        }
    }
    // casing (sectioned walls), inlet belt and exhaust hood
    const ImVec2 top[2] = {xf.P(x0, sh + r0), xf.P(x1, sh + r1)};
    const ImVec2 bot[2] = {xf.P(x0, sh - r0), xf.P(x1, sh - r1)};
    dl->AddLine(top[0], top[1], kInk, xf.L(0.1f) + 2.0f);
    dl->AddLine(bot[0], bot[1], kInk, xf.L(0.1f) + 2.0f);
    dl->AddLine(top[0], top[1], kMetal, xf.L(0.1f));
    dl->AddLine(bot[0], bot[1], kMetal, xf.L(0.1f));
    section(dl, xf, x0 - 0.15f, sh - r0 - 0.05f, x0, sh + r0 + 0.05f, kMetal, thin, 3.0f);
    section(dl, xf, x0 + 0.05f, sh + r0, x0 + 0.55f, sh + r0 + 0.3f, kMetal, thin, 3.0f);   // inlet belt
    box(dl, xf, x1 - 0.8f, sh - r1 - 0.02f, x1 + 0.1f, sh + r1 + 0.05f, 0, lw);
    box(dl, xf, x1 - 0.8f, turbExY_ - 0.05f, x1 + 0.1f, sh - r1 + 0.15f, fluid(s.turbP2, 2.5e5), thin);   // exhaust hood

    // steam main through the governor valve into the inlet belt
    {
        const ImVec2 m[] = {{valveX, mainY}, {x0 + 0.3f, mainY}, {x0 + 0.3f, sh + r0 + 0.3f}};
        pipe(dl, xf, m, 3, fluid(s.turbP1, pMax), 0.13f, flowAmt, flowAnim_, thin);
        valveSymbol(dl, xf, valveX, mainY, 0.2f, false, s.overspeedTrip ? IM_COL32(220, 70, 50, 255) : kBrass, lw);
        // oil-relay governor: servo cylinder above the valve, piston showing the valve lift
        const float g = static_cast<float>(std::clamp(s.governorThrottle, 0.0, 1.0));
        box(dl, xf, valveX - 0.18f, mainY + 0.35f, valveX + 0.18f, mainY + 1.05f, kMetal, thin);
        section(dl, xf, valveX - 0.16f, mainY + 0.42f + 0.5f * g, valveX + 0.16f, mainY + 0.52f + 0.5f * g, kBrass, thin, 3.0f);
        dl->AddLine(xf.P(valveX, mainY + 0.35f), xf.P(valveX, mainY + 0.05f), kInk, 1.4f);
        // speed signal from the shaft (governor drive)
        for (float t = 0; t < 1.0f; t += 0.08f) {
            const float t2 = std::min(1.0f, t + 0.04f);
            const ImVec2 a = xf.P(x0 - 0.45f, sh + 0.2f), b = xf.P(valveX + 0.18f, mainY + 0.7f);
            dl->AddLine(ImVec2(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t), ImVec2(a.x + (b.x - a.x) * t2, a.y + (b.y - a.y) * t2), kInkSoft, 1.0f);
        }
        callouts_.push_back({4, valveX - 0.15f, mainY - 0.1f, 11.55f, 3.9f});
    }
    callouts_.push_back({5, x0 + 0.9f, sh + rad(x0 + 0.9f), x0 + 0.9f, 3.6f});
    callouts_.push_back({6, x1 - 1.3f, sh + 0.45f, x1 - 1.0f, 3.6f});
    callouts_.push_back({7, x0 - 0.6f, sh, 12.2f, -0.75f});
}

// ---------------------------------------------------------------------------
void EngineView::drawKey(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg) {
    // key / legend box in the upper-left corner of the sheet
    const ImVec2 k0 = xf.P(-1.9f, 10.9f);
    const float fs = std::clamp(xf.s * 0.42f, 10.0f, ImGui::GetFontSize());
    const float lh = fs * 1.25f;
    char rows[16][96];
    int n = 0;
    auto add = [&](const char* fmt, auto... args) { std::snprintf(rows[n], sizeof rows[n], fmt, args...); ++n; };
    {
        const char* bn = cfg.boilerType == BoilerType::Lancashire ? "Lancashire boiler" :
                         cfg.boilerType == BoilerType::Locomotive ? "Loco-type boiler" :
                         cfg.boilerType == BoilerType::ScotchMarine ? "Scotch boiler" :
                         cfg.boilerType == BoilerType::WaterTube ? "Water-tube boiler" : "Once-through boiler";
        if (cfg.boilerCount > 1) add(" 1  %d x %-15s%.1f bar", cfg.boilerCount, bn, (s.pBoiler - kPatm) / 1e5);
        else add(" 1  %-19s%.1f bar, %.0f C", bn, (s.pBoiler - kPatm) / 1e5, s.tBoiler - 273.15);
    }
    add(" 2  Furnace             %.0f C, %.0f kg/h coal", s.gasTemp - 273.15, s.burnRate * 3600.0);
    if (s.isOnceThrough) add(" 3  Superheater         %.0f C, walls %.0f C", s.otOutletT - 273.15, s.otMetalT - 273.15);
    else if (cfg.firebox.superheater.enabled) add(" 3  Superheater         +%.0f K -> %.0f C", s.superheat, s.steamTemp - 273.15);
    add(" 4  Stop valve/governor %.0f %% open", s.effectiveRegulator * 100.0);
    if (s.isTurbine) {
        add(" 5  Steam turbine       %.1f -> %.2f bar", s.turbP1 / 1e5, s.turbP2 / 1e5);
        add(" 6  Blading             eta %.0f %%, x %.2f", s.turbEta * 100.0, s.turbX2);
    } else if (s.layout == Layout::TandemCompound) {
        add(" 5  LP cylinder         cut-off %.0f %%", s.cutoffLP * 100.0);
        add(" 6  HP cylinder         cut-off %.0f %%", s.cutoff * 100.0);
    } else {
        add(" 5  %s  cut-off %.0f %%", s.layout == Layout::Twin ? "Twin cylinders  " : "Cylinder        ", s.cutoff * 100.0);
    }
    if (s.isTurbine) add(" 7  Rotor               %.0f rpm", s.rpm);
    else add(" 7  Flywheel            %.1f rpm, piston %.1f m/s", s.rpm, s.pistonSpeed);
    if (s.condensing) add(" 8  Condenser           %.2f bar abs", s.pCondenser / 1e5);
    else add(" 8  Exhaust to air      %.2f bar abs", s.pExhaust / 1e5);
    if (cfg.feedHeater.enabled) add(" 9  Feed heater         feed %.0f C", s.feedTemp - 273.15);
    add("10  Alternator          %.0f kW, %.2f Hz, %.0f V", s.genPower / 1e3, s.genFreq, s.genVoltage);
    add("11  Lamps               %s", s.breakerClosed && s.controls.lamps ? "lit" : "off");
    if (cfg.firebox.economizer.enabled) add("12  Economizer          feed %.0f C", s.feedTempBoiler - 273.15);

    float w = 0;
    for (int i = 0; i < n; ++i) w = std::max(w, ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0.0f, rows[i]).x);
    const ImVec2 b0 = k0, b1(k0.x + w + 16, k0.y + lh * (n + 1) + 10);
    dl->AddRectFilled(b0, b1, IM_COL32(244, 238, 222, 245));
    dl->AddRect(b0, b1, kInk, 0, 0, lw_);
    text(dl, ImVec2(b0.x + 8, b0.y + 5), "KEY", kInk, fs);
    dl->AddLine(ImVec2(b0.x, b0.y + lh + 6), ImVec2(b1.x, b0.y + lh + 6), kInk, 1.0f);
    for (int i = 0; i < n; ++i) text(dl, ImVec2(b0.x + 8, b0.y + lh * (i + 1) + 9), rows[i], kInk, fs);
}

void EngineView::drawTitleBlock(ImDrawList* dl, const Xf& xf, const Snapshot& s, const EngineConfig& cfg) {
    const ImVec2 a = xf.P(21.9f, -1.0f), b = xf.P(27.6f, -3.05f);
    const ImVec2 lo = mn(a, b), hi = mx(a, b);
    dl->AddRectFilled(lo, hi, IM_COL32(244, 238, 222, 255));
    dl->AddRect(lo, hi, kInk, 0, 0, lw_);
    const float h = (hi.y - lo.y) / 3.0f;
    const float fs = std::clamp(std::min(h * 0.62f, (hi.x - lo.x) / 24.0f), 8.0f, ImGui::GetFontSize());
    dl->AddLine(ImVec2(lo.x, lo.y + h), ImVec2(hi.x, lo.y + h), kInk, 1.0f);
    dl->AddLine(ImVec2(lo.x, lo.y + 2 * h), ImVec2(hi.x, lo.y + 2 * h), kInk, 1.0f);
    text(dl, ImVec2(lo.x + 6, lo.y + (h - fs) * 0.5f), "POWER HOUSE - SECTION", kInk, fs);
    char buf[96];
    const char* shortLayout = cfg.primeMover == PrimeMover::Turbine ? "Steam turbine"
                              : cfg.layout == Layout::TandemCompound ? "Tandem compound"
                              : (cfg.layout == Layout::Twin ? "Twin cylinder" : "Single cylinder");
    std::snprintf(buf, sizeof buf, "%s, %.0f rpm%s", shortLayout, cfg.ratedEngineRpm(),
                  cfg.directCoupled() ? ", direct" : ", belt");
    text(dl, ImVec2(lo.x + 6, lo.y + h + (h - fs) * 0.5f), buf, kInk, fs);
    std::snprintf(buf, sizeof buf, "t = %.0f s    %.2f kWh", s.time, s.energyKWh);
    text(dl, ImVec2(lo.x + 6, lo.y + 2 * h + (h - fs) * 0.5f), buf, kInkSoft, fs);
}

// ---------------------------------------------------------------------------
void EngineView::drawCylinderDetail(ImDrawList* dl, ImVec2 p0, ImVec2 size, const Snapshot& s, const EngineConfig& cfg, int cyl) {
    const CylinderSnap& c = s.cyl[cyl];
    const double pMax = s.safetySetAbs * 1.05;
    const bool lp = s.layout == Layout::TandemCompound && cyl == 1;
    const CylinderConfig& cc = lp ? cfg.lp : cfg.hp;
    const ValveGearConfig& vg = cc.valve;
    const ImVec2 p1(p0.x + size.x, p0.y + size.y);
    dl->AddRectFilled(p0, p1, IM_COL32(244, 238, 222, 250));
    dl->AddRect(p0, p1, kInk, 0, 0, lw_);
    const float fs = std::clamp(std::min(size.y * 0.11f, size.x / 26.0f), 8.0f, ImGui::GetFontSize());

    const char* letter = cyl == 0 ? "A" : "B";
    const char* name = s.layout == Layout::TandemCompound ? (cyl == 0 ? "HP CYLINDER" : "LP CYLINDER")
                                                          : (cyl == 0 ? "CYLINDER 1" : "CYLINDER 2");
    char title[96];
    std::snprintf(title, sizeof title, "DETAIL %s - %s", letter, name);
    text(dl, ImVec2(p0.x + 6, p0.y + 4), title, kInk, fs);
    char vals[96];
    std::snprintf(vals, sizeof vals, "crank %.2f | head %.2f bar g", (c.pCrank - kPatm) / 1e5, (c.pHead - kPatm) / 1e5);
    text(dl, ImVec2(p0.x + 6, p1.y - fs - 4), vals, kInkSoft, fs);

    // local layout (pixels)
    const float m = 12.0f;
    const float cx0 = p0.x + m + 18.0f, cx1 = p1.x - m;
    const float top = p0.y + fs + 10.0f, bot = p1.y - fs - 10.0f;
    const float cylT = top + (bot - top) * 0.45f, cylB = bot;
    const float wall = 4.0f;
    const float pist = 9.0f;
    const float inner = (cx1 - cx0) - pist;
    const float xp = cx1 - pist * 0.5f - static_cast<float>(c.piston / cc.stroke) * inner * 0.9f - inner * 0.05f;
    // casing
    dl->AddRectFilled(ImVec2(cx0 - wall, cylT - wall), ImVec2(cx1 + wall, cylB + wall), kMetal);
    hatch(dl, ImVec2(cx0 - wall, cylT - wall), ImVec2(cx1 + wall, cylB + wall), 3.0f, kHatch);
    dl->AddRectFilled(ImVec2(cx0, cylT), ImVec2(xp - pist * 0.5f, cylB), fluid(c.pCrank, pMax));
    dl->AddRectFilled(ImVec2(xp + pist * 0.5f, cylT), ImVec2(cx1, cylB), fluid(c.pHead, pMax));
    dl->AddRectFilled(ImVec2(xp - pist * 0.5f, cylT), ImVec2(xp + pist * 0.5f, cylB), kMetal);
    hatch(dl, ImVec2(xp - pist * 0.5f, cylT), ImVec2(xp + pist * 0.5f, cylB), 3.0f, kHatch);
    dl->AddRect(ImVec2(cx0 - wall, cylT - wall), ImVec2(cx1 + wall, cylB + wall), kInk, 0, 0, lw_);
    dl->AddRect(ImVec2(cx0, cylT), ImVec2(cx1, cylB), kInk, 0, 0, 1.0f);
    dl->AddLine(ImVec2(p0.x + 6, (cylT + cylB) * 0.5f), ImVec2(xp, (cylT + cylB) * 0.5f), kInk, 3.0f);

    // valve face with ports and the D slide valve (to scale)
    const float k = std::min(400.0f, (cx1 - cx0) * 0.55f / static_cast<float>(2.0 * (vg.portWidth + vg.steamLap) + 0.05));
    const float cxm = (cx0 + cx1) * 0.5f;
    const float e = 0.022f * k, b = 0.010f * k, pw = static_cast<float>(vg.portWidth) * k, lap = static_cast<float>(vg.steamLap) * k;
    const float face = cylT - wall;
    const float chestTop = top;
    const double pSrc = lp ? s.pReceiver : s.pChest;
    const ImVec2 ch0(cxm - e / 2 - b - pw - lap - 30, chestTop), ch1(cxm + e / 2 + b + pw + lap + 30, face);
    dl->AddRectFilled(ch0, ch1, fluid(pSrc, pMax));
    dl->AddRect(ch0, ch1, kInk, 0, 0, 1.0f);
    const ImU32 portC = fluid(c.pCrank, pMax), portH = fluid(c.pHead, pMax);
    dl->AddRectFilled(ImVec2(cxm - e / 2 - b - pw, face), ImVec2(cxm - e / 2 - b, cylT), portC);
    dl->AddRectFilled(ImVec2(cxm + e / 2 + b, face), ImVec2(cxm + e / 2 + b + pw, cylT), portH);
    const double pOut = (s.layout == Layout::TandemCompound && cyl == 0) ? s.pReceiver : s.pExhaust;
    const ImU32 exC = fluid(pOut, 2.5e5);
    dl->AddRectFilled(ImVec2(cxm - e / 2, face), ImVec2(cxm + e / 2, cylT), exC);
    const float shift = -static_cast<float>(c.valve) * k;
    const float outer = e / 2 + b + pw + lap, cav = e / 2 + b + static_cast<float>(vg.exhaustLap) * k;
    const ImVec2 v0(cxm - outer + shift, face - std::min(18.0f, (face - chestTop) * 0.8f)), v1(cxm + outer + shift, face);
    dl->AddRectFilled(v0, v1, kBrass);
    hatch(dl, v0, v1, 3.0f, kHatch);
    dl->AddRectFilled(ImVec2(cxm - cav + shift, v0.y + (v1.y - v0.y) * 0.5f), ImVec2(cxm + cav + shift, face), exC);
    dl->AddRect(v0, v1, kInk, 0, 0, 1.0f);
}

} // namespace steam

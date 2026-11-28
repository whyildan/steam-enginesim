#include "app/Widgets.h"

#include "physics/IF97.h"
#include "physics/SteamTables.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <complex>
#include <cstdio>

namespace steam::ui {

namespace {
constexpr float kPi = 3.14159265f;

ImU32 rgba(float r, float g, float b, float a = 1.0f) {
    return ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, a));
}

void fft(std::vector<std::complex<float>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const float ang = -2.0f * kPi / static_cast<float>(len);
        const std::complex<float> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.0f, 0.0f);
            for (size_t j = 0; j < len / 2; ++j) {
                const auto u = a[i + j], v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}
} // namespace

ImU32 withAlpha(ImU32 c, float a) {
    ImVec4 v = ImGui::ColorConvertU32ToFloat4(c);
    v.w *= a;
    return ImGui::ColorConvertFloat4ToU32(v);
}

ImU32 lerpColor(ImU32 a, ImU32 b, float t) {
    ImVec4 x = ImGui::ColorConvertU32ToFloat4(a), y = ImGui::ColorConvertU32ToFloat4(b);
    t = std::clamp(t, 0.0f, 1.0f);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t,
                                                 x.z + (y.z - x.z) * t, x.w + (y.w - x.w) * t));
}

ImU32 pressureColor(double pAbs, double pMax, float alpha) {
    float t = static_cast<float>((pAbs - 101325.0) / std::max(1.0, pMax - 101325.0));
    t = std::clamp(t, -0.15f, 1.1f);
    // vacuum: deep blue, atm: slate, then cyan -> yellow -> orange -> red
    struct Stop { float t, r, g, b; };
    static const Stop stops[] = {{-0.15f, 0.10f, 0.15f, 0.45f}, {0.0f, 0.30f, 0.38f, 0.50f},
                                 {0.25f, 0.20f, 0.70f, 0.85f}, {0.55f, 0.95f, 0.90f, 0.35f},
                                 {0.80f, 1.00f, 0.55f, 0.15f}, {1.10f, 0.95f, 0.15f, 0.10f}};
    for (size_t i = 0; i + 1 < std::size(stops); ++i) {
        if (t <= stops[i + 1].t) {
            const float u = (t - stops[i].t) / (stops[i + 1].t - stops[i].t);
            return rgba(stops[i].r + (stops[i + 1].r - stops[i].r) * u,
                        stops[i].g + (stops[i + 1].g - stops[i].g) * u,
                        stops[i].b + (stops[i + 1].b - stops[i].b) * u, alpha);
        }
    }
    return rgba(0.95f, 0.15f, 0.1f, alpha);
}

ImVec4 blackbody(double T) {
    // Tanner Helland's fit of Planckian locus (1000..40000 K), dimmed below 1000 K
    const double t = std::clamp(T, 600.0, 12000.0) / 100.0;
    double r, g, b;
    if (t <= 66) {
        r = 255;
        g = 99.4708025861 * std::log(t) - 161.1195681661;
        b = t <= 19 ? 0 : 138.5177312231 * std::log(t - 10) - 305.0447927307;
    } else {
        r = 329.698727446 * std::pow(t - 60, -0.1332047592);
        g = 288.1221695283 * std::pow(t - 60, -0.0755148492);
        b = 255;
    }
    const double dim = std::clamp((T - 650.0) / 500.0, 0.0, 1.0);
    auto c = [](double v) { return static_cast<float>(std::clamp(v, 0.0, 255.0) / 255.0); };
    return ImVec4(c(r) * static_cast<float>(dim), c(g) * static_cast<float>(dim * dim), c(b) * static_cast<float>(dim * dim), 1.0f);
}

namespace {
// "Nice" tick step (1, 2, 2.5 or 5 x 10^n) for about `count` intervals.
float niceStep(float range, int count) {
    const float raw = range / static_cast<float>(std::max(1, count));
    const float mag = std::pow(10.0f, std::floor(std::log10(raw)));
    const float n = raw / mag;
    const float f = n < 1.5f ? 1.0f : (n < 2.25f ? 2.0f : (n < 3.5f ? 2.5f : (n < 7.5f ? 5.0f : 10.0f)));
    return f * mag;
}
} // namespace

void DialGauge(const DialSpec& d, float width) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* font = ImGui::GetFont();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const float lineH = ImGui::GetTextLineHeight();
    const float radius = std::max(30.0f, width * 0.5f - 5.0f);
    const ImVec2 size(width, radius * 2.0f + 10.0f + lineH);
    const ImVec2 c(p0.x + width * 0.5f, p0.y + radius + 4.0f);
    const float a0 = kPi * 0.75f, a1 = kPi * 2.25f;
    const float span = std::max(1e-6f, d.maxV - d.minV);
    auto angleOf = [&](float v) { return a0 + (a1 - a0) * std::clamp((v - d.minV) / span, -0.02f, 1.04f); };
    auto polar = [&](float a, float r) { return ImVec2(c.x + std::cos(a) * r, c.y + std::sin(a) * r); };

    dl->AddCircleFilled(c, radius + 3.0f, IM_COL32(150, 120, 60, 255), 48);   // brass bezel
    dl->AddCircleFilled(c, radius, IM_COL32(238, 232, 214, 255), 48);         // dial face
    auto band = [&](float from, float to, ImU32 col) {
        from = std::max(from, d.minV);
        to = std::min(to, d.maxV);
        if (to <= from) return;
        dl->PathArcTo(c, radius * 0.86f, angleOf(from), angleOf(to), 24);
        dl->PathStroke(col, 0, radius * 0.10f);
    };
    if (d.greenHi > d.greenLo) band(d.greenLo, d.greenHi, IM_COL32(60, 160, 70, 255));
    band(d.redAbove, d.maxV, IM_COL32(200, 30, 30, 255));
    band(d.minV, d.redBelow, IM_COL32(200, 30, 30, 255));

    // ticks + numbers on a "nice" scale
    const float step = niceStep(span, radius < 60.0f ? 4 : 5);
    const float minor = step / 5.0f;
    const float fontSz = std::clamp(radius * 0.20f, 9.0f, ImGui::GetFontSize());
    const bool intLabels = std::abs(step - std::round(step)) < 1e-3f;
    const float first = std::ceil(d.minV / minor - 1e-3f) * minor;
    for (float v = first; v <= d.maxV + minor * 0.01f; v += minor) {
        const float q = v / step;   // majors sit on whole multiples of the step
        const bool major = std::abs(q - std::round(q)) < 1e-3f;
        const float a = angleOf(v);
        dl->AddLine(polar(a, radius * (major ? 0.72f : 0.81f)), polar(a, radius * 0.92f), IM_COL32(30, 30, 30, 255),
                    major ? 2.0f : 1.0f);
        if (major) {
            char buf[16];
            if (intLabels || std::abs(v - std::round(v)) < 1e-3f) std::snprintf(buf, sizeof buf, "%d", static_cast<int>(std::lround(v)));
            else std::snprintf(buf, sizeof buf, "%.1f", v);
            const ImVec2 ts = font->CalcTextSizeA(fontSz, FLT_MAX, 0.0f, buf);
            const ImVec2 pt = polar(a, radius * 0.56f);
            dl->AddText(font, fontSz, ImVec2(pt.x - ts.x * 0.5f, pt.y - ts.y * 0.5f), IM_COL32(40, 40, 40, 255), buf);
        }
    }

    // value readout in the free gap at the bottom of the dial
    char vb[32];
    std::snprintf(vb, sizeof vb, "%.*f %s", d.decimals, d.value, d.unit);
    const ImVec2 vs = font->CalcTextSizeA(fontSz, FLT_MAX, 0.0f, vb);
    const ImVec2 vb0(c.x - vs.x * 0.5f - 3, c.y + radius * 0.60f), vb1(c.x + vs.x * 0.5f + 3, c.y + radius * 0.60f + vs.y + 2);
    dl->AddRectFilled(vb0, vb1, IM_COL32(25, 25, 25, 255), 2.0f);
    dl->AddText(font, fontSz, ImVec2(vb0.x + 3, vb0.y + 1), IM_COL32(255, 230, 160, 255), vb);

    // needle
    const float a = angleOf(d.value);
    dl->AddLine(polar(a + kPi, radius * 0.15f), polar(a, radius * 0.88f), IM_COL32(20, 20, 20, 255), 3.0f);
    dl->AddCircleFilled(c, radius * 0.07f, IM_COL32(60, 50, 30, 255));

    const ImVec2 ls = ImGui::CalcTextSize(d.label);
    dl->AddText(ImVec2(c.x - ls.x * 0.5f, p0.y + radius * 2.0f + 9.0f), ImGui::GetColorU32(ImGuiCol_Text), d.label);
    ImGui::Dummy(size);
}

void GaugeGlass(const char* label, float level, float apparent, float crown, float width, float height) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    // glass shows 40%..100% of boiler diameter
    const float lo = 0.40f, hi = 1.0f;
    auto yOf = [&](float f) { return p0.y + height - (std::clamp(f, lo, hi) - lo) / (hi - lo) * height; };
    const ImVec2 a(p0.x + 6, p0.y), b(p0.x + width - 6, p0.y + height);
    dl->AddRectFilled(ImVec2(a.x - 4, a.y - 6), ImVec2(b.x + 4, b.y + 6), IM_COL32(150, 120, 60, 255), 3.0f);
    dl->AddRectFilled(a, b, IM_COL32(225, 235, 240, 255));
    const float yl = yOf(apparent);
    dl->AddRectFilledMultiColor(ImVec2(a.x, yl), b, IM_COL32(60, 120, 200, 255), IM_COL32(60, 120, 200, 255),
                                IM_COL32(30, 70, 150, 255), IM_COL32(30, 70, 150, 255));
    // diagonal stripes behind glass (classic Klinger glass): refracted by water
    for (float y = a.y + 4; y < b.y; y += 9) dl->AddLine(ImVec2(a.x, y), ImVec2(b.x, y + 6), IM_COL32(0, 0, 0, y > yl ? 70 : 25));
    // true level marker and crown sheet line
    dl->AddLine(ImVec2(a.x - 8, yOf(level)), ImVec2(a.x, yOf(level)), IM_COL32(255, 255, 255, 200), 2.0f);
    dl->AddLine(ImVec2(a.x - 6, yOf(crown)), ImVec2(b.x + 6, yOf(crown)), IM_COL32(220, 40, 40, 255), 2.0f);
    const ImVec2 ls = ImGui::CalcTextSize(label);
    dl->AddText(ImVec2(p0.x + width * 0.5f - ls.x * 0.5f, b.y + 8), ImGui::GetColorU32(ImGuiCol_Text), label);
    ImGui::Dummy(ImVec2(width, height + 26));
}

void Lamp(const char* label, bool on, ImU32 onColor) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float r = 7.0f;
    const ImVec2 c(p.x + r + 1, p.y + ImGui::GetTextLineHeight() * 0.5f + 1);
    if (on) dl->AddCircleFilled(c, r + 4, withAlpha(onColor, 0.35f));
    dl->AddCircleFilled(c, r, on ? onColor : IM_COL32(60, 60, 60, 255));
    dl->AddCircle(c, r, IM_COL32(20, 20, 20, 255));
    ImGui::Dummy(ImVec2(2 * r + 6, 2 * r));
    ImGui::SameLine();
    ImGui::TextUnformatted(label);
}

void FrequencyReeds(const char* label, float freq, ImVec2 size) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + size.x, p0.y + size.y);
    dl->AddRectFilled(p0, p1, IM_COL32(28, 28, 30, 255), 4.0f);
    const int n = 21;
    const float t = static_cast<float>(ImGui::GetTime());
    const float top = p0.y + 16.0f, bottom = p1.y - 4.0f;
    for (int i = 0; i < n; ++i) {
        const float f = 45.0f + 0.5f * i;
        const float d = freq - f;
        const float amp = freq > 1.0f ? std::exp(-d * d / 0.06f) : 0.0f;
        const float x = p0.x + (i + 0.5f) * size.x / n;
        const bool ok = f >= 47.5f && f <= 52.5f;
        const ImU32 c = i == 10 ? IM_COL32(255, 220, 120, 255) : (ok ? IM_COL32(225, 225, 225, 255) : IM_COL32(220, 90, 70, 255));
        const float hgt = (bottom - top) * (0.15f + 0.85f * amp * (0.65f + 0.35f * std::sin(t * 50.0f + i)));
        dl->AddRectFilled(ImVec2(x - 3, bottom - hgt), ImVec2(x + 3, bottom), c, 1.0f);
        if (i % 4 == 2) {
            char b[8];
            std::snprintf(b, sizeof b, "%d", static_cast<int>(f));
            dl->AddText(ImVec2(x - 7, p0.y + 1), IM_COL32(180, 180, 180, 255), b);
        }
    }
    char buf[48];
    std::snprintf(buf, sizeof buf, "%s %.2f Hz", label, freq);
    dl->AddText(ImVec2(p1.x - ImGui::CalcTextSize(buf).x - 6, p0.y + 1), IM_COL32(255, 230, 160, 255), buf);
    ImGui::Dummy(size);
}

void PvDiagram(const char* id, const std::vector<PvPoint>* traces, int nTraces, const ImU32* colors,
               float vMax, float pMax, ImVec2 size) {
    ImGui::PushID(id);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + size.x, p0.y + size.y);
    dl->AddRectFilled(p0, p1, IM_COL32(18, 22, 28, 255));
    const float ml = 34, mb = 18, mt = 6, mr = 6;
    const ImVec2 o(p0.x + ml, p1.y - mb);
    const float w = size.x - ml - mr, h = size.y - mb - mt;
    // grid (pressure in bar gauge)
    const float pMaxBar = (pMax - 101325.0f) / 1e5f;
    const int step = pMaxBar > 10 ? 2 : 1;
    for (int b = 0; b <= static_cast<int>(pMaxBar); b += step) {
        const float y = o.y - (b * 1e5f + 101325.0f) / pMax * h;
        dl->AddLine(ImVec2(o.x, y), ImVec2(o.x + w, y), IM_COL32(255, 255, 255, b == 0 ? 60 : 18));
        char buf[8];
        std::snprintf(buf, sizeof buf, "%d", b);
        dl->AddText(ImVec2(p0.x + 4, y - 7), IM_COL32(200, 200, 200, 160), buf);
    }
    dl->AddText(ImVec2(o.x + w - 70, o.y + 2), IM_COL32(200, 200, 200, 160), "volume ->");
    dl->AddText(ImVec2(p0.x + 2, p0.y + 1), IM_COL32(200, 200, 200, 160), "bar");
    dl->PushClipRect(p0, p1, true);
    for (int t = 0; t < nTraces; ++t) {
        const auto& tr = traces[t];
        for (size_t i = 1; i < tr.size(); ++i) {
            const ImVec2 a(o.x + tr[i - 1].v / vMax * w, o.y - tr[i - 1].p / pMax * h);
            const ImVec2 b(o.x + tr[i].v / vMax * w, o.y - tr[i].p / pMax * h);
            dl->AddLine(a, b, colors[t], 1.6f);
        }
    }
    dl->PopClipRect();
    ImGui::Dummy(size);
    ImGui::PopID();
}

void MollierDiagram(const char* id, const MollierState& st, ImVec2 size) {
    ImGui::PushID(id);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + size.x, p0.y + size.y);
    dl->AddRectFilled(p0, p1, IM_COL32(18, 22, 28, 255));
    const float ml = 40, mb = 18, mt = 6, mr = 8;
    const ImVec2 o(p0.x + ml, p1.y - mb);
    const float w = size.x - ml - mr, h = size.y - mb - mt;
    const double sMin = 4.5e3, sMax = 9.0e3, hMin = 1.8e6, hMax = 3.7e6;
    auto P = [&](double s, double hh) {
        return ImVec2(o.x + static_cast<float>((s - sMin) / (sMax - sMin)) * w,
                      o.y - static_cast<float>((hh - hMin) / (hMax - hMin)) * h);
    };
    // grid
    for (int hk = 2000; hk <= 3600; hk += 400) {
        const ImVec2 a = P(sMin, hk * 1e3), b = P(sMax, hk * 1e3);
        dl->AddLine(a, b, IM_COL32(255, 255, 255, 18));
        char buf[8];
        std::snprintf(buf, sizeof buf, "%d", hk);
        dl->AddText(ImVec2(p0.x + 3, a.y - 7), IM_COL32(200, 200, 200, 150), buf);
    }
    for (int sk = 5; sk <= 9; ++sk) {
        const ImVec2 a = P(sk * 1e3, hMin), b = P(sk * 1e3, hMax);
        dl->AddLine(a, b, IM_COL32(255, 255, 255, 18));
        char buf[8];
        std::snprintf(buf, sizeof buf, "%d", sk);
        dl->AddText(ImVec2(a.x - 3, o.y + 2), IM_COL32(200, 200, 200, 150), buf);
    }
    dl->AddText(ImVec2(p0.x + 2, p0.y + 1), IM_COL32(200, 200, 200, 160), "h kJ/kg");
    dl->AddText(ImVec2(o.x + w - 80, o.y - 16), IM_COL32(200, 200, 200, 160), "s kJ/kg K");
    dl->PushClipRect(ImVec2(o.x, p0.y), ImVec2(p1.x, o.y), true);
    // saturation dome (cached)
    static std::vector<ImVec2> liq, vap;   // (s, h) in kJ units
    if (liq.empty()) {
        for (int i = 0; i <= 120; ++i) {
            const double p = std::exp(std::log(1.0e3) + (std::log(16.5e6) - std::log(1.0e3)) * i / 120.0);
            const IF97::State f = IF97::satLiquid(p), g = IF97::satVapour(p);
            liq.push_back(ImVec2(static_cast<float>(f.s), static_cast<float>(f.h)));
            vap.push_back(ImVec2(static_cast<float>(g.s), static_cast<float>(g.h)));
        }
        liq.push_back(ImVec2(4412.0f, 2087.5f * 1e3f));   // critical point
    }
    auto poly = [&](const std::vector<ImVec2>& pts, ImU32 c, float th) {
        for (size_t i = 1; i < pts.size(); ++i) dl->AddLine(P(pts[i - 1].x, pts[i - 1].y), P(pts[i].x, pts[i].y), c, th);
    };
    poly(liq, IM_COL32(120, 170, 255, 200), 1.5f);
    poly(vap, IM_COL32(120, 170, 255, 200), 1.5f);
    dl->AddLine(P(liq.back().x, liq.back().y), P(vap.back().x, vap.back().y), IM_COL32(120, 170, 255, 200), 1.5f);
    // isobars through the inlet and the exhaust
    auto isobar = [&](double p, ImU32 c, const char* label, bool labelLow) {
        if (!(p > 1e3)) return;
        std::vector<ImVec2> pts;
        double tLo;
        if (p < 16.5e6) {
            const IF97::State f = IF97::satLiquid(p), g = IF97::satVapour(p);
            pts.push_back(ImVec2(static_cast<float>(f.s), static_cast<float>(f.h)));
            pts.push_back(ImVec2(static_cast<float>(g.s), static_cast<float>(g.h)));
            tLo = g.T + 0.5;
        } else {
            tLo = IF97::b23T(p) + 1.0;
        }
        for (double T = tLo; T <= 1000.0; T += 15.0) {
            const IF97::State s = IF97::region2(p, T);
            pts.push_back(ImVec2(static_cast<float>(s.s), static_cast<float>(s.h)));
        }
        poly(pts, c, 1.0f);
        char buf[32];
        std::snprintf(buf, sizeof buf, "%s %.2f bar", label, p / 1e5);
        // label where the isobar enters the plot (high-pressure line: top; vacuum line: bottom)
        ImVec2 e = P(pts.back().x, pts.back().y);
        for (const auto& q : pts) {
            const ImVec2 sp = P(q.x, q.y);
            if (labelLow ? (sp.y < o.y - 4 && sp.x > o.x) : (sp.y < p0.y + 18)) { e = sp; break; }
        }
        const ImVec2 at = labelLow ? ImVec2(std::min(e.x + 4, p1.x - 95.0f), std::min(e.y - 14, o.y - 30))
                                   : ImVec2(std::min(e.x + 6, p1.x - 95.0f), p0.y + 16);
        dl->AddText(at, c, buf);
    };
    isobar(st.p0, IM_COL32(255, 170, 120, 170), "p0", false);
    isobar(st.p2, IM_COL32(150, 220, 255, 170), "p2", true);
    // expansion: throttle, isentropic (dashed), actual
    if (st.h0 > 0) {
        const ImVec2 a = P(st.s0, st.h0), b = P(st.s1, st.h0), cs = P(st.s1, st.h2s), d = P(st.s2, st.h2);
        dl->AddLine(a, b, IM_COL32(255, 220, 120, 255), 2.0f);
        for (float t = 0; t < 1.0f; t += 0.1f) {
            const float t2 = std::min(1.0f, t + 0.05f);
            dl->AddLine(ImVec2(b.x + (cs.x - b.x) * t, b.y + (cs.y - b.y) * t), ImVec2(b.x + (cs.x - b.x) * t2, b.y + (cs.y - b.y) * t2),
                        IM_COL32(255, 255, 255, 120), 1.2f);
        }
        dl->AddLine(b, d, IM_COL32(255, 120, 90, 255), 2.5f);
        dl->AddCircleFilled(a, 3.5f, IM_COL32(255, 220, 120, 255));
        dl->AddCircleFilled(d, 3.5f, IM_COL32(255, 120, 90, 255));
    }
    dl->PopClipRect();
    ImGui::Dummy(size);
    ImGui::PopID();
}

void Spectrum(const char* id, const std::vector<float>& samples, float sampleRate, ImVec2 size) {
    ImGui::PushID(id);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + size.x, p0.y + size.y);
    dl->AddRectFilled(p0, p1, IM_COL32(18, 22, 28, 255));
    const size_t n = samples.size();
    if (n >= 64 && (n & (n - 1)) == 0) {
        std::vector<std::complex<float>> a(n);
        for (size_t i = 0; i < n; ++i) {
            const float win = 0.5f - 0.5f * std::cos(2.0f * kPi * static_cast<float>(i) / static_cast<float>(n - 1));
            a[i] = samples[i] * win;
        }
        fft(a);
        const float fMin = 20.0f, fMax = sampleRate * 0.5f;
        const float lmin = std::log10(fMin), lmax = std::log10(fMax);
        ImVec2 prev{};
        bool hasPrev = false;
        for (int px = 0; px < static_cast<int>(size.x); px += 2) {
            const float f = std::pow(10.0f, lmin + (lmax - lmin) * px / size.x);
            const size_t bin = std::min(n / 2 - 1, static_cast<size_t>(f / sampleRate * n));
            const float mag = std::abs(a[bin]) / static_cast<float>(n) * 4.0f;
            const float db = 20.0f * std::log10(mag + 1e-7f);
            const float y = p1.y - std::clamp((db + 90.0f) / 90.0f, 0.0f, 1.0f) * size.y;
            const ImVec2 pt(p0.x + px, y);
            if (hasPrev) dl->AddLine(prev, pt, IM_COL32(120, 220, 140, 255), 1.4f);
            prev = pt;
            hasPrev = true;
        }
        for (float f : {100.0f, 1000.0f, 10000.0f}) {
            const float x = p0.x + (std::log10(f) - lmin) / (lmax - lmin) * size.x;
            dl->AddLine(ImVec2(x, p0.y), ImVec2(x, p1.y), IM_COL32(255, 255, 255, 30));
            char buf[16];
            std::snprintf(buf, sizeof buf, f >= 1000 ? "%gk" : "%g", f >= 1000 ? f / 1000 : f);
            dl->AddText(ImVec2(x + 2, p1.y - 15), IM_COL32(200, 200, 200, 140), buf);
        }
    }
    ImGui::Dummy(size);
    ImGui::PopID();
}

} // namespace steam::ui

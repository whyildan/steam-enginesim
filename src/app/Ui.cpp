#include "app/Ui.h"

#include "audio/AudioDevice.h"
#include "audio/Scenario.h"
#include "core/Constants.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace steam {

namespace {
constexpr ImGuiWindowFlags kPanel = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                                    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
float bar(double pAbs) { return static_cast<float>((pAbs - kPatm) / 1e5); }

void helpMarker(const char* text) {
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::BeginItemTooltip()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}
} // namespace

Ui::Ui(Simulator& sim, AudioDevice& audio, const EngineConfig& cfg, bool demo)
    : sim_(sim), audio_(audio), cfg_(cfg), editCfg_(cfg), demo_(demo) {
    presetIdx_ = cfg.type == EngineType::Locomotive ? 0 : 1;
    if (cfg.type == EngineType::Stationary) { ctl_.reverser = 0.6f; ctl_.brake = 0.25f; ctl_.blower = 0.0f; ctl_.damper = 0.6f; ctl_.firing = 0.6f; }
    mix_ = sim_.mix();
    scope_.assign(4096, 0.0f);
    applyControls();
}

void Ui::applyControls() {
    ControlState c = ctl_;
    if (whistleHeld_) c.whistle = whistleValve_;
    sim_.controls().store(c);
}

void Ui::loadPreset(int idx) {
    presetIdx_ = idx;
    cfg_ = idx == 0 ? Presets::locomotive() : Presets::millEngine();
    editCfg_ = cfg_;
    ctl_ = ControlState{};
    if (cfg_.type == EngineType::Stationary) {
        ctl_.reverser = 0.6f;
        ctl_.brake = 0.25f;
        ctl_.blower = 0.0f;
        ctl_.damper = 0.6f;
        ctl_.firing = 0.6f;
    }
    sim_.requestEngine(cfg_);
    mix_ = sim_.mix();
    view_.reset();
    tele_.clear();
    slow_.clear();
}

void Ui::pollData() {
    sim_.fetchSnapshot(snap_);
    while (auto t = sim_.telemetry().pop()) {
        tele_.push_back(*t);
        if (tele_.size() > 8000) tele_.pop_front();
    }
    while (auto v = sim_.scope().pop()) {
        scope_[scopePos_] = *v;
        scopePos_ = (scopePos_ + 1) % scope_.size();
    }
}

void Ui::handleKeys(float dt) {
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput) return;
    bool changed = false;
    auto adj = [&](float& v, float rate, float lo, float hi, ImGuiKey up, ImGuiKey down) {
        if (ImGui::IsKeyDown(up)) { v = std::clamp(v + rate * dt, lo, hi); changed = true; }
        if (ImGui::IsKeyDown(down)) { v = std::clamp(v - rate * dt, lo, hi); changed = true; }
    };
    adj(ctl_.regulator, 0.4f, 0.0f, 1.0f, ImGuiKey_UpArrow, ImGuiKey_DownArrow);
    adj(ctl_.reverser, 0.6f, -1.0f, 1.0f, ImGuiKey_RightArrow, ImGuiKey_LeftArrow);
    adj(ctl_.firing, 0.4f, 0.0f, 1.0f, ImGuiKey_E, ImGuiKey_Q);
    adj(ctl_.brake, 0.8f, 0.0f, 1.0f, ImGuiKey_B, ImGuiKey_N);
    adj(ctl_.damper, 0.5f, 0.0f, 1.0f, ImGuiKey_F, ImGuiKey_R);
    adj(ctl_.feedValve, 0.5f, 0.0f, 1.0f, ImGuiKey_X, ImGuiKey_Z);
    if (ImGui::IsKeyPressed(ImGuiKey_I, false)) { ctl_.injector = !ctl_.injector; changed = true; }
    if (ImGui::IsKeyPressed(ImGuiKey_C, false)) { ctl_.drainCocks = !ctl_.drainCocks; changed = true; }
    if (ImGui::IsKeyPressed(ImGuiKey_G, false)) { ctl_.governor = !ctl_.governor; changed = true; }
    if (ImGui::IsKeyPressed(ImGuiKey_S, false)) { ctl_.sanding = !ctl_.sanding; changed = true; }
    const bool space = ImGui::IsKeyDown(ImGuiKey_Space);
    if (space != whistleHeld_) { whistleHeld_ = space; changed = true; }
    if (changed) applyControls();
}

void Ui::frame(float dt) {
    pollData();
    const ControlState before = ctl_;
    handleKeys(dt);
    if (demo_) {
        if (std::memcmp(&before, &ctl_, sizeof ctl_) != 0) demo_ = false; // user took over
        else {
            ctl_ = scenarioControls(cfg_.type, snap_.time - demoStart_);
            applyControls();
        }
    }

    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    const float leftW = 330.0f, rightW = 370.0f;
    const float bottomH = std::max(260.0f, ds.y * 0.32f);
    const float midW = ds.x - leftW - rightW;

    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(leftW, ds.y));
    if (ImGui::Begin("Controls", nullptr, kPanel)) {
        controlsPanel();
        configPanel();
    }
    ImGui::End();

    ImGui::SetNextWindowPos(ImVec2(leftW, 0));
    ImGui::SetNextWindowSize(ImVec2(midW, ds.y - bottomH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 4));
    if (ImGui::Begin("Engine view", nullptr, kPanel)) {
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        view_.draw(snap_, cfg_, ImVec2(avail.x, avail.y - ImGui::GetFrameHeightWithSpacing()), dt);
        ImGui::Checkbox("Labels", &view_.showLabels);
        ImGui::SameLine();
        ImGui::Checkbox("Cylinder cutaway", &view_.showInset);
        ImGui::SameLine();
        ImGui::TextDisabled("  colours: blue = atmospheric ... red = boiler pressure");
    }
    ImGui::End();
    ImGui::PopStyleVar();

    ImGui::SetNextWindowPos(ImVec2(leftW, ds.y - bottomH));
    ImGui::SetNextWindowSize(ImVec2(midW, bottomH));
    if (ImGui::Begin("Indicator diagram & history", nullptr, kPanel)) plotsPanel();
    ImGui::End();

    const float gaugeH = ds.y * 0.63f;
    ImGui::SetNextWindowPos(ImVec2(ds.x - rightW, 0));
    ImGui::SetNextWindowSize(ImVec2(rightW, gaugeH));
    if (ImGui::Begin("Gauges", nullptr, kPanel)) gaugesPanel();
    ImGui::End();

    ImGui::SetNextWindowPos(ImVec2(ds.x - rightW, gaugeH));
    ImGui::SetNextWindowSize(ImVec2(rightW, ds.y - gaugeH));
    if (ImGui::Begin("Sound", nullptr, kPanel)) audioPanel();
    ImGui::End();
}

// ---------------------------------------------------------------------------
void Ui::controlsPanel() {
    const char* presets[] = {"Locomotive (2-cyl 0-6-0)", "Mill engine (1-cyl + Watt governor)"};
    int idx = presetIdx_;
    ImGui::SetNextItemWidth(-1);
    if (ImGui::Combo("##preset", &idx, presets, 2)) loadPreset(idx);
    if (ImGui::Button("Reset engine", ImVec2(-1, 0))) loadPreset(presetIdx_);
    if (ImGui::Checkbox("Scripted demo run", &demo_) && demo_) { loadPreset(presetIdx_); demo_ = true; demoStart_ = 0; }
    helpMarker("Plays the demo timeline (whistle, drain cocks, start, notch up). Touch any control to take over.");
    ImGui::Separator();

    const bool loco = cfg_.type == EngineType::Locomotive;
    bool ch = false;
    ImGui::SeparatorText("Driver");
    ch |= ImGui::SliderFloat("Regulator", &ctl_.regulator, 0.0f, 1.0f, "%.2f");
    helpMarker("Throttle valve between boiler and steam chest. Keys: Up / Down.");
    ch |= ImGui::SliderFloat(loco ? "Reverser" : "Cut-off", &ctl_.reverser, loco ? -1.0f : 0.05f, 1.0f, "%.2f");
    helpMarker("Valve gear: sets valve travel, hence cut-off (and direction for the locomotive). "
               "Short cut-off uses steam expansively - quieter, softer beats. Keys: Left / Right.");
    ImGui::Text("  cut-off %.0f %%  %s", snap_.cutoff * 100.0, loco ? (ctl_.reverser >= 0 ? "forward" : "REVERSE") : "");
    if (loco) {
        ch |= ImGui::SliderFloat("Brake", &ctl_.brake, 0.0f, 1.0f, "%.2f");
        ch |= ImGui::SliderFloat("Gradient %", &ctl_.grade, -2.0f, 3.0f, "%.1f");
        ch |= ImGui::Checkbox("Wet rail", &ctl_.wetRail);
        ImGui::SameLine();
        ch |= ImGui::Checkbox("Sanding (S)", &ctl_.sanding);
    } else {
        ch |= ImGui::SliderFloat("Mill load", &ctl_.brake, 0.0f, 1.0f, "%.2f");
        ch |= ImGui::Checkbox("Watt governor (G)", &ctl_.governor);
    }
    ch |= ImGui::Checkbox("Cylinder drain cocks (C)", &ctl_.drainCocks);
    helpMarker("Open to blow condensate out of cold cylinders - the classic hissing start.");

    ImGui::SeparatorText("Whistle");
    ImGui::Button("Hold to blow  [Space]", ImVec2(-1, 34));
    const bool btn = ImGui::IsItemActive();
    const bool space = ImGui::IsKeyDown(ImGuiKey_Space) && !ImGui::GetIO().WantTextInput;
    if ((btn || space) != whistleHeld_) { whistleHeld_ = btn || space; ch = true; }
    ch |= ImGui::SliderFloat("Valve opening", &whistleValve_, 0.05f, 1.0f, "%.2f");
    helpMarker("Partial opening makes the whistle 'quill' - breathy and unstable below the jet threshold.");

    ImGui::SeparatorText("Fire");
    ch |= ImGui::SliderFloat("Firing rate", &ctl_.firing, 0.0f, 1.0f, "%.2f");
    helpMarker("Coal shovelled per second (keys Q / E). The fire burns as fast as the AIR allows: "
               "more coal than the air can burn just thickens the bed and makes black smoke.");
    ImGui::Text("  coal fed %.0f kg/h, burning %.0f kg/h", ctl_.firing * cfg_.firebox.maxFiringRate * 3600.0,
                snap_.burnRate * 3600.0);
    ch |= ImGui::SliderFloat(loco ? "Ashpan damper" : "Flue damper", &ctl_.damper, 0.0f, 1.0f, "%.2f");
    helpMarker("Throttles all combustion air (keys R / F). Close it to damp the fire down, open it to liven it up.");
    if (loco) {
        ch |= ImGui::SliderFloat("Blower", &ctl_.blower, 0.0f, 1.0f, "%.2f");
        helpMarker("Steam jet in the chimney that draws the fire when the regulator is shut.");
    }
    ImGui::Text("  air %.2f kg/s  heat %.1f MW  gas %.0f C", snap_.airFlow, snap_.heatRelease / 1e6,
                snap_.gasTemp - 273.15);

    ImGui::SeparatorText("Water");
    ch |= ImGui::Checkbox(loco ? "Injector on (I)" : "Feed pump on (I)", &ctl_.injector);
    helpMarker("Feeds cold water into the boiler: raises the level but cools the boiler and drops pressure. "
               "Delivers only when boiler pressure is above ~2 bar.");
    ch |= ImGui::SliderFloat("Water feed valve", &ctl_.feedValve, 0.0f, 1.0f, "%.2f");
    helpMarker("Water regulating valve (keys Z / X): sets how much water goes in while the injector is on.");
    ImGui::Text("  feeding %.2f kg/s  (max %.1f)  evaporating %.2f kg/s", snap_.injectorFeed,
                cfg_.injectorFlow, std::max(0.0, snap_.steamGen));

    if (ch) { demo_ = false; applyControls(); }

    ImGui::SeparatorText("Keys");
    ImGui::TextDisabled("Up/Down regulator   Left/Right reverser\nQ/E firing   R/F damper   B/N brake\n"
                        "Space whistle   I injector   Z/X water feed\nC drain cocks   G governor   S sanding");
    if (!audio_.running()) ImGui::TextColored(ImVec4(1, 0.4f, 0.3f, 1), "Audio device not available!");
}

void Ui::configPanel() {
    if (!ImGui::CollapsingHeader("Engine parameters")) return;
    EngineConfig& c = editCfg_;
    auto inD = [](const char* l, double& v, double step, const char* fmt) {
        ImGui::SetNextItemWidth(140);
        ImGui::InputDouble(l, &v, step, step * 10, fmt);
    };
    double setBar = c.boiler.safetySetGauge / 1e5;
    inD("Safety valve (bar g)", setBar, 0.5, "%.1f");
    c.boiler.safetySetGauge = std::clamp(setBar, 2.0, 25.0) * 1e5;
    double bore = c.cylinder.bore * 1000, stroke = c.cylinder.stroke * 1000;
    inD("Bore (mm)", bore, 5, "%.0f");
    inD("Stroke (mm)", stroke, 5, "%.0f");
    c.cylinder.bore = std::clamp(bore, 80.0, 900.0) / 1000.0;
    c.cylinder.stroke = std::clamp(stroke, 100.0, 1500.0) / 1000.0;
    double nozzle = std::sqrt(4.0 * c.blastNozzleArea / kPi) * 1000.0;
    inD("Blast nozzle (mm)", nozzle, 2, "%.0f");
    c.blastNozzleArea = kPi * 0.25 * sq(std::clamp(nozzle, 30.0, 400.0) / 1000.0);
    double chim = c.acoustic.chimneyLength;
    inD("Chimney / exhaust pipe (m)", chim, 0.1, "%.2f");
    c.acoustic.chimneyLength = std::clamp(chim, 0.3, 20.0);
    double bell = c.acoustic.whistleBellLength * 1000.0;
    inD("Whistle bell (mm)", bell, 10, "%.0f");
    c.acoustic.whistleBellLength = std::clamp(bell, 80.0, 1500.0) / 1000.0;
    if (c.type == EngineType::Locomotive) {
        double mass = c.loco.trainMass / 1000.0;
        inD("Train mass (t)", mass, 10, "%.0f");
        c.loco.trainMass = std::clamp(mass, 60.0, 2000.0) * 1000.0;
    } else {
        double fw = c.stationary.flywheelInertia / 1000.0;
        inD("Flywheel (t m^2)", fw, 1, "%.0f");
        c.stationary.flywheelInertia = std::clamp(fw, 1.0, 500.0) * 1000.0;
    }
    if (ImGui::Button("Apply (restarts engine)", ImVec2(-1, 0))) {
        cfg_ = editCfg_;
        sim_.requestEngine(cfg_);
        view_.reset();
        tele_.clear();
        slow_.clear();
    }
}

// ---------------------------------------------------------------------------
void Ui::gaugesPanel() {
    const Snapshot& s = snap_;
    const bool loco = s.type == EngineType::Locomotive;
    const float setBar = bar(s.safetySetAbs);
    const float maxBar = std::ceil(setBar * 1.33f / 2.0f) * 2.0f;
    const float r = 78.0f;
    ui::DialGauge("Boiler", "bar", bar(s.pBoiler), maxBar, setBar, r);
    ImGui::SameLine();
    ui::DialGauge("Steam chest", "bar", bar(s.pChest), maxBar, setBar, r);
    if (loco) ui::DialGauge("Speed", "km/h", static_cast<float>(s.speed * 3.6), 100.0f, 0.0f, 62.0f, 10);
    else ui::DialGauge("Engine", "rpm", static_cast<float>(s.rpm), 120.0f, 100.0f, 62.0f, 6);
    ImGui::SameLine();
    ui::GaugeGlass("Water", static_cast<float>(s.level), static_cast<float>(s.levelApparent),
                   static_cast<float>(s.crownLevel), 44.0f, 120.0f);
    ImGui::SameLine();
    ImGui::BeginGroup();
    ui::Lamp("Safety valve", s.safetyOpen, IM_COL32(255, 200, 60, 255));
    ui::Lamp("LOW WATER", s.lowWater, IM_COL32(255, 50, 40, 255));
    ui::Lamp("Priming", s.levelApparent > 0.96, IM_COL32(80, 160, 255, 255));
    if (loco) ui::Lamp("Wheel slip", std::abs(s.slipVel) > 0.5, IM_COL32(255, 120, 40, 255));
    else ui::Lamp("Governor", s.controls.governor && s.governorThrottle < 0.98, IM_COL32(120, 220, 120, 255));
    ui::Lamp("Black smoke", s.airExcess < 1.0 && s.burnRate > 0.02, IM_COL32(150, 150, 150, 255));
    ImGui::EndGroup();

    if (ImGui::BeginTable("readouts", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        auto row = [](const char* k, const char* fmt, double v) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(k);
            ImGui::TableSetColumnIndex(1); ImGui::Text(fmt, v);
        };
        row("Boiler temperature", "%.1f C", s.tBoiler - 273.15);
        row("Water in boiler", "%.0f kg", s.waterMass);
        row("Evaporation", "%.2f kg/s", s.steamGen);
        row("Steam to cylinders", "%.2f kg/s", s.regulatorFlow);
        row("Firebox gas", "%.0f C", s.gasTemp - 273.15);
        row("Coal burn", "%.0f kg/h", s.burnRate * 3600.0);
        row("Fire bed", "%.0f kg", s.bedMass);
        row("Heat release / to water", "%.2f MW", s.heatRelease / 1e6);
        ImGui::SameLine(); ImGui::Text("/ %.2f", s.heatToWater / 1e6);
        row("Air / stoichiometric", "%.2f", s.airExcess);
        row("Indicated power", "%.0f kW", s.indicatedPower / 1e3);
        if (loco) {
            row("Tractive effort", "%.1f kN", s.tractive / 1e3);
            row("Driving wheel", "%.0f rpm", s.rpm);
            row("Distance", "%.0f m", s.distance);
        } else {
            row("Governor throttle", "%.0f %%", s.governorThrottle * 100.0);
            row("Load torque", "%.1f kN m", s.loadTorque / 1e3);
        }
        row("Exhaust jet", "%.0f m/s", s.exhaustJetVel);
        ImGui::EndTable();
    }
}

void Ui::plotsPanel() {
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float pvW = std::min(avail.x * 0.42f, 420.0f);
    const float h = avail.y - 4;

    // ---- p-V diagram over the last revolution ----
    std::vector<ui::PvPoint> traces[4];
    float vMax = 1e-3f;
    const int nEnds = 2 * std::max(1, snap_.nCyl);
    if (!tele_.empty()) {
        double acc = 0;
        float prev = tele_.back().crank;
        for (auto it = tele_.rbegin(); it != tele_.rend(); ++it) {
            float d = std::abs(it->crank - prev);
            if (d > 3.14159f) d = 6.28318f - d;
            acc += d;
            prev = it->crank;
            if (acc > 6.4 || traces[0].size() > 6000) break;
            for (int e = 0; e < nEnds; ++e) {
                traces[e].push_back({it->v[e], it->p[e]});
                vMax = std::max(vMax, it->v[e]);
            }
        }
    }
    const ImU32 cols[4] = {IM_COL32(255, 120, 90, 255), IM_COL32(90, 170, 255, 255),
                           IM_COL32(255, 210, 90, 255), IM_COL32(140, 230, 140, 255)};
    ImGui::BeginGroup();
    ImGui::TextUnformatted("Indicator diagram (p-V, last revolution)");
    ui::PvDiagram("pv", traces, nEnds, cols, vMax * 1.05f, static_cast<float>(snap_.safetySetAbs * 1.1),
                  ImVec2(pvW, h - ImGui::GetTextLineHeightWithSpacing() * 2));
    for (int e = 0; e < nEnds; ++e) {
        if (e) ImGui::SameLine();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(cols[e]), "cyl%d %s", e / 2 + 1, e % 2 ? "crank" : "head");
    }
    ImGui::EndGroup();
    ImGui::SameLine();

    // ---- histories ----
    ImGui::BeginGroup();
    const float w = ImGui::GetContentRegionAvail().x;
    const float ph = (h - 6 * ImGui::GetTextLineHeightWithSpacing()) / 5.0f;
    std::vector<float> a, b, c, d, e;
    for (const auto& sv : slow_) { a.push_back(sv.pBoiler); b.push_back(sv.pChest); c.push_back(sv.level); d.push_back(snap_.type == EngineType::Locomotive ? sv.speed : sv.rpm); }
    // exhaust flow at high rate (~0.5 s)
    const size_t nE = std::min<size_t>(tele_.size(), 2000);
    for (size_t i = tele_.size() - nE; i < tele_.size(); ++i) e.push_back(tele_[i].mExhaust);
    char ov[64];
    std::snprintf(ov, sizeof ov, "%.2f bar", snap_.pBoiler > 0 ? bar(snap_.pBoiler) : 0.0f);
    ImGui::PlotLines("##pb", a.data(), static_cast<int>(a.size()), 0, ov, 0.0f, static_cast<float>(bar(snap_.safetySetAbs) * 1.1), ImVec2(w, ph));
    ImGui::TextDisabled("boiler pressure (30 s)");
    std::snprintf(ov, sizeof ov, "%.2f bar", bar(snap_.pChest));
    ImGui::PlotLines("##pc", b.data(), static_cast<int>(b.size()), 0, ov, -1.0f, static_cast<float>(bar(snap_.safetySetAbs) * 1.1), ImVec2(w, ph));
    ImGui::TextDisabled("steam chest pressure (30 s)");
    std::snprintf(ov, sizeof ov, "%.2f kg/s", e.empty() ? 0.0f : e.back());
    ImGui::PlotLines("##ex", e.data(), static_cast<int>(e.size()), 0, ov, 0.0f, FLT_MAX, ImVec2(w, ph));
    ImGui::TextDisabled("blast pipe flow (last 0.5 s) - each peak is one chuff");
    std::snprintf(ov, sizeof ov, "%.2f", snap_.levelApparent);
    ImGui::PlotLines("##lv", c.data(), static_cast<int>(c.size()), 0, ov, 0.4f, 1.0f, ImVec2(w, ph));
    ImGui::TextDisabled("water level (30 s)");
    std::snprintf(ov, sizeof ov, snap_.type == EngineType::Locomotive ? "%.1f km/h" : "%.0f rpm",
                  snap_.type == EngineType::Locomotive ? snap_.speed * 3.6 : snap_.rpm);
    ImGui::PlotLines("##sp", d.data(), static_cast<int>(d.size()), 0, ov, 0.0f, FLT_MAX, ImVec2(w, ph));
    ImGui::TextDisabled(snap_.type == EngineType::Locomotive ? "speed (30 s)" : "engine speed (30 s)");
    ImGui::EndGroup();

    // slow history sampling (20 Hz)
    slowTimer_ += ImGui::GetIO().DeltaTime;
    if (slowTimer_ > 0.05f) {
        slowTimer_ = 0;
        slow_.push_back({static_cast<float>(snap_.time), bar(snap_.pBoiler), bar(snap_.pChest),
                         static_cast<float>(snap_.levelApparent), static_cast<float>(snap_.speed * 3.6),
                         static_cast<float>(snap_.rpm), static_cast<float>(snap_.indicatedPower),
                         static_cast<float>(snap_.exhaustFlow)});
        if (slow_.size() > 600) slow_.pop_front();
    }
}

void Ui::audioPanel() {
    bool ch = false;
    ch |= ImGui::SliderFloat("Master", &mix_.master, 0.0f, 2.0f, "%.2f");
    ch |= ImGui::SliderFloat("Listener distance", &mix_.distance, 3.0f, 300.0f, "%.0f m", ImGuiSliderFlags_Logarithmic);
    if (ImGui::TreeNode("Source mix")) {
        ch |= ImGui::SliderFloat("Exhaust / chuff", &mix_.exhaust, 0.0f, 2.0f);
        ch |= ImGui::SliderFloat("Whistle", &mix_.whistle, 0.0f, 2.0f);
        ch |= ImGui::SliderFloat("Mechanical", &mix_.mechanical, 0.0f, 2.0f);
        ch |= ImGui::SliderFloat("Steam leaks", &mix_.steamLeaks, 0.0f, 2.0f);
        ch |= ImGui::SliderFloat("Fire", &mix_.fire, 0.0f, 2.0f);
        ch |= ImGui::SliderFloat("Reverb", &mix_.reverb, 0.0f, 2.0f);
        ImGui::TreePop();
    }
    if (ch) sim_.setMix(mix_);

    ImGui::Text("Device: %s", audio_.running() ? audio_.deviceName() : "(none)");
    const float rmsDb = 20.0f * std::log10(snap_.audioRms + 1e-6f);
    ImGui::ProgressBar(std::clamp((rmsDb + 60.0f) / 60.0f, 0.0f, 1.0f), ImVec2(-1, 0), "");
    ImGui::SameLine(10);
    ImGui::Text("%.0f dBFS rms", rmsDb);

    // scope + spectrum from the latest output samples
    std::vector<float> win(2048);
    for (size_t i = 0; i < win.size(); ++i)
        win[i] = scope_[(scopePos_ + scope_.size() - win.size() + i) % scope_.size()];
    const float w = ImGui::GetContentRegionAvail().x;
    const float hRem = ImGui::GetContentRegionAvail().y;
    ImGui::PlotLines("##scope", win.data() + 1024, 1024, 0, nullptr, -1.0f, 1.0f, ImVec2(w, std::max(40.0f, hRem * 0.35f)));
    ui::Spectrum("spec", win, sim_.sampleRate(), ImVec2(w, std::max(50.0f, hRem * 0.55f)));
}

} // namespace steam

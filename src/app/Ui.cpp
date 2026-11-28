#include "app/Ui.h"

#include "audio/AudioDevice.h"
#include "audio/Scenario.h"
#include "core/Constants.h"
#include "physics/Bench.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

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

const char* kPresetNames[] = {"Basic: single cylinder", "Improved: twin + superheater + feed heater",
                              "Best: compound + superheater + condenser", "High-speed: 500 rpm enclosed compound",
                              "Turbine: Lancashire + early Parsons", "Turbine: water-tube 40 bar",
                              "Supercritical: once-through 250 bar + turbine"};
constexpr int kPresetCount = 7;
} // namespace

Ui::Ui(Simulator& sim, AudioDevice& audio, const EngineConfig& cfg, bool demo)
    : sim_(sim), audio_(audio), cfg_(cfg), editCfg_(cfg), refCfg_(cfg), demo_(demo) {
    mix_ = sim_.mix();
    scope_.assign(4096, 0.0f);
    const auto& names = Presets::names();
    for (int i = 0; i < static_cast<int>(names.size()) && i < kPresetCount; ++i)
        if (names[i] == cfg.key) presetIdx_ = i;
    applyControls();
}

void Ui::applyControls() {
    ControlState c = ctl_;
    if (whistleHeld_) c.whistle = whistleValve_;
    sim_.controls().store(c);
}

void Ui::applyConfig(const EngineConfig& cfg) {
    cfg_ = cfg;
    // command counters restart with the new plant
    ctl_.breakerClose = ctl_.breakerOpen = ctl_.resetTrips = 0;
    sim_.requestEngine(cfg_);
    mix_ = sim_.mix();
    view_.reset();
    tele_.clear();
    slow_.clear();
    coalAvg_ = steamAvg_ = effAvg_ = 0;
    applyControls();
}

void Ui::loadPreset(int idx) {
    presetIdx_ = idx;
    const ControlState keep = ctl_;
    ctl_ = ControlState{};
    ctl_.autoFire = keep.autoFire;
    ctl_.autoFeed = keep.autoFeed;
    const EngineConfig p = Presets::byName(Presets::names()[std::clamp(idx, 0, kPresetCount - 1)]);
    refCfg_ = editCfg_ = p;
    applyConfig(p);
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
    auto toggle = [&](bool& b, ImGuiKey k) { if (ImGui::IsKeyPressed(k, false)) { b = !b; changed = true; } };
    adj(ctl_.regulator, 0.4f, 0.0f, 1.0f, ImGuiKey_UpArrow, ImGuiKey_DownArrow);
    adj(ctl_.cutoff, 0.4f, 0.05f, 1.0f, ImGuiKey_RightArrow, ImGuiKey_LeftArrow);
    adj(ctl_.governorSet, 0.15f, 0.0f, 1.0f, ImGuiKey_RightBracket, ImGuiKey_LeftBracket);
    adj(ctl_.firing, 0.4f, 0.0f, 1.0f, ImGuiKey_E, ImGuiKey_Q);
    adj(ctl_.damper, 0.5f, 0.0f, 1.0f, ImGuiKey_F, ImGuiKey_R);
    adj(ctl_.feedValve, 0.5f, 0.0f, 1.0f, ImGuiKey_X, ImGuiKey_Z);
    adj(ctl_.demandKw, 40.0f, 0.0f, static_cast<float>(cfg_.load.maxDemandKw), ImGuiKey_Equal, ImGuiKey_Minus);
    toggle(ctl_.injector, ImGuiKey_I);
    toggle(ctl_.drainCocks, ImGuiKey_C);
    toggle(ctl_.governor, ImGuiKey_G);
    toggle(ctl_.lamps, ImGuiKey_L);
    toggle(ctl_.heater, ImGuiKey_H);
    toggle(ctl_.motor, ImGuiKey_M);
    if (ImGui::IsKeyPressed(ImGuiKey_K, false)) { ++ctl_.breakerClose; changed = true; }
    if (ImGui::IsKeyPressed(ImGuiKey_O, false)) { ++ctl_.breakerOpen; changed = true; }
    if (ImGui::IsKeyPressed(ImGuiKey_T, false)) { ++ctl_.resetTrips; changed = true; }
    const bool space = ImGui::IsKeyDown(ImGuiKey_Space);
    if (space != whistleHeld_) { whistleHeld_ = space; changed = true; }
    if (changed) { controlsChanged_ = true; applyControls(); }
}

void Ui::frame(float dt) {
    pollData();
    controlsChanged_ = false;
    handleKeys(dt);

    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    const float leftW = 350.0f, rightW = 380.0f;
    const float bottomH = std::max(250.0f, ds.y * 0.30f);
    const float midW = ds.x - leftW - rightW;

    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(leftW, ds.y));
    if (ImGui::Begin("Controls", nullptr, kPanel)) {
        controlsPanel();
        setupPanel();
    }
    ImGui::End();

    // the scripted demo drives the controls until the operator touches something
    if (demo_) {
        if (controlsChanged_) demo_ = false;
        else {
            const bool keepAuto = true;
            ctl_ = scenarioControls(cfg_, snap_.time);
            (void)keepAuto;
            applyControls();
        }
    }

    ImGui::SetNextWindowPos(ImVec2(leftW, 0));
    ImGui::SetNextWindowSize(ImVec2(midW, ds.y - bottomH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 4));
    if (ImGui::Begin("Power house", nullptr, kPanel)) {
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        view_.draw(snap_, cfg_, ImVec2(avail.x, avail.y - ImGui::GetFrameHeightWithSpacing()), dt);
        ImGui::Checkbox("Callouts & key", &view_.showLabels);
        ImGui::SameLine();
        ImGui::Checkbox("Cylinder details", &view_.showInset);
        ImGui::SameLine();
        ImGui::TextDisabled("  colours: blue = vacuum/atmospheric ... red = boiler pressure");
    }
    ImGui::End();
    ImGui::PopStyleVar();

    ImGui::SetNextWindowPos(ImVec2(leftW, ds.y - bottomH));
    ImGui::SetNextWindowSize(ImVec2(midW, bottomH));
    if (ImGui::Begin("Indicator diagram & history", nullptr, kPanel)) plotsPanel();
    ImGui::End();

    const float gaugeH = ds.y * 0.64f;
    ImGui::SetNextWindowPos(ImVec2(ds.x - rightW, 0));
    ImGui::SetNextWindowSize(ImVec2(rightW, gaugeH));
    if (ImGui::Begin("Switchboard & gauges", nullptr, kPanel)) gaugesPanel();
    ImGui::End();

    ImGui::SetNextWindowPos(ImVec2(ds.x - rightW, gaugeH));
    ImGui::SetNextWindowSize(ImVec2(rightW, ds.y - gaugeH));
    if (ImGui::Begin("Energy & sound", nullptr, kPanel)) {
        if (ImGui::BeginTabBar("tabs")) {
            if (ImGui::BeginTabItem("Energy")) { energyPanel(); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Sound")) { audioPanel(); ImGui::EndTabItem(); }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}

// ---------------------------------------------------------------------------
void Ui::controlsPanel() {
    int idx = presetIdx_;
    ImGui::SetNextItemWidth(-1);
    if (ImGui::Combo("##preset", &idx, kPresetNames, kPresetCount)) loadPreset(idx);
    if (ImGui::Button("Reset plant", ImVec2(-1, 0))) applyConfig(cfg_);
    if (ImGui::Checkbox("Scripted demo run", &demo_) && demo_) applyConfig(cfg_);
    helpMarker("Start-up, close the breaker, take load in steps, start a motor, overload until the protection "
               "trips, recover. Touch any control to take over.");

    const bool compound = cfg_.layout == Layout::TandemCompound;
    bool ch = false;

    // ---- electrical ----
    ImGui::SeparatorText("Switchboard");
    const ImVec4 stc = snap_.breakerClosed ? ImVec4(0.4f, 1, 0.5f, 1) : (snap_.tripReason > 1 && snap_.tripReason != 6 ? ImVec4(1, 0.4f, 0.3f, 1) : ImVec4(0.8f, 0.8f, 0.8f, 1));
    ImGui::TextColored(stc, "%s", snap_.breakerMsg);
    if (ImGui::Button("Close breaker (K)", ImVec2(150, 0))) { ++ctl_.breakerClose; ch = true; }
    ImGui::SameLine();
    if (ImGui::Button("Open (O)", ImVec2(80, 0))) { ++ctl_.breakerOpen; ch = true; }
    ImGui::SameLine();
    if (ImGui::Button("Reset (T)", ImVec2(-1, 0))) { ++ctl_.resetTrips; ch = true; }
    ch |= ImGui::SliderFloat("Demand kW (-/=)", &ctl_.demandKw, 0.0f, static_cast<float>(cfg_.load.maxDemandKw), "%.0f kW");
    ch |= ImGui::SliderFloat("Power factor", &ctl_.demandPf, 0.6f, 1.0f, "%.2f");
    helpMarker("Lagging power factor of the adjustable load: more reactive current for the same kW.");
    ch |= ImGui::Checkbox("Lamps (L)", &ctl_.lamps);
    ImGui::SameLine();
    ch |= ImGui::Checkbox("Heater (H)", &ctl_.heater);
    ImGui::SameLine();
    ch |= ImGui::Checkbox("Motor (M)", &ctl_.motor);
    helpMarker("Lamps 30 kW, heater 40 kW, induction motor 37 kW (starting current 5x for ~2.5 s).");
    ch |= ImGui::SliderFloat("AVR voltage", &ctl_.avrSet, 0.9f, 1.1f, "%.3f pu");

    // ---- engine ----
    ImGui::SeparatorText("Engine");
    ch |= ImGui::SliderFloat("Stop valve", &ctl_.regulator, 0.0f, 1.0f, "%.2f");
    const bool turbine = cfg_.primeMover == PrimeMover::Turbine;
    if (!turbine) {
        ch |= ImGui::SliderFloat(compound ? "HP cut-off" : "Cut-off", &ctl_.cutoff, 0.05f, 1.0f, "%.2f");
        helpMarker("Valve travel: sets the cut-off. Early cut-off = more expansion = less steam per kWh but less maximum power.");
        if (compound) ch |= ImGui::SliderFloat("LP cut-off", &ctl_.cutoffLP, 0.05f, 1.0f, "%.2f");
        ImGui::Text("  cut-off %.0f %%%s", snap_.cutoff * 100.0, compound ? "" : "");
        if (compound) { ImGui::SameLine(); ImGui::Text(" / LP %.0f %%", snap_.cutoffLP * 100.0); }
    } else {
        ImGui::Text("  governor valve %.0f %%  %.2f kg/s  %.1f -> %.2f bar", snap_.governorThrottle * 100.0, snap_.turbFlow,
                    snap_.turbP1 / 1e5, snap_.turbP2 / 1e5);
        ImGui::Text("  efficiency %.0f %%  exhaust dryness %.2f", snap_.turbEta * 100.0, snap_.turbX2);
    }
    ch |= ImGui::Checkbox("Governor (G)", &ctl_.governor);
    if (!turbine) {
        ImGui::SameLine();
        ch |= ImGui::Checkbox("Drain cocks (C)", &ctl_.drainCocks);
    }
    ch |= ImGui::SliderFloat("Speed trim [ ]", &ctl_.governorSet, 0.0f, 1.0f, "%.2f");
    helpMarker("Governor speed setting. The governor has droop: speed falls as load rises, so trim it to bring "
               "the frequency back to 50 Hz.");
    ImGui::Text("  governor mid-band %.1f rpm = %.1f Hz", snap_.governorMidRpm,
                snap_.governorMidRpm / 60.0 * cfg_.alternator.beltRatio * cfg_.alternator.polePairs);
    if (!turbine) {
        const bool over = snap_.speedRatio > 1.0;
        ImGui::TextColored(over ? ImVec4(1, 0.45f, 0.3f, 1) : ImVec4(0.7f, 0.7f, 0.7f, 1),
                           "  piston %.1f m/s (limit %.1f)  bearings %.0f C", snap_.pistonSpeed,
                           snap_.pistonSpeedLimit, snap_.bearingTemp - 273.15);
    }
    ImGui::Button("Whistle (hold / Space)", ImVec2(-1, 0));
    const bool btn = ImGui::IsItemActive();
    const bool space = ImGui::IsKeyDown(ImGuiKey_Space) && !ImGui::GetIO().WantTextInput;
    if ((btn || space) != whistleHeld_) { whistleHeld_ = btn || space; ch = true; }

    // ---- fire & water ----
    ImGui::SeparatorText("Fire");
    ch |= ImGui::Checkbox("Automatic fireman", &ctl_.autoFire);
    helpMarker(cfg_.boilerType == BoilerType::OnceThrough
                   ? "Once-through: the firing holds the steam outlet temperature (fuel/water ratio); the feed pump holds the pressure."
                   : "Holds boiler pressure 0.4 bar below the safety valve by adjusting the firing rate.");
    if (ctl_.autoFire) ImGui::BeginDisabled();
    ch |= ImGui::SliderFloat("Firing rate (Q/E)", &ctl_.firing, 0.0f, 1.0f, "%.2f");
    if (ctl_.autoFire) ImGui::EndDisabled();
    ch |= ImGui::SliderFloat("Flue damper (R/F)", &ctl_.damper, 0.0f, 1.0f, "%.2f");
    ImGui::Text("  firing %.0f %%  coal %.0f kg/h  %.1f MW", snap_.firingActual * 100.0, snap_.burnRate * 3600.0,
                snap_.heatRelease / 1e6);

    ImGui::SeparatorText("Water");
    ch |= ImGui::Checkbox("Automatic feed", &ctl_.autoFeed);
    ImGui::SameLine();
    ch |= ImGui::Checkbox("Pump on (I)", &ctl_.injector);
    if (ctl_.autoFeed) ImGui::BeginDisabled();
    ch |= ImGui::SliderFloat("Feed valve (Z/X)", &ctl_.feedValve, 0.0f, 1.0f, "%.2f");
    if (ctl_.autoFeed) ImGui::EndDisabled();
    if (snap_.isOnceThrough) {
        ImGui::Text("  feed %.2f kg/s (min %.2f), walls %.0f C", snap_.injectorFeed, snap_.otMinFeed, snap_.otMetalT - 273.15);
        if (snap_.otBypass > 1e-3) ImGui::TextColored(ImVec4(1, 0.8f, 0.4f, 1), "  below Benson load: %.2f kg/s bypassed", snap_.otBypass);
        if (snap_.otWet) ImGui::TextColored(ImVec4(1, 0.5f, 0.3f, 1), "  WET STEAM at the outlet!");
    } else {
        ImGui::Text("  feed %.2f kg/s at %.0f C, evaporating %.2f", snap_.injectorFeed, snap_.feedTemp - 273.15,
                    std::max(0.0, snap_.steamGen));
    }
    if (cfg_.condenser.enabled) {
        ch |= ImGui::SliderFloat("Condenser water", &ctl_.coolingWater, 0.0f, 1.0f, "%.2f");
        helpMarker("Circulating water through the condenser. Less water = worse vacuum = less power.");
    }

    if (ch) { controlsChanged_ = true; applyControls(); }
    if (!audio_.running()) ImGui::TextColored(ImVec4(1, 0.4f, 0.3f, 1), "Audio device not available!");
    ImGui::SeparatorText("Keys");
    ImGui::TextDisabled("K close  O open  T reset   -/= demand\nL lamps  H heater  M motor\n"
                        "Up/Down stop valve  Left/Right cut-off\n[ ] speed trim  G governor  C drains\n"
                        "Q/E firing  R/F damper  I pump  Z/X feed");
}

void Ui::setupPanel() {
    if (!ImGui::CollapsingHeader("Plant setup (tweak & apply)")) return;
    EngineConfig& c = editCfg_;
    auto inD = [](const char* l, double& v, double step, const char* fmt) {
        ImGui::SetNextItemWidth(130);
        ImGui::InputDouble(l, &v, step, step * 10, fmt);
    };
    int pm = c.primeMover == PrimeMover::Turbine ? 1 : 0;
    const char* pms[] = {"Piston engine", "Steam turbine (condensing)"};
    ImGui::SetNextItemWidth(-1);
    if (ImGui::Combo("##primemover", &pm, pms, 2)) {
        if (pm == 1) {
            c.primeMover = PrimeMover::Turbine;
            c.condenser.enabled = true;
            if (c.turbine.etaDesign <= 0.0) c.turbine.etaDesign = 0.8;
        } else {
            EngineConfig p = Presets::basic();
            const double firing = c.firebox.maxFiringRate;
            applyBoilerType(p, c.boilerType);
            p.firebox.maxFiringRate = firing;
            refCfg_ = Presets::basic();
            c = p;
        }
    }
    const bool turbine = c.primeMover == PrimeMover::Turbine;
    if (!turbine) {
        int layout = static_cast<int>(c.layout);
        const char* layouts[] = {"Single cylinder", "Twin (2 x simple)", "Tandem compound"};
        ImGui::SetNextItemWidth(-1);
        if (ImGui::Combo("##layout", &layout, layouts, 3)) c.layout = static_cast<Layout>(layout);
    } else {
        int cls = c.turbine.etaDesign < 0.7 ? 0 : (c.turbine.etaDesign < 0.84 ? 1 : 2);
        const char* clss[] = {"Early Parsons, c.1900 (eta 0.60)", "Multi-stage, 1920s (eta 0.80)", "Modern (eta 0.86)"};
        ImGui::SetNextItemWidth(-1);
        if (ImGui::Combo("##turbclass", &cls, clss, 3)) c.turbine.etaDesign = cls == 0 ? 0.60 : (cls == 1 ? 0.80 : 0.86);
        helpMarker("A turbine runs at 3000 rpm with a 2-pole alternator on its shaft and must exhaust into a condenser. "
                   "Flow follows Stodola's ellipse law; efficiency is set by the blading and falls with wet exhaust "
                   "(Baumann rule).");
    }

    ImGui::SeparatorText("Boiler");
    {
        int bt = static_cast<int>(c.boilerType);
        const char* bts[] = {"Lancashire", "Locomotive-type", "Scotch marine (3-pass)", "Water-tube (Babcock & Wilcox)",
                             "Once-through (Benson)"};
        ImGui::SetNextItemWidth(-1);
        if (ImGui::Combo("##boiler", &bt, bts, kBoilerTypeCount)) {
            const double firing = c.firebox.maxFiringRate;
            applyBoilerType(c, static_cast<BoilerType>(bt));
            c.firebox.maxFiringRate = firing;
        }
        double lo, hi;
        boilerEfficiencyRange(c.boilerType, lo, hi);
        const char* dr = c.firebox.draught == Draught::Chimney ? "chimney draught"
                         : c.firebox.draught == Draught::Blast ? "blast-pipe draught (fan when condensing)" : "forced draught fans";
        ImGui::TextDisabled("  efficiency %.0f-%.0f %%, max %.0f bar, %s", lo * 100, hi * 100,
                            c.boiler.maxPressureGauge / 1e5, dr);
        helpMarker("Lancashire: huge water store, slow, cheap. Locomotive-type: small and quick to steam, blast-pipe "
                   "draught, efficiency falls when forced (Fry). Scotch marine: 3 gas passes, wet back, forced draught. "
                   "Water-tube: drum over an inclined tube bank, high pressure, stoker, economizer. Once-through: no drum, "
                   "supercritical - needs a turbine.");
    }

    ImGui::SeparatorText("Upgrades");
    ImGui::Checkbox("Superheater", &c.firebox.superheater.enabled);
    if (c.firebox.superheater.enabled) { ImGui::SameLine(); ImGui::SetNextItemWidth(120); float sz = static_cast<float>(c.firebox.superheater.size); if (ImGui::SliderFloat("size", &sz, 0.1f, 1.5f)) c.firebox.superheater.size = sz; }
    ImGui::Checkbox("Condenser", &c.condenser.enabled);
    if (c.condenser.enabled) {
        double air = c.condenser.airPartial / 1e5;
        inD("Air leakage (bar)", air, 0.01, "%.2f");
        c.condenser.airPartial = std::clamp(air, 0.01, 0.6) * 1e5;
        double ua = c.condenser.UA / 1000.0;
        inD("Condenser UA (kW/K)", ua, 5, "%.0f");
        c.condenser.UA = std::clamp(ua, 5.0, 300.0) * 1000.0;
    }
    ImGui::Checkbox("Economizer (flue gas heats the feed)", &c.firebox.economizer.enabled);
    ImGui::Checkbox("Feedwater heater", &c.feedHeater.enabled);
    if (c.feedHeater.enabled) { ImGui::SameLine(); ImGui::SetNextItemWidth(120); float e = static_cast<float>(c.feedHeater.effectiveness); if (ImGui::SliderFloat("eff.", &e, 0.2f, 0.95f)) c.feedHeater.effectiveness = e; }

    if (!turbine) {
    ImGui::SeparatorText("Engine speed & drive");
    {
        bool direct = c.directCoupled();
        const double rpm0 = c.ratedEngineRpm();
        if (ImGui::Checkbox("Direct-coupled (no belt)", &direct)) setEngineRpm(c, rpm0, direct);
        helpMarker("Belt drive: the belt ratio is chosen for the engine speed. Direct-coupled: the alternator sits on "
                   "the crankshaft and needs as many poles as 50 Hz takes at that speed (500 rpm -> 12 poles), "
                   "as on the high-speed sets of the 1890s.");
        int poles = c.alternator.polePairs;
        if (!direct) {
            double rpm = rpm0;
            inD("Engine rpm at 50 Hz", rpm, 5, "%.1f");
            if (std::abs(rpm - rpm0) > 1e-9) setEngineRpm(c, rpm, false);
            ImGui::SetNextItemWidth(130);
            if (ImGui::InputInt("Pole pairs", &poles)) {
                c.alternator.polePairs = std::clamp(poles, 1, 60);
                setEngineRpm(c, rpm0, false);
            }
            ImGui::TextDisabled("  belt 1 : %.2f, alternator %.0f rpm", c.alternator.beltRatio,
                                c.ratedEngineRpm() * c.alternator.beltRatio);
        } else {
            ImGui::SetNextItemWidth(130);
            if (ImGui::InputInt("Pole pairs", &poles)) c.alternator.polePairs = std::clamp(poles, 3, 60);
            ImGui::TextDisabled("  %d-pole alternator on the shaft: %.1f rpm", 2 * c.alternator.polePairs,
                                c.ratedEngineRpm());
        }
        int lub = static_cast<int>(c.lubrication);
        const char* lubs[] = {"Drip / sight-feed lubrication", "Forced lubrication (oil pump)"};
        ImGui::SetNextItemWidth(-1);
        if (ImGui::Combo("##lub", &lub, lubs, 2)) c.lubrication = static_cast<Lubrication>(lub);
    }
    }

    ImGui::SeparatorText("Boiler & engine");
    double setBar = c.boiler.safetySetGauge / 1e5;
    inD("Safety valve (bar g)", setBar, 0.5, "%.1f");
    c.boiler.safetySetGauge = std::clamp(setBar * 1e5, 2.0e5, c.maxSafetyGauge());
    if (c.boiler.safetySetGauge >= c.maxSafetyGauge() - 1.0)
        ImGui::TextDisabled("  limit: %s", c.boiler.maxPressureGauge > c.maxSafetyGauge() ? "piston engines ~60 bar" : "boiler design");
    double fire = c.firebox.maxFiringRate * 3600.0;
    inD("Max firing (kg/h coal)", fire, 20, "%.0f");
    c.firebox.maxFiringRate = std::clamp(fire, 50.0, 5000.0) / 3600.0;
    if (!turbine) {
    double bore = c.hp.bore * 1000, stroke = c.hp.stroke * 1000;
    inD(c.layout == Layout::TandemCompound ? "HP bore (mm)" : "Bore (mm)", bore, 5, "%.0f");
    inD("Stroke (mm)", stroke, 10, "%.0f");
    c.hp.bore = std::clamp(bore, 80.0, 1200.0) / 1000.0;
    c.hp.stroke = std::clamp(stroke, 100.0, 2000.0) / 1000.0;
    if (c.layout == Layout::TandemCompound) {
        double lpb = c.lp.bore * 1000;
        inD("LP bore (mm)", lpb, 5, "%.0f");
        c.lp.bore = std::clamp(lpb, 100.0, 2000.0) / 1000.0;
        c.lp.stroke = c.hp.stroke;
    } else {
        c.lp = c.hp;
    }
    double fw = c.mech.flywheelInertia / 1000.0;
    inD("Flywheel (t m^2)", fw, 1, "%.1f");
    c.mech.flywheelInertia = std::clamp(fw, 0.2, 500.0) * 1000.0;
    helpMarker("Left at the preset's value, the flywheel is re-sized to keep the same stored energy per kW "
               "(a faster engine needs a much lighter wheel).");
    }

    ImGui::SeparatorText("Alternator");
    ImGui::Checkbox("Size to the plant", &autoAlternator_);
    if (!autoAlternator_) {
        double kva = c.alternator.ratedKVA;
        inD("Rating (kVA)", kva, 10, "%.0f");
        c.alternator.ratedKVA = std::clamp(kva, 20.0, 5000.0);
    }

    // preview of the design that "Apply" will build
    EngineConfig sc = scaleHardware(refCfg_, c, autoAlternator_);
    ImGui::SeparatorText("Resulting design");
    if (turbine) {
        const double kva = c.alternator.ratedKVA;
        fitTurbine(sc, c.turbine.etaDesign);
        if (!autoAlternator_) { sc.alternator.ratedKVA = kva; sc.load.maxDemandKw = kva; }
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("%d x %s boiler%s, %.0f bar", sc.boilerCount, boilerTypeName(sc.boilerType),
                           sc.boilerCount > 1 ? "s in battery" : "", sc.boiler.safetySetGauge / 1e5);
        ImGui::TextWrapped("Turbine: %.2f kg/s design flow, %.1f bar / %.0f C in, %.2f bar out, valve %.0f mm",
                           sc.turbine.designFlow, sc.turbine.p1Design / 1e5, sc.turbine.T1Design - 273.15,
                           sc.turbine.p2Design / 1e5, std::sqrt(sc.turbine.valveArea * 4.0 / kPi) * 1000.0);
        ImGui::TextWrapped("3000 rpm, 2-pole alternator %.0f kVA", sc.alternator.ratedKVA);
        ImGui::PopStyleColor();
        if (ImGui::Button("Apply (restarts the plant)", ImVec2(-1, 0))) applyConfig(sc);
        return;
    }
    const double vp = sc.ratedPistonSpeed(), rpmR = sc.ratedEngineRpm();
    const bool fast = vp > sc.pistonSpeedLimit() || rpmR > sc.rpmLimit();
    ImGui::PushStyleColor(ImGuiCol_Text, fast ? ImVec4(1, 0.45f, 0.3f, 1) : ImVec4(0.6f, 0.9f, 0.6f, 1));
    ImGui::TextWrapped("Piston %.1f m/s (limit %.1f), %.0f rpm (limit %.0f)", vp, sc.pistonSpeedLimit(), rpmR,
                       sc.rpmLimit());
    if (fast)
        ImGui::TextWrapped("Too fast for the running gear: the bearings will run hot and the engine will be stopped. "
                           "Real engines ran at 2-5 m/s; 500 rpm needs a stroke of ~0.25-0.3 m and forced lubrication.");
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%d x %s boiler%s, feed pump %.1f kg/s", sc.boilerCount, boilerTypeName(sc.boilerType),
                       sc.boilerCount > 1 ? "s in battery" : "", sc.injectorFlow);
    ImGui::TextWrapped("Stop valve %.0f mm, exhaust %.0f mm, ports %.0f x %.0f mm",
                       std::sqrt(sc.regulatorArea * 4.0 / kPi) * 1000.0, std::sqrt(sc.exhaustPipeArea * 4.0 / kPi) * 1000.0,
                       sc.hp.valve.portLength * 1000.0, sc.hp.valve.portWidth * 1000.0);
    ImGui::TextWrapped("Rod %.2f m, flywheel %.1f t m^2, alternator %.0f kVA", sc.hp.rodLength,
                       sc.mech.flywheelInertia / 1000.0, sc.alternator.ratedKVA);
    ImGui::PopStyleColor();
    if (ImGui::Button("Apply (restarts the plant)", ImVec2(-1, 0))) applyConfig(sc);
}

// ---------------------------------------------------------------------------
void Ui::gaugesPanel() {
    const Snapshot& s = snap_;
    const float setBar = bar(s.safetySetAbs);
    const float maxBar = std::ceil(setBar * 1.3f / 2.0f) * 2.0f;
    const float kva = static_cast<float>(cfg_.alternator.ratedKVA);
    const float iRated = kva * 1e3f / (1.732f * static_cast<float>(cfg_.alternator.ratedVoltage));
    const float vRated = static_cast<float>(cfg_.alternator.ratedVoltage);
    const float rpmRated = static_cast<float>(cfg_.alternator.ratedFreq * 60.0 / cfg_.alternator.polePairs / cfg_.alternator.beltRatio);

    ui::DialSpec d[9];
    d[0] = {"Boiler", "bar", bar(s.pBoiler), 0.0f, maxBar, setBar};
    d[1] = {"Steam chest", "bar", bar(s.pChest), -1.0f, maxBar, setBar};
    d[3] = {"Power", "kW", static_cast<float>(s.genPower / 1e3), 0.0f, kva * 1.25f, kva, -1e30f, 0, 0, 0};
    d[4] = {"Volts", "V", static_cast<float>(s.genVoltage), 0.0f, vRated * 1.25f, vRated * 1.1f, -1e30f,
            vRated * 0.95f, vRated * 1.05f, 0};
    d[5] = {"Amps", "A", static_cast<float>(s.genCurrent), 0.0f, iRated * 1.5f, iRated * 1.2f, -1e30f, 0, 0, 0};
    d[6] = {"Frequency", "Hz", static_cast<float>(s.genFreq), 45.0f, 55.0f, 52.5f, 47.5f, 49.5f, 50.5f, 2};
    d[7] = {"Engine", "rpm", static_cast<float>(s.rpm), 0.0f, std::ceil(rpmRated * 1.3f / 10.0f) * 10.0f,
            rpmRated * static_cast<float>(cfg_.protection.overspeedPu), -1e30f, 0, 0, 0};
    d[8] = {"Power factor", "", static_cast<float>(s.genPf), 0.0f, 1.0f, 1e30f, 0.7f, 0.8f, 1.0f, 2};

    if (ImGui::BeginTable("dials", 3, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoPadInnerX)) {
        for (int i = 0; i < 9; ++i) {
            ImGui::TableNextColumn();
            const float w = ImGui::GetContentRegionAvail().x;
            if (i == 2 && s.isOnceThrough) {
                // no drum, no water level: the steam outlet temperature is what the fireman watches
                const ui::DialSpec t{"Steam out", "C", static_cast<float>(s.otOutletT - 273.15), 0.0f, 700.0f, 600.0f,
                                     -1e30f, 520.0f, 560.0f, 0};
                ui::DialGauge(t, w);
            } else if (i == 2) {
                // water gauge glass, centred in its cell and as tall as a dial
                const float h = w - 10.0f - ImGui::GetTextLineHeight() * 0.5f;
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + w * 0.5f - 22.0f);
                ui::GaugeGlass("Water", static_cast<float>(s.level), static_cast<float>(s.levelApparent),
                               static_cast<float>(s.crownLevel), 44.0f, std::max(60.0f, h - 18.0f));
            } else {
                ui::DialGauge(d[i], w);
            }
        }
        ImGui::EndTable();
    }

    if (ImGui::BeginTable("lamps", 2, ImGuiTableFlags_SizingStretchSame)) {
        auto lamp = [](const char* n, bool on, ImU32 c) { ImGui::TableNextColumn(); ui::Lamp(n, on, c); };
        lamp("Breaker closed", s.breakerClosed, IM_COL32(60, 220, 80, 255));
        lamp(s.bearingTrip ? "HOT BEARING" : "Overspeed trip", s.overspeedTrip || s.bearingTrip, IM_COL32(255, 60, 40, 255));
        lamp("Tripped", s.tripReason > 1 && s.tripReason != 6, IM_COL32(255, 60, 40, 255));
        lamp("Safety valve", s.safetyOpen, IM_COL32(255, 200, 60, 255));
        lamp("Under-frequency", s.ufTimer > 0.0, IM_COL32(255, 160, 40, 255));
        if (s.isOnceThrough) lamp("TUBE OVERHEAT", s.tubeTrip, IM_COL32(255, 50, 40, 255));
        else lamp("LOW WATER", s.lowWater, IM_COL32(255, 50, 40, 255));
        lamp("Over-current", s.ocTimer > 0.0, IM_COL32(255, 160, 40, 255));
        lamp("Black smoke", s.airExcess < 1.0 && s.burnRate > 0.01, IM_COL32(150, 150, 150, 255));
        ImGui::EndTable();
    }
    ImGui::Text("%.0f kvar   field %.2f pu%s", s.genReactive / 1e3, s.genField, s.motorStarting ? "   motor starting..." : "");
}

void Ui::energyPanel() {
    const Snapshot& s = snap_;
    // long-term averages for the economics
    const float a = std::min(1.0f, ImGui::GetIO().DeltaTime / 20.0f);
    if (s.genPower > 2000.0) {
        coalAvg_ += (s.coalRate - coalAvg_) * a;
        steamAvg_ += (s.steamRate - steamAvg_) * a;
        effAvg_ += (s.overallEff - effAvg_) * a;
    }

    {
        const Bottleneck bn = liveBottleneck(s);
        ImGui::TextUnformatted("Limiting factor:");
        ImGui::PushStyleColor(ImGuiCol_Text, bn.limiting ? ImVec4(1, 0.6f, 0.3f, 1) : ImVec4(0.5f, 0.9f, 0.5f, 1));
        ImGui::TextWrapped("%s", bn.what);
        ImGui::PopStyleColor();
        if (bn.hint[0]) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("%s", bn.hint);
            ImGui::PopStyleColor();
        }
    }
    ImGui::TextUnformatted("Where the coal's energy goes");
    const double fuel = std::max(1.0, s.fuelPower);
    struct Stage { const char* name; double w; ImU32 c; };
    const Stage st[] = {
        {"Coal heat", s.fuelPower, IM_COL32(120, 90, 70, 255)},
        {"Into boiler (incl. storage)", s.steamPower, IM_COL32(200, 120, 60, 255)},
        {s.isTurbine ? "Turbine (blading)" : "Indicated (cylinders)", s.indicatedPower, IM_COL32(220, 190, 70, 255)},
        {"Shaft", s.shaftPower, IM_COL32(170, 200, 90, 255)},
        {"Electric", s.genPower, IM_COL32(90, 200, 255, 255)},
    };
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float w = ImGui::GetContentRegionAvail().x;
    for (const auto& x : st) {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float frac = static_cast<float>(std::clamp(x.w / fuel, 0.0, 1.0));
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + 18), IM_COL32(40, 40, 45, 255), 3.0f);
        dl->AddRectFilled(p, ImVec2(p.x + std::max(2.0f, w * frac), p.y + 18), x.c, 3.0f);
        char buf[96];
        std::snprintf(buf, sizeof buf, "%s  %.0f kW  (%.1f %%)", x.name, x.w / 1e3, frac * 100.0);
        dl->AddText(ImVec2(p.x + 5, p.y + 2), IM_COL32(255, 255, 255, 235), buf);
        ImGui::Dummy(ImVec2(w, 20));
    }
    if (ImGui::BeginTable("econ", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        auto row = [](const char* k, const char* fmt, double v) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(k);
            ImGui::TableSetColumnIndex(1); ImGui::Text(fmt, v);
        };
        row("Electric output", "%.1f kW", s.genPower / 1e3);
        row("Coal per kWh (steady state)", "%.2f kg", coalAvg_);
        row("Coal per kWh (firing now)", "%.2f kg", s.coalRateNow);
        row("Steam per kWh (20 s avg)", "%.1f kg", steamAvg_);
        row("Overall efficiency", "%.1f %%", effAvg_ * 100.0);
        row("Energy delivered", "%.2f kWh", s.energyKWh);
        row("Coal burnt", "%.1f kg", s.coalTotal);
        row("Make-up water", "%.0f kg", s.waterTotal);
        row("Boiler efficiency", "%.0f %%", s.boilerEff * 100.0);
        row("Combustion efficiency", "%.0f %%", s.combustionEff * 100.0);
        if (s.econPower > 1.0) row("Economizer (feed in)", "%.0f kW", s.econPower / 1e3);
        if (s.fanPower > 1.0) row("Draught fans (station load)", "%.1f kW", s.fanPower / 1e3);
        row("Stack temperature", "%.0f C", s.stackTemp - 273.15);
        row("Generator losses", "%.1f kW", s.genLoss / 1e3);
        row("Cylinder condensation", "%.0f kg/h", s.cylCondensation * 3600.0);
        row("Steam temperature", "%.0f C", s.steamTemp - 273.15);
        if (s.condensing) {
            row("Condenser", "%.3f bar abs", s.pCondenser / 1e5);
            row("Cooling water out", "%.1f C", s.coolingOutT - 273.15);
            row("Heat to cooling water", "%.0f kW", s.heatRejected / 1e3);
        } else {
            row("Exhaust", "%.2f bar abs", s.pExhaust / 1e5);
        }
        ImGui::EndTable();
    }
}

void Ui::plotsPanel() {
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float pvW = std::min(avail.x * 0.42f, 420.0f);
    const float h = avail.y - 4;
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
    const bool compound = snap_.layout == Layout::TandemCompound;
    ImGui::BeginGroup();
    if (snap_.isTurbine) {
        const Snapshot& s = snap_;
        ImGui::Text("Mollier chart: %.1f -> %.2f bar, eta %.0f %%, exit x %.2f", s.turbP1 / 1e5, s.turbP2 / 1e5,
                    s.turbEta * 100.0, s.turbX2);
        ui::MollierDiagram("hs", {s.pBoiler, s.turbP1, s.turbP2, s.turbH0, s.turbS0, s.turbS1, s.turbH2s, s.turbH2, s.turbS2},
                           ImVec2(pvW, h - ImGui::GetTextLineHeightWithSpacing() * 2));
        ImGui::TextDisabled("throttle  - - isentropic  -- actual expansion (Baumann wetness loss)");
    } else {
    ImGui::TextUnformatted("Indicator diagram (p-V, last revolution)");
    ui::PvDiagram("pv", traces, nEnds, cols, vMax * 1.05f, static_cast<float>(snap_.safetySetAbs * 1.1),
                  ImVec2(pvW, h - ImGui::GetTextLineHeightWithSpacing() * 2));
    for (int e = 0; e < nEnds; ++e) {
        if (e) ImGui::SameLine();
        const char* nm = compound ? (e / 2 == 0 ? "HP" : "LP") : (e / 2 == 0 ? "cyl1" : "cyl2");
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(cols[e]), "%s %s", nm, e % 2 ? "crank" : "head");
    }
    }
    ImGui::EndGroup();
    ImGui::SameLine();

    ImGui::BeginGroup();
    const float w = ImGui::GetContentRegionAvail().x;
    const float ph = (h - 5 * ImGui::GetTextLineHeightWithSpacing()) / 4.0f;
    std::vector<float> kw, hz, pb, rpm;
    for (const auto& sv : slow_) { kw.push_back(sv.kw); hz.push_back(sv.hz); pb.push_back(sv.pBoiler); rpm.push_back(sv.rpm); }
    char ov[64];
    const float kva = static_cast<float>(cfg_.alternator.ratedKVA);
    std::snprintf(ov, sizeof ov, "%.1f kW", snap_.genPower / 1e3);
    ImGui::PlotLines("##kw", kw.data(), static_cast<int>(kw.size()), 0, ov, 0.0f, kva * 1.2f, ImVec2(w, ph));
    ImGui::TextDisabled("electric power (60 s)");
    std::snprintf(ov, sizeof ov, "%.2f Hz", snap_.genFreq);
    ImGui::PlotLines("##hz", hz.data(), static_cast<int>(hz.size()), 0, ov, 45.0f, 55.0f, ImVec2(w, ph));
    ImGui::TextDisabled("frequency (60 s, trip below 47.5 / above 52.5 Hz)");
    std::snprintf(ov, sizeof ov, "%.2f bar", bar(snap_.pBoiler));
    ImGui::PlotLines("##pb", pb.data(), static_cast<int>(pb.size()), 0, ov, 0.0f, bar(snap_.safetySetAbs) * 1.1f, ImVec2(w, ph));
    ImGui::TextDisabled("boiler pressure (60 s)");
    std::snprintf(ov, sizeof ov, "%.1f rpm", snap_.rpm);
    ImGui::PlotLines("##rpm", rpm.data(), static_cast<int>(rpm.size()), 0, ov, 0.0f, FLT_MAX, ImVec2(w, ph));
    ImGui::TextDisabled("engine speed (60 s)");
    ImGui::EndGroup();

    slowTimer_ += ImGui::GetIO().DeltaTime;
    if (slowTimer_ > 0.1f) {
        slowTimer_ = 0;
        slow_.push_back({static_cast<float>(snap_.time), bar(snap_.pBoiler), static_cast<float>(snap_.genPower / 1e3),
                         static_cast<float>(snap_.genFreq), static_cast<float>(snap_.genVoltage),
                         static_cast<float>(snap_.rpm), static_cast<float>(snap_.levelApparent)});
        if (slow_.size() > 600) slow_.pop_front();
    }
}

void Ui::audioPanel() {
    bool ch = false;
    ch |= ImGui::SliderFloat("Master", &mix_.master, 0.0f, 2.0f, "%.2f");
    ch |= ImGui::SliderFloat("Listener distance", &mix_.distance, 3.0f, 300.0f, "%.0f m", ImGuiSliderFlags_Logarithmic);
    ch |= ImGui::SliderFloat("Exhaust / chuff", &mix_.exhaust, 0.0f, 2.0f);
    ch |= ImGui::SliderFloat("Whistle", &mix_.whistle, 0.0f, 2.0f);
    ch |= ImGui::SliderFloat("Machinery & alternator", &mix_.mechanical, 0.0f, 2.0f);
    ch |= ImGui::SliderFloat("Steam leaks", &mix_.steamLeaks, 0.0f, 2.0f);
    ch |= ImGui::SliderFloat("Fire", &mix_.fire, 0.0f, 2.0f);
    ch |= ImGui::SliderFloat("Reverb", &mix_.reverb, 0.0f, 2.0f);
    if (ch) sim_.setMix(mix_);
    ImGui::Text("Device: %s", audio_.running() ? audio_.deviceName() : "(none)");
    const float rmsDb = 20.0f * std::log10(snap_.audioRms + 1e-6f);
    ImGui::ProgressBar(std::clamp((rmsDb + 60.0f) / 60.0f, 0.0f, 1.0f), ImVec2(-1, 0), "");
    ImGui::SameLine(10);
    ImGui::Text("%.0f dBFS rms", rmsDb);
    std::vector<float> win(2048);
    for (size_t i = 0; i < win.size(); ++i) win[i] = scope_[(scopePos_ + scope_.size() - win.size() + i) % scope_.size()];
    const float w = ImGui::GetContentRegionAvail().x;
    const float hRem = ImGui::GetContentRegionAvail().y;
    ui::Spectrum("spec", win, sim_.sampleRate(), ImVec2(w, std::max(50.0f, hRem - 6)));
}

} // namespace steam

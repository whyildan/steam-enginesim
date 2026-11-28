// Steam Engine Simulator - entry point.
//
//   steamsim [--demo] [--preset mill]  GUI (default); --demo plays the scripted timeline
//   steamsim --render out.wav [--preset loco|mill] [--seconds 40] [--csv out.csv]
//                                    headless render of the demo scenario
//   steamsim --play [--preset loco|mill] [--seconds 40]
//                                    play the demo scenario live, no GUI

#include "audio/AudioDevice.h"
#include "audio/Scenario.h"
#include "audio/Simulator.h"
#include "physics/EngineConfig.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#ifdef STEAMSIM_GUI
#include "app/App.h"
#endif

using namespace steam;

namespace {

struct Args {
    std::string render, csv, preset = "loco";
    double seconds = 40.0;
    bool play = false;
    bool demo = false;
};

Args parse(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        const std::string s = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (s == "--render") a.render = next();
        else if (s == "--csv") a.csv = next();
        else if (s == "--preset") a.preset = next();
        else if (s == "--seconds") a.seconds = std::atof(next().c_str());
        else if (s == "--play") a.play = true;
        else if (s == "--demo") a.demo = true;
        else if (s == "--help" || s == "-h") {
            std::printf("steamsim [--demo] [--render out.wav | --play] [--preset loco|mill] [--seconds N] [--csv out.csv]\n");
            std::exit(0);
        }
    }
    return a;
}

int renderOffline(const Args& a) {
    const EngineConfig cfg = Presets::byName(a.preset);
    const int fs = 48000;
    Simulator sim(cfg, static_cast<float>(fs));
    const size_t total = static_cast<size_t>(a.seconds * fs);
    std::vector<float> audio(total * 2);
    FILE* csv = a.csv.empty() ? nullptr : std::fopen(a.csv.c_str(), "w");
    if (csv) std::fprintf(csv, "t,p_boiler_barg,level,p_chest_barg,p_exhaust_barg,exhaust_kgps,jet_ms,rpm,speed_kmh,cutoff,regulator,safety_kgps,gas_K,burn_kgps,heat_MW,power_kW,slip_ms\n");

    const int block = 480; // 10 ms
    Snapshot snap;
    for (size_t i = 0; i < total; i += block) {
        const int n = static_cast<int>(std::min<size_t>(block, total - i));
        const double t = static_cast<double>(i) / fs;
        sim.processWith(scenarioControls(cfg.type, t), audio.data() + 2 * i, n);
        if (csv && sim.fetchSnapshot(snap)) {
            std::fprintf(csv, "%.3f,%.4f,%.4f,%.4f,%.4f,%.4f,%.1f,%.2f,%.2f,%.3f,%.3f,%.4f,%.1f,%.4f,%.3f,%.1f,%.3f\n",
                         snap.time, (snap.pBoiler - 101325) / 1e5, snap.levelApparent,
                         (snap.pChest - 101325) / 1e5, (snap.pExhaust - 101325) / 1e5, snap.exhaustFlow,
                         snap.exhaustJetVel, snap.rpm, snap.speed * 3.6, snap.cutoff, snap.effectiveRegulator,
                         snap.safetyFlow, snap.gasTemp, snap.burnRate, snap.heatRelease / 1e6,
                         snap.indicatedPower / 1e3, snap.slipVel);
        }
        // drain rings so they do not fill (unused offline)
        while (sim.telemetry().pop()) {}
        while (sim.scope().pop()) {}
    }
    if (csv) std::fclose(csv);
    if (!writeWav(a.render.c_str(), audio.data(), total, 2, fs)) {
        std::fprintf(stderr, "failed to write %s\n", a.render.c_str());
        return 1;
    }
    std::printf("rendered %.1f s of '%s' to %s\n", a.seconds, cfg.name.c_str(), a.render.c_str());
    return 0;
}

int playLive(const Args& a) {
    const EngineConfig cfg = Presets::byName(a.preset);
    Simulator sim(cfg, 48000.0f);
    AudioDevice dev;
    if (!dev.start(&sim)) {
        std::fprintf(stderr, "could not open audio device\n");
        return 1;
    }
    std::printf("playing '%s' on %s\n", cfg.name.c_str(), dev.deviceName());
    const auto t0 = std::chrono::steady_clock::now();
    for (;;) {
        const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (t > a.seconds) break;
        sim.controls().store(scenarioControls(cfg.type, t));
        while (sim.telemetry().pop()) {}
        while (sim.scope().pop()) {}
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    dev.stop();
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    const Args a = parse(argc, argv);
    if (!a.render.empty()) return renderOffline(a);
    if (a.play) return playLive(a);
#ifdef STEAMSIM_GUI
    App app;
    return app.run(a.demo, a.preset.c_str());
#else
    std::printf("GUI not built; use --render or --play\n");
    return 0;
#endif
}

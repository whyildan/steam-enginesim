// Steam power plant simulator - entry point.
//
//   steamsim [--demo] [--preset basic|improved|best|highspeed]   GUI (default); --demo plays the scripted timeline
//   steamsim --render out.wav [--preset ...] [--seconds 90] [--csv out.csv]
//                                    headless render of the demo scenario
//   steamsim --play [--preset ...] [--seconds 90]   play the demo scenario live, no GUI
//   steamsim --bench                 compare plant configurations (max kWe, kg/kWh, efficiency)

#include "audio/AudioDevice.h"
#include "audio/Scenario.h"
#include "audio/Simulator.h"
#include "physics/Bench.h"
#include "physics/EngineConfig.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <future>
#include <string>
#include <thread>
#include <vector>

#ifdef STEAMSIM_GUI
#include "app/App.h"
#endif

using namespace steam;

namespace {

struct Args {
    std::string render, csv, preset = "basic", boiler;
    double seconds = kScenarioLength;
    bool play = false;
    bool demo = false;
    bool bench = false;
};

Args parse(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        const std::string s = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (s == "--render") a.render = next();
        else if (s == "--csv") a.csv = next();
        else if (s == "--preset") a.preset = next();
        else if (s == "--boiler") a.boiler = next();
        else if (s == "--seconds") a.seconds = std::atof(next().c_str());
        else if (s == "--play") a.play = true;
        else if (s == "--demo") a.demo = true;
        else if (s == "--bench") a.bench = true;
        else if (s == "--help" || s == "-h") {
            std::printf("steamsim [--demo] [--preset basic|improved|best|highspeed]\n"
                        "         [--boiler lancashire|loco|scotch|watertube|oncethrough]\n"
                        "steamsim --render out.wav [--csv out.csv] [--seconds N] [--preset ...]\n"
                        "steamsim --play [--seconds N] [--preset ...]\n"
                        "steamsim --bench\n");
            std::exit(0);
        }
    }
    if (!a.boiler.empty()) a.preset += ":" + a.boiler;
    return a;
}

int renderOffline(const Args& a) {
    const EngineConfig cfg = Presets::byName(a.preset);
    const int fs = 48000;
    Simulator sim(cfg, static_cast<float>(fs));
    const size_t total = static_cast<size_t>(a.seconds * fs);
    std::vector<float> audio(total * 2);
    FILE* csv = a.csv.empty() ? nullptr : std::fopen(a.csv.c_str(), "w");
    if (csv) std::fprintf(csv, "t,p_boiler_barg,level,p_chest_barg,p_exhaust_bara,rpm,freq_hz,volt_v,current_a,power_kw,"
                               "breaker,trip,indicated_kw,steam_kgph,coal_kgph,superheat_k,feed_c,cond_bara,firing\n");
    const int block = 480; // 10 ms
    Snapshot snap;
    for (size_t i = 0; i < total; i += block) {
        const int n = static_cast<int>(std::min<size_t>(block, total - i));
        const double t = static_cast<double>(i) / fs;
        sim.processWith(scenarioControls(cfg, t), audio.data() + 2 * i, n);
        if (csv && sim.fetchSnapshot(snap)) {
            std::fprintf(csv, "%.3f,%.4f,%.4f,%.4f,%.4f,%.2f,%.3f,%.1f,%.1f,%.2f,%d,%d,%.1f,%.1f,%.1f,%.1f,%.1f,%.4f,%.3f\n",
                         snap.time, (snap.pBoiler - 101325) / 1e5, snap.levelApparent, (snap.pChest - 101325) / 1e5,
                         snap.pExhaust / 1e5, snap.rpm, snap.genFreq, snap.genVoltage, snap.genCurrent,
                         snap.genPower / 1e3, snap.breakerClosed ? 1 : 0, snap.tripReason, snap.indicatedPower / 1e3,
                         snap.regulatorFlow * 3600.0, snap.burnRate * 3600.0, snap.superheat, snap.feedTemp - 273.15,
                         snap.pCondenser / 1e5, snap.firingActual);
        }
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
        sim.controls().store(scenarioControls(cfg, t));
        while (sim.telemetry().pop()) {}
        while (sim.scope().pop()) {}
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    dev.stop();
    return 0;
}

int runBenchTable() {
    struct Case { const char* name; EngineConfig cfg; };
    std::vector<Case> cases;
    cases.push_back({"Basic (single, non-condensing)", Presets::basic()});
    { EngineConfig c = Presets::basic(); c.feedHeater.enabled = true; cases.push_back({"Basic + feedwater heater", c}); }
    { EngineConfig c = Presets::basic(); c.firebox.superheater.enabled = true; cases.push_back({"Basic + superheater", c}); }
    { EngineConfig c = Presets::basic(); c.condenser.enabled = true; cases.push_back({"Basic + condenser", c}); }
    cases.push_back({"Improved (twin + SH + feed heater)", Presets::improved()});
    { EngineConfig c = Presets::best(); c.condenser.enabled = false; c.firebox.superheater.enabled = false;
      c.feedHeater.enabled = false; cases.push_back({"Compound only", c}); }
    cases.push_back({"Best (compound+SH+cond+FWH)", Presets::best()});
    cases.push_back({"High-speed (500 rpm compound + FWH)", Presets::highSpeed()});
    cases.push_back({"Basic engine, locomotive-type boiler", Presets::byName("basic:loco")});
    cases.push_back({"Basic engine, Scotch marine boiler", Presets::byName("basic:scotch")});
    cases.push_back({"Basic engine, water-tube boiler", Presets::byName("basic:watertube")});
    cases.push_back({"Turbine: Lancashire + early Parsons", Presets::turbineEarly()});
    cases.push_back({"Turbine: water-tube 40 bar, 1920s", Presets::turbineWaterTube()});
    cases.push_back({"Supercritical once-through + turbine", Presets::supercritical()});

    std::printf("Running %zu plant configurations in parallel (a few minutes)...\n\n", cases.size());
    struct Out { BenchResult maxc, part; };
    std::vector<std::future<Out>> jobs;
    for (const auto& c : cases) {
        const EngineConfig cfg = c.cfg;
        jobs.push_back(std::async(std::launch::async, [cfg]() {
            Out o;
            o.maxc = findMaxContinuous(cfg, 150.0, 6);
            BenchOptions opt;
            opt.demandKw = 0.6 * o.maxc.kWe;   // economics at 60 % of the plant's own maximum
            opt.seconds = 130.0;
            o.part = runBench(cfg, opt);
            return o;
        }));
    }
    std::printf("| Configuration | max continuous kWe | limited by | steam kg/kWh | coal kg/kWh | overall eff. | steam C | bar g | condenser bar abs |\n");
    std::printf("|---|---:|---|---:|---:|---:|---:|---:|---:|\n");
    for (size_t i = 0; i < cases.size(); ++i) {
        const Out o = jobs[i].get();
        const EngineConfig& cf = cases[i].cfg;
        std::printf("| %s | %.0f | %s | %.1f | %.2f | %.1f %% | %.0f | %.0f | %.2f |\n", cases[i].name, o.maxc.kWe, o.maxc.limit,
                    o.part.steamRate, o.part.coalRate, o.part.overallEff * 100.0,
                    o.part.steamTempC, o.part.pBoilerBarG, o.part.pCondBar);
        std::fflush(stdout);
        (void)cf;
    }
    std::printf("\nmax continuous = highest demand the plant sustains at full firing with f >= 48.5 Hz and no trip; "
                "economics at 60 %% of that.\n");
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    const Args a = parse(argc, argv);
    if (a.bench) return runBenchTable();
    if (!a.render.empty()) return renderOffline(a);
    if (a.play) return playLive(a);
#ifdef STEAMSIM_GUI
    App app;
    return app.run(a.demo, a.preset.c_str());
#else
    std::printf("GUI not built; use --render, --play or --bench\n");
    return 0;
#endif
}

# Steam Engine Simulator

A real-time, physics-based steam engine simulator in C++20 with CMake. It models the whole chain:

**fire → boiler (pressure, water level) → regulator → steam chest → slide valve → cylinders → blast pipe → chimney**

The mechanics are either a **locomotive** (2-cylinder 0-6-0 pulling a train) or a **stationary mill engine** (1 cylinder, flywheel, Watt governor).

All sound is synthesised from the simulated flows and forces, with no recorded samples. The chuffs come straight from the mass flow through the blast pipe, so their timing, strength and timbre follow the physics. The animated cutaway shows the engine, the water, the steam and the fire, all driven by the same state.

The papers behind each model are listed in [docs/REFERENCES.md](docs/REFERENCES.md).

## Build

Requirements: CMake ≥ 3.24 and a C++20 compiler (tested with Visual Studio 2026 Build Tools). The dependencies (GLFW, Dear ImGui, miniaudio, doctest) are downloaded automatically by `FetchContent`.

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release
```

Options: `-DSTEAMSIM_BUILD_GUI=OFF` builds only the headless tools, and `-DSTEAMSIM_BUILD_TESTS=OFF` skips the tests.

## Run

```powershell
build\Release\steamsim.exe                       # GUI, locomotive
build\Release\steamsim.exe --preset mill         # GUI, mill engine
build\Release\steamsim.exe --demo                # GUI with the scripted demo run (touch a control to take over)
build\Release\steamsim.exe --render loco.wav --csv loco.csv --seconds 40      # headless WAV + telemetry
build\Release\steamsim.exe --play --preset mill  # play the demo live, no window
```

### Controls

| Key | Action |
|---|---|
| Up / Down | Regulator (throttle) |
| Left / Right | Reverser / cut-off (locomotive: through mid gear into reverse) |
| Space | Whistle (hold). The *Valve opening* slider makes it "quill". |
| Q / E | Firing rate (coal fed) |
| R / F | Ashpan / flue damper (combustion air) |
| B / N | Brake (locomotive) / mill load |
| I | Injector / feed pump on/off |
| Z / X | Water feed valve (how much water goes in) |
| C | Cylinder drain cocks |
| G | Watt governor (mill) |
| S | Sanding (locomotive) |

Things to try:
- Open the regulator wide in full gear on a **wet rail** to make the wheels slip.
- Notch the reverser back as speed rises. The beats get softer, the p-V diagram gets slimmer, and steam use drops.
- Fire hard with the regulator shut until the **safety valve** lifts.
- Run the injector and set the water feed valve to balance the evaporation. Too much water drops the pressure; too little uncovers the crown sheet (LOW WATER).
- Damp the fire with the damper, then open it again: the unburnt coal flares up.
- Overfire with little air to get **black smoke**.
- On the mill engine, step the load and watch the **governor** balls move and the throttle hunt.

## How it works

### Physics (`src/physics`)
- **SteamTables:** IAPWS-IF97 Region 4 saturation line plus interpolated saturated-property tables.
- **Firebox:** fresh coal ignites with a lag and burns as fast as the air allows (the damper throttles the air); excess coal piles up unburnt and burns off later, and a firebox gas energy balance. Heat reaches the water by firebox radiation (εσA(Tg⁴−Tw⁴)) and fire-tube convection (ε-NTU). Draft comes from the chimney, the blower and the exhaust ejector, giving the locomotive's "harder it works, harder it draws" feedback.
- **Boiler:** Åström-Bell lumped two-phase model with states M and U. Each step solves for pressure and water volume, with metal heat capacity. It includes swell/shrink, a pop safety valve with blowdown (Napier-consistent flow), the feedwater cooling effect and low-water/priming warnings.
- **Cylinder:** double-acting, with an ideal-gas control volume for each end. A D slide valve on an eccentric (lap, lead, exhaust lap, variable travel = cut-off) gives the valve-diagram port areas. Slider-crank volumes and wall heat exchange are included. Torque comes from virtual work.
- **Drivetrain:** locomotive wheelset with a creep/adhesion law (emergent wheel slip), Davis train resistance, grade and brakes. Mill: flywheel, load and a second-order Watt governor.
- **Rates:** everything fast runs at 96 kHz (2 substeps per audio sample). The boiler and firebox update at 1 kHz.

### Sound (`src/audio`)
- **Chuff:** monopole d(ṁ)/dt of the blast-pipe flow, plus Lighthill jet noise from the nozzle and from the exhaust-port release jets (p ∝ sqrt(ṁU⁷), Strouhal-tracked spectrum). This feeds a smokebox Helmholtz resonance and a chimney digital waveguide.
- **Whistle:** quarter-wave bells in steam (f = c/4L), a multi-chime chord, tone onset above a flow threshold, and breathy noise and pitch wander when the valve is cracked.
- **Leaks:** drain cocks (panned per cylinder), safety-valve roar with flutter, and injector hiss.
- **Mechanical:** modal resonators excited at dead centres (rod knock) and valve reversal, rail-joint clicks for every axle, rolling noise, wheel-slip grind and flywheel whoosh.
- **Listener:** distance attenuation, air absorption, ground reflection, reverb and a limiter.

### Threads
The simulation runs **inside the audio callback**, so the exhaust pulses are sample-accurate. The UI thread writes controls through atomics. It reads a lock-free triple-buffered snapshot plus SPSC telemetry and scope rings (`src/core/Concurrency.h`).

### Visuals (`src/app`)
The `EngineView` cutaway shows:
- the water level with boiling bubbles (rate ∝ evaporation)
- black-body-coloured fire and tubes
- steam spaces, pipes and cylinder ends coloured by pressure
- a moving slide valve, piston, rods, wheels or flywheel, and the governor
- particles spawned from the simulated mass flows: exhaust puffs synced to the beats, smoke whose darkness follows the air supply, and plumes from the safety valve, whistle and drain cocks

An inset shows each cylinder with its ports and D-valve. The bottom panel draws the live **indicator (p-V) diagram**.

## Layout

```
src/core     constants, controls, lock-free buffers
src/physics  steam tables, orifice flow, firebox, boiler, cylinder, drivetrain, engine, presets
src/audio    DSP blocks, sound model, simulator, scenario, audio device, miniaudio impl
src/app      GLFW/ImGui app, panels, widgets (dials, gauge glass, p-V), engine cutaway view
tests        doctest unit tests (IF97 values, conservation, safety valve, valve timing, 4 beats/rev, governor)
docs         REFERENCES.md
```

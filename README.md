# Steam Power Plant Simulator

A real-time, physics-based simulator of a **steam power house**, written in C++20 with CMake. The sandbox for a later campaign. It models the whole chain:

**coal fire → boiler (pressure, water level) → superheater → stop valve + Watt governor → engine (single / twin / tandem compound) → flywheel → belt → AC alternator → switchboard (breaker, protection) → electrical loads**, plus an optional **condenser** and **feedwater heater**.

- **Sound:** synthesised from the simulated flows and forces, with no samples. It includes exhaust beats, the whistle, drain cocks, the safety valve, rod knock, a generator hum that follows frequency and load, motor-start growl and a breaker clunk.
- **Visuals:** the animated cutaway shows the fire, water, steam, engine, alternator, switchboard and lamps from the same state.
- **Sources:** the papers and classic texts behind each model are listed in [docs/REFERENCES.md](docs/REFERENCES.md).

## Build

Requirements: CMake ≥ 3.24 and a C++20 compiler (tested with Visual Studio 2026 Build Tools). GLFW, Dear ImGui, miniaudio and doctest are downloaded automatically.

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release
```

## Run

```powershell
build\Release\steamsim.exe                         # GUI, Basic plant
build\Release\steamsim.exe --preset best --demo    # Best plant with the scripted demo (touch any control to take over)
build\Release\steamsim.exe --bench                 # compare configurations: max kWe, kg/kWh, efficiency
build\Release\steamsim.exe --render out.wav --csv out.csv --preset improved   # headless WAV + telemetry
```

Presets:
- **Basic:** single cylinder, non-condensing.
- **Improved:** twin cylinders + superheater + feedwater heater.
- **Best:** tandem compound + superheater + condenser + feedwater heater.

## How much electricity? (`--bench`)

Same Lancashire boiler (max 360 kg/h coal, 8.5 bar) and a 250 kVA alternator for every row. Coal figures are steady state.

| Configuration | max continuous kWe | steam kg/kWh @90 kW | coal kg/kWh @90 kW | overall efficiency |
|---|---:|---:|---:|---:|
| Basic (single, non-condensing) | 144 (boiler-limited) | 19.4 | 2.86 | 4.3 % |
| Basic + feedwater heater | 153 | 19.4 | 2.63 | 4.7 % |
| Basic + superheater | 157 | 16.1 | 2.52 | 4.9 % |
| Basic + condenser | 170 (boiler-limited) | 16.7 | 2.45 | 5.1 % |
| Improved (twin + SH + FWH) | 179 | 17.8 | 2.54 | 4.9 % |
| Compound only | 136 | 16.3 | 2.45 | 5.1 % |
| **Best** (compound + SH + condenser + FWH) | 179 (engine-limited at 60 % cut-off) | **9.6** | **1.56** | **7.9 %** |

These match historical practice: small simple non-condensing engines used 15–20 kg steam/kWh, and good compound condensing superheated sets 7–10.

"Engine-limited" rows can give more power with a longer cut-off. The compound's limit at 60 % cut-off is an under-frequency trip, so lengthening the cut-off raises it.

## What can be tweaked

**Live controls**

| Group | Control | Keys |
|---|---|---|
| Switchboard | Close / open breaker, reset trips | K / O / T |
| | Demand kW | - / = |
| | Power factor | |
| | Lamps 30 kW, heater 40 kW, motor 37 kW (5× inrush) | L / H / M |
| | AVR voltage | |
| Engine | Stop valve | Up / Down |
| | Cut-off (HP and LP for compound) | Left / Right |
| | Governor on/off and speed trim | G, [ / ] |
| | Drain cocks | C |
| | Whistle | Space |
| Fire | Automatic fireman or manual firing rate | Q / E |
| | Flue damper | R / F |
| Water | Automatic feed or pump + feed valve | I, Z / X |
| | Condenser cooling water | |

**Plant setup** (apply restarts the plant)
- Engine layout.
- Superheater (size), condenser (air leakage, UA), feedwater heater (effectiveness).
- Alternator kVA, pole pairs, belt ratio.
- Safety-valve pressure, boiler firing capacity, bore and stroke (HP/LP), flywheel inertia.

**Things to try**
- Close the breaker before the set is up to speed. It refuses, because voltage and frequency must be in range.
- Start the motor and watch the frequency and voltage dip.
- Load the set until the frequency falls below 47.5 Hz and the under-frequency relay trips.
- Open the breaker with the governor off and watch the engine overspeed and trip the stop valve.
- Cut the condenser water and watch the vacuum go and the power fall.
- Trim the governor to bring the frequency back to 50 Hz under load (it has droop).

## How it works

### Physics (`src/physics`)
- **SteamTables:** IAPWS-IF97 Region 4 saturation line plus saturated-property tables.
- **Firebox:** the furnace burns coal with an ignition lag, limited by air through the damper; unburnt "green" coal gives black smoke. It covers furnace radiation and flue convection (ε-NTU), with an optional **superheater** in the downtake.
- **Boiler:** Åström–Bell lumped two-phase drum model. It solves pressure and water volume each step, includes swell/shrink and a pop safety valve, and takes feed temperature into account.
- **Cylinder:** double-acting control volumes and a D slide valve on an eccentric (lap, lead, cut-off). It includes **cylinder-wall condensation and re-evaporation**, the loss that superheating and compounding reduce.
- **Engine:** steam chest, compound **receiver**, exhaust to atmosphere or **condenser**. The condenser condenses UA·(T_sat − T_cw)/h_fg plus air partial pressure and returns the hotwell as feed. Exhaust steam drives the **feedwater heater**.
- **Mechanics:** a flywheel plus the alternator rotor through the belt (inertia × ratio²), and a **Watt governor** (Maxwell 1868) with speed trim and droop.
- **Alternator:** synchronous machine phasor model, E behind jXs into the load impedance, with f = p·n/60. It includes an AVR (PI) with field lag and ceiling, losses (copper, iron, windage), and shaft torque = (P + losses)/ω.
- **ElectricalSystem:** constant-impedance loads and motor inrush. Protection covers under- and over-frequency, over-current and under-voltage with delays, plus synchronising checks before closing, and a kWh meter. Engine overspeed closes the stop valve.
- **Bench:** steady-state runs with an automatic fireman and feed. Coal is computed from the steam actually used and the furnace model at equilibrium.

### Sound (`src/audio`)
- **Exhaust:** Lighthill jet noise (p ∝ sqrt(ṁU⁷), Strouhal spectrum) plus the volume-velocity derivative, through a waveguide exhaust pipe. With a condenser it becomes a muffled thump plus the air pump.
- **Alternator:** 2f magnetostriction hum with harmonics, scaled by current, plus fan noise.
- **Other sources:** whistle (quarter-wave bells), drain cocks, safety valve, rod knock and valve clatter, fire, and a listener model (distance, air absorption, ground reflection, reverb, limiter).

### Threads
The simulation runs inside the audio callback (sample-accurate beats). Controls travel through a lock-free triple buffer, and snapshots, telemetry and the audio scope travel back through lock-free buffers.

## Layout

```
src/core     constants, controls (ControlChannel), lock-free buffers
src/physics  steam tables, orifice, firebox(+superheater), boiler, cylinder, mechanics(+governor),
             alternator, electrical system, condenser, engine assembly, presets, bench
src/audio    DSP blocks, sound model, simulator, demo scenario, audio device
src/app      GLFW/ImGui app, panels, widgets (dials, reed frequency meter, gauge glass, p-V), power-house view
tests        doctest: IF97, boiler conservation, valve timing, governor/frequency, breaker & protection,
             motor inrush, AVR & power balance, condenser vacuum, upgrade comparisons
```

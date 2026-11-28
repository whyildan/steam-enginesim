<div align="center">

# Steam Power Plant Simulator

**A coal-fired steam power house you can run yourself: fire the boiler, raise steam, run the engine (or turbine) up to speed, close the breaker and keep the lights on at 50 Hz.**

From a hand-fired Lancashire boiler and a 77 rpm mill engine to a supercritical once-through boiler and a 3000 rpm steam turbine.

Every number, needle, puff of steam and sound comes from a real-time physics model. There are no canned animations and no recorded samples.

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)
![CMake](https://img.shields.io/badge/build-CMake-064F8C.svg)
![Platform](https://img.shields.io/badge/platform-Windows%20x64-lightgrey.svg)
![Tests](https://img.shields.io/badge/tests-38%20passing-brightgreen.svg)

[**Download for Windows**](https://github.com/whyildan/steam-enginesim/releases/latest) · [How it works](#how-it-works) · [References](docs/REFERENCES.md)

![Overview](docs/images/overview.png)

</div>

---

## Features

**Real thermodynamics**
- IAPWS-IF97 steam properties.
- Åström–Bell two-phase boiler with water level, swell/shrink and a safety valve.
- Furnace combustion limited by draught.

**A real engine**
- Slide valves with lap, lead and cut-off.
- Live **indicator (p-V) diagrams**.
- Cylinder condensation.
- Single, twin or **tandem compound** layouts, plus a Watt fly-ball governor.
- Slow belt-driven mill engines (~77 rpm) or **high-speed sets at 500 rpm** direct-coupled to a 12-pole alternator, with a piston-speed and bearing-temperature limit that depends on the lubrication.

**Five boiler families**
- Lancashire, locomotive-type, Scotch marine (3-pass), water-tube (Babcock & Wilcox) and once-through (Benson).
- Each has its own water store, heating surface, gas passes, draught (chimney, locomotive blast pipe or fans) and pressure limit.
- Calibrated to the literature efficiency of each type, with combustion falling off when the grate is forced (Fry's law) and an economizer upgrade.

**Steam turbines**
- Condensing turbo-alternator at 3000 rpm: governor valve plus Stodola ellipse-law blading, IAPWS-IF97 expansion, Baumann wetness loss and a TGOV1-type governor.
- A live **Mollier (h-s) chart** shows the throttling and the expansion line.
- From an early Parsons machine on Lancashire boilers to a **supercritical** 250 bar / 540 °C once-through plant.

**A real power station**
- Belt-driven 3-phase **alternator** with an AVR.
- Frequency that follows engine speed.
- Breaker with synchronising check.
- Lamps, heater and a motor with starting inrush.
- Under/over-frequency, over-current, under-voltage and overspeed protection.

**Upgrades you can feel**
- Superheater, surface condenser (vacuum!) and feedwater heater.
- Each one changes the coal and steam burnt per kWh.

**Procedural sound**
- Exhaust beats from the simulated blast flow (Lighthill jet noise + waveguide pipe).
- Steam whistle, drain cocks and safety-valve roar.
- Rod knock.
- Alternator hum that sags with frequency under load, motor-start growl and breaker clunk.

**Engineering-drawing view**
- An animated sectional elevation in the style of an early-1900s drawing: hatched sections, numbered callouts, a live key and cylinder detail views.

<p align="center">
  <img src="docs/images/powerhouse-best.png" width="100%" alt="Sectional elevation of the power house: compound engine, condenser, superheater, alternator">
</p>

| Switchboard & gauges | Overload: the frequency collapses |
|:---:|:---:|
| <img src="docs/images/switchboard.png" width="300"> | <img src="docs/images/overload.png" width="520"> |

<p align="center">
  <img src="docs/images/powerhouse-improved.png" width="100%" alt="Improved plant: twin cylinders, superheater, feed heater, exhausting to atmosphere">
</p>

<p align="center">
  <img src="docs/images/powerhouse-highspeed.png" width="100%" alt="High-speed set: enclosed compound at 500 rpm with the alternator on the crankshaft">
</p>

| Locomotive-type boiler (blast-pipe draught) | Scotch marine boiler (3 passes, wet back) |
|:---:|:---:|
| <img src="docs/images/boiler-locomotive.png" width="460"> | <img src="docs/images/boiler-scotch.png" width="460"> |
| **Water-tube boiler (drum, inclined tubes, economizer)** | **Supercritical once-through boiler + turbine** |
| <img src="docs/images/boiler-watertube.png" width="460"> | <img src="docs/images/supercritical.png" width="460"> |

<p align="center">
  <img src="docs/images/turbine.png" width="100%" alt="Turbo-alternator with the Mollier chart">
</p>

## Quick start

### Download

1. Get the latest `steamsim-*-windows-x64.zip` from [Releases](https://github.com/whyildan/steam-enginesim/releases/latest).
2. Unzip it and run `steamsim.exe`.

No installer is needed and no runtime is required.

```powershell
steamsim.exe --preset best --demo     # scripted tour: start-up, load, motor start, overload trip, recovery
```

### Build from source

You need CMake ≥ 3.24 and a C++20 compiler (tested with Visual Studio 2026 Build Tools). Dependencies are fetched automatically.

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release
```

### Command line

| Command | What it does |
|---|---|
| `steamsim` | GUI. Presets via `--preset`: `basic`, `improved`, `best`, `highspeed`, `turbine`, `turbinewt`, `supercritical` |
| `steamsim --boiler loco` | Swap the boiler of the preset: `lancashire`, `loco`, `scotch`, `watertube`, `oncethrough` |
| `steamsim --demo` | GUI with the scripted demo (touch any control to take over) |
| `steamsim --bench` | Compare plant configurations: max kWe, steam & coal per kWh, efficiency |
| `steamsim --render out.wav --csv out.csv` | Headless run of the demo to a WAV file and telemetry CSV |
| `steamsim --play` | Play the demo live with no window |

## How much electricity?

The numbers below come from `steamsim --bench`.
- Every plant fires the same amount of coal (360 kg/h), except the supercritical plant, which fires 1.1 t/h.
- "Max continuous" is the highest load the plant holds at f ≥ 48.5 Hz with no trip.
- The economics columns are measured at 60 % of that load.

| Configuration | max continuous kWe | limited by | steam kg/kWh | coal kg/kWh | overall eff. | steam C | bar g | condenser bar abs |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| Basic (single, non-condensing) | 153 | boiler | 19.3 | 2.74 | 4.5 % | 176 | 8 | 1.01 |
| Basic + feedwater heater | 153 | engine/governor droop | 19.3 | 2.52 | 4.9 % | 176 | 8 | 1.01 |
| Basic + superheater | 157 | engine (under-frequency trip) | 16.9 | 2.51 | 5.0 % | 235 | 8 | 1.01 |
| Basic + condenser | 179 | engine (under-frequency trip) | 16.1 | 2.24 | 5.5 % | 176 | 8 | 0.14 |
| Improved (twin + SH + feed heater) | 179 | engine/governor droop | 17.9 | 2.37 | 5.2 % | 228 | 8 | 1.01 |
| Compound only | 136 | engine (under-frequency trip) | 17.1 | 2.52 | 4.9 % | 176 | 8 | 1.01 |
| Best (compound+SH+cond+FWH) | 179 | engine (under-frequency trip) | 9.9 | 1.55 | 8.0 % | 244 | 8 | 0.13 |
| High-speed (500 rpm compound + FWH) | 149 | engine (under-frequency trip) | 16.5 | 2.23 | 5.6 % | 176 | 8 | 1.01 |
| Basic engine, locomotive-type boiler | 153 | engine (under-frequency trip) | 19.3 | 2.44 | 5.1 % | 176 | 8 | 1.01 |
| Basic engine, Scotch marine boiler | 149 | engine/governor droop | 19.9 | 2.21 | 5.6 % | 176 | 8 | 1.01 |
| Basic engine, water-tube boiler | 149 | engine (under-frequency trip) | 20.0 | 1.98 | 6.3 % | 175 | 8 | 1.01 |
| Turbine: Lancashire + early Parsons | 224 | engine (under-frequency trip) | 10.6 | 1.62 | 7.7 % | 251 | 10 | 0.12 |
| Turbine: water-tube 40 bar, 1920s | 245 | engine (under-frequency trip) | 7.4 | 0.74 | 16.7 % | 317 | 39 | 0.12 |
| Supercritical once-through + turbine | 1834 | engine (under-frequency trip) | 4.1 | 0.48 | 26.1 % | 537 | 248 | 0.12 |

These match period practice:
- Simple non-condensing engines used 15–20 kg of steam per kWh.
- Good compound condensing sets with superheat used 7–10 kg/kWh.
- Early turbines used about 10 kg/kWh, and 1920s turbines 6–8 kg/kWh.
- A supercritical unit uses about 3 kg/kWh. The supercritical plant here has no reheat and no regenerative feed heating, so it stays near 26 % instead of the 40 %+ of a real station.

## Boilers

| Boiler | Literature efficiency | Model at 75 % firing | Draught | Pressure limit |
|---|---:|---:|---|---:|
| Lancashire | 65–75 % (~80 % with economizer) | 66 % (73 % with economizer) | chimney | 16 bar |
| Locomotive-type | 70–80 % | 71 % (falls to 69 % flat out: Fry) | blast pipe / blower | 20 bar |
| Scotch marine (3-pass) | 80–88 % | 82 % | forced draught | 25 bar |
| Water-tube (B&W) | 85–92 % | 91 % (economizer standard) | forced + induced | 150 bar |
| Once-through (Benson) | 90–94 % | 93 % | forced + induced | 250 bar (supercritical) |

- Piston engines are limited to about 60 bar; higher pressures need the turbine.
- The water store matters:
  - A Lancashire boiler holds about 25 t of water and rides through load swings.
  - A locomotive-type boiler is quick to steam, but its water level drops fast.
  - A once-through boiler has no drum at all. The feed pump holds the pressure, the firing holds the steam temperature, and losing the feed overheats the tubes within seconds.

## Turbines vs piston engines

- The governor valve throttles the steam, then the blading expands it, passing flow according to Stodola's ellipse law.
- The work is the isentropic enthalpy drop from IAPWS-IF97 times the blading efficiency. The efficiency peaks at design speed and falls with wet exhaust (Baumann rule).
- A turbine needs a good vacuum. Without a condenser its enthalpy drop is small, which is why Parsons added one in 1891.
- It runs at 3000 rpm with a 2-pole alternator on its shaft, so the rotor has very little inertia. The governor must be fast, and it trips at 110 % overspeed.

## Playing the sandbox

**Keys**

| Keys | Action |
|---|---|
| K / O / T | Close / open the breaker, reset trips |
| - / = | Demand kW |
| L / H / M | Lamps / heater / motor |
| Up / Down | Stop valve |
| Left / Right | Cut-off |
| [ / ] | Governor speed trim |
| G | Governor on/off |
| Q / E | Firing rate |
| R / F | Flue damper |
| I | Feed pump |
| Z / X | Feed valve |
| C | Drain cocks |
| Space | Whistle |

**Tweakable in *Plant setup***
- Engine layout.
- Superheater size, condenser (air leakage, UA) and feedwater heater effectiveness.
- Engine speed: belt drive, or direct-coupled with as many alternator poles as 50 Hz needs. Drip or forced lubrication.
- Safety-valve pressure, furnace capacity, bore and stroke, flywheel.
- Alternator kVA, or let it be sized to the plant.

Everything you do not set yourself is re-sized with the design:
- Valve ports, stop valve, exhaust pipe and connecting rod follow the bore, stroke and speed.
- More firing capacity means more boilers in battery, with a bigger feed pump.
- The flywheel keeps the same stored energy per kW.
- The governor is geared for whatever speed gives 50 Hz.

The *Resulting design* box shows the result before you apply it, and *Limiting factor* (Energy tab) tells you live what is holding the plant back.

### Why can't my 2 m-stroke engine run at 500 rpm?

What limits an engine's speed is its **mean piston speed**, 2 × stroke × rpm.
- Mill engines ran at about 2–4.5 m/s.
- A 2 m stroke at 500 rpm would be 33 m/s, which no steam engine ever reached.
- Fast engines did exist, but only with short strokes. In the 1880s–1890s, Willans' central-valve engines and the Belliss & Morcom engines with **forced lubrication** ran at 350–600 rpm, coupled straight to the dynamo. Before about 1890, few engines ran faster than about 120 rpm, because the bearings knocked and ran hot.
- The simulator models this: above the limit for the lubrication fitted, the bearings heat up and a hot bearing stops the engine.
- To get 500 rpm, load the *High-speed* preset, or use a stroke of about 0.25 m with forced lubrication.
- Sources are in [docs/REFERENCES.md](docs/REFERENCES.md#engine-speed-lubrication-and-sizing).

**Things to try**
- Close the breaker too early. The synchronising check refuses.
- Start the motor and watch volts and hertz dip.
- Pile on load until the under-frequency relay trips.
- Throw off load with the governor disabled and watch the stop valve trip on overspeed.
- Choke the condenser water and watch the vacuum go.
- Trim the governor to bring the frequency back to 50.00 Hz.

## How it works

```
coal → furnace ─┬─ radiation + flues → boiler (drum: M, U → p, level | once-through: walls → outlet) ← economizer ← feed pump
                └─ superheater ─→ stop valve × Watt governor → valve chest → cylinders (HP → receiver → LP)
                                                                                 │
               flywheel ← crank ← piston ←───────────────────────────────────────┘     exhaust → air / condenser
                  └── belt → alternator (E = s·If, jXs, AVR) → breaker + relays → lamps / heater / motor
   (or: stop valve → governor valve → turbine blading (Stodola, IF97) → condenser;  rotor → alternator at 3000 rpm)
```

**Physics**
- Runs inside the audio callback at 96 kHz, so the exhaust beats are sample-accurate.
- The boiler, furnace and electrical side update at 1 kHz.
- The UI reads lock-free snapshots and telemetry.

**Sound**
- Every source is driven by simulated flows and forces.
- Jet noise scales as p ∝ sqrt(ṁU⁷) with a Strouhal-tracked spectrum.
- The exhaust pipe is a digital waveguide; the whistle uses quarter-wave bells; the machinery uses modal resonators.
- The listener model includes distance, air absorption, ground reflection and reverb.

**Sources**
- Every model is tied to its source in [docs/REFERENCES.md](docs/REFERENCES.md).
- They include:
  - IAPWS-IF97, Åström & Bell (2000), Maxwell's *On Governors* (1868), Lighthill (1952), Kundur's *Power System Stability and Control*, and Baldan et al. (2015) on procedural engine sound.
  - Stodola (1927) and Cooke (1985) on turbine flow, the IEEE turbine-governor models (1973, 2013), Fry (1924) on locomotive boilers, Babcock & Wilcox's *Steam*, and Benson-boiler models (Timo et al. 2011; Kim & Choi 2017).

**Simplifications**
- Region 3 of IF97 (near the critical point) is bridged linearly.
- The supercritical cycle has no reheat and no regenerative feed heating.
- The boilers are lumped (one pressure, one water store); a battery of boilers acts as one.

```
src/core     constants, controls, lock-free buffers
src/physics  IF97 + steam tables, furnace, drum and once-through boilers, cylinder, turbine, mechanics,
             alternator, switchboard, condenser, bench
src/audio    DSP, sound model, simulator, demo scenario, audio device
src/app      GLFW + Dear ImGui app, gauges, engineering-drawing view
tests        doctest unit tests
```

## Roadmap

- Campaign mode: grow a town's demand, buy upgrades, manage coal and water.
- Time acceleration and smaller boilers (vertical / locomotive-type) where water management matters.
- Reheat and regenerative (bleed-steam) feed heating for the turbine plants.
- Parallel operation of several sets and synchronising to a grid.

## License

[MIT](LICENSE) © 2026 Whyildan Wahyu Pratama.

Third-party components keep their own licenses, which are all permissive and compatible with MIT:
- [GLFW](https://www.glfw.org/) (zlib/libpng)
- [Dear ImGui](https://github.com/ocornut/imgui) (MIT)
- [miniaudio](https://miniaud.io/) (public domain / MIT-0)
- [doctest](https://github.com/doctest/doctest) (MIT)

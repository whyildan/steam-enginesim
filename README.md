<div align="center">

# Steam Power Plant Simulator

**A coal-fired steam power house you can run yourself: fire the boiler, raise steam, run the engine up to speed, close the breaker and keep the lights on at 50 Hz.**

Every number, needle, puff of steam and sound comes from a real-time physics model. There are no canned animations and no recorded samples.

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)
![CMake](https://img.shields.io/badge/build-CMake-064F8C.svg)
![Platform](https://img.shields.io/badge/platform-Windows%20x64-lightgrey.svg)
![Tests](https://img.shields.io/badge/tests-24%20passing-brightgreen.svg)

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
| `steamsim` | GUI (preset `basic`, `improved`, `best` or `highspeed` via `--preset`) |
| `steamsim --demo` | GUI with the scripted demo (touch any control to take over) |
| `steamsim --bench` | Compare plant configurations: max kWe, steam & coal per kWh, efficiency |
| `steamsim --render out.wav --csv out.csv` | Headless run of the demo to a WAV file and telemetry CSV |
| `steamsim --play` | Play the demo live with no window |

## How much electricity?

Every configuration below uses the same Lancashire boiler (max 360 kg coal/h, 8.5 bar) and a 250 kVA alternator. The numbers come from `steamsim --bench`.

| Configuration | Max continuous kWe | Steam kg/kWh | Coal kg/kWh | Overall efficiency |
|---|---:|---:|---:|---:|
| Basic (single cylinder, non-condensing) | 144 | 19.4 | 2.86 | 4.3 % |
| + feedwater heater | 153 | 19.4 | 2.63 | 4.7 % |
| + superheater | 157 | 16.1 | 2.52 | 4.9 % |
| + condenser | 170 | 16.7 | 2.45 | 5.1 % |
| Improved (twin + superheater + feed heater) | 179 | 17.8 | 2.54 | 4.9 % |
| **Best** (compound + superheater + condenser + feed heater) | 179 | **9.6** | **1.56** | **7.9 %** |
| High-speed (500 rpm enclosed compound + feed heater, direct-coupled) | 149 | 16.4 | 2.27 | 5.5 % |

These match period practice: simple non-condensing engines used 15–20 kg of steam per kWh, and good compound condensing sets with superheat used 7–10.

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
coal → furnace ─┬─ radiation + flues → boiler (M, U → p, level) ── feed pump ← feed heater ← (hotwell)
                └─ superheater ─→ stop valve × Watt governor → valve chest → cylinders (HP → receiver → LP)
                                                                                 │
               flywheel ← crank ← piston ←───────────────────────────────────────┘     exhaust → air / condenser
                  └── belt → alternator (E = s·If, jXs, AVR) → breaker + relays → lamps / heater / motor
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
- They include IAPWS-IF97, Åström & Bell (2000), Maxwell's *On Governors* (1868), Lighthill (1952), Kundur's *Power System Stability and Control*, and Baldan et al. (2015) on procedural engine sound.

```
src/core     constants, controls, lock-free buffers
src/physics  steam tables, furnace, boiler, cylinder, mechanics, alternator, switchboard, condenser, bench
src/audio    DSP, sound model, simulator, demo scenario, audio device
src/app      GLFW + Dear ImGui app, gauges, engineering-drawing view
tests        doctest unit tests
```

## Roadmap

- Campaign mode: grow a town's demand, buy upgrades, manage coal and water.
- Time acceleration and smaller boilers (vertical / locomotive-type) where water management matters.
- Steam turbines (Parsons) as the next step beyond the high-speed engine.
- Parallel operation of several sets and synchronising to a grid.

## License

[MIT](LICENSE) © 2026 Whyildan Wahyu Pratama.

Third-party components keep their own licenses, which are all permissive and compatible with MIT:
- [GLFW](https://www.glfw.org/) (zlib/libpng)
- [Dear ImGui](https://github.com/ocornut/imgui) (MIT)
- [miniaudio](https://miniaud.io/) (public domain / MIT-0)
- [doctest](https://github.com/doctest/doctest) (MIT)

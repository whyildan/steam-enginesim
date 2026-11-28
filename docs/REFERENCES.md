# References

This list maps the papers and classical sources behind the simulator to the code that uses them.

## Thermodynamics and boiler

| Source | Used for | Code |
|---|---|---|
| IAPWS, *Revised Release on the IAPWS Industrial Formulation 1997 for the Thermodynamic Properties of Water and Steam* (IAPWS-IF97), Region 4 | Exact saturation line `p_sat(T)` and `T_sat(p)`. The unit tests check it against the IF97 verification values. | `src/physics/SteamTables.cpp` |
| Standard saturated-steam tables (derived from IF97), 10 kPa – 3 MPa | `v_f, v_g, u_f, u_g, h_f, h_g`, interpolated in ln p | `src/physics/SteamTables.cpp` |
| K. J. Åström, R. D. Bell, "Drum-boiler dynamics", *Automatica* 36 (2000) 363–378 | Lumped two-phase boiler built from global mass and energy balances. States are total mass and energy, and pressure plus water volume come from the algebraic constraints. Includes metal heat capacity and the shrink/swell idea. | `src/physics/Boiler.cpp` |
| "Novel Modelling and Control Strategies for a Steam Boiler under Fast Load Dynamics", arXiv:2007.15433 — https://arxiv.org/abs/2007.15433 | Supporting reference for a physics-based natural-circulation boiler model (mass/energy/momentum balances, pressure dynamics) | `src/physics/Boiler.cpp` |
| R. Napier, empirical flow rule for saturated steam (m ≈ A·p/70, lb/s, in², psia) | Validates choked safety-valve and orifice flow (unit test) | `tests/test_steam.cpp` |
| de Saint-Venant & Wantzel isentropic nozzle flow; Zeuner exponent n ≈ 1.135 for saturated steam | Orifice flow for the regulator, ports, blast nozzle, whistle and safety valve | `src/physics/Orifice.cpp` |

## Engine and mechanics

| Source | Used for | Code |
|---|---|---|
| Indicator-diagram theory: admission, cut-off, expansion, release, compression (e.g. Peabody, *Manual of the Steam-Engine Indicator*; Open Source Ecology, "Steam Engine Specifications/Indicator Diagrams") | Valve-diagram port areas (lap, lead, exhaust lap) and per-end control volumes | `src/physics/Cylinder.cpp` |
| Slider-crank kinematics | Piston position and dx/dθ for torque by virtual work | `src/physics/Cylinder.cpp` |
| J. C. Maxwell, "On Governors", *Proc. R. Soc.* 16 (1868) | Watt fly-ball governor dynamics with speed trim and droop | `src/physics/Mechanics.cpp` |
| Cylinder condensation and re-evaporation (initial condensation), and the benefit of superheating and compounding: W. Ripper, *Steam Engine Theory and Practice* (1889 onwards); D. K. Clark, *The Steam Engine* (1890) | Wall condensation / re-evaporation model in each cylinder end | `src/physics/Cylinder.cpp` |
| Compound expansion with an intermediate receiver | Tandem compound: HP exhausts into a receiver volume that feeds the LP | `src/physics/Engine.cpp` |
| Surface condenser practice: heat-rejection rate UA·ΔT, vacuum = steam + air partial pressure, air pump | Condenser model, hotwell feed temperature | `src/physics/Condenser.cpp` |
| Feedwater heating by exhaust steam (heater effectiveness) | Feed heater | `src/physics/Engine.cpp` |
| Willans line / steam rate per kWh as the figure of merit of steam engines | Bench outputs: steam kg/kWh and coal kg/kWh | `src/physics/Bench.cpp` |
| Heat-exchanger ε-NTU method (counter-flow) | Flue convection and superheater heat transfer | `src/physics/Firebox.cpp` |

## Alternator and electrical system

| Source | Used for | Code |
|---|---|---|
| P. Kundur, *Power System Stability and Control* (McGraw-Hill, 1994), ch. 3–5 (synchronous machine, excitation systems) | Phasor model: EMF ∝ speed × field, synchronous reactance, PI AVR with field lag and ceiling, losses | `src/physics/Alternator.cpp` |
| Synchronous speed: f = p·n/60 (p pole pairs) | Frequency follows engine speed through the belt ratio | `src/physics/Alternator.cpp` |
| Induction motor starting current (typically 5–7× rated, low power factor) | Motor inrush dip | `src/physics/ElectricalSystem.cpp` |
| Under-/over-frequency, over-current and under-voltage relays with definite time delay; synchronising check before closing | Switchboard protection | `src/physics/ElectricalSystem.cpp` |
| Transformer and machine magnetostriction hum at twice the line frequency | Alternator hum in the sound model | `src/audio/SoundModel.cpp` |

## Sound

| Source | Used for | Code |
|---|---|---|
| S. Baldan, H. Lachambre, S. Delle Monache, P. Boussard, "Physically informed car engine sound synthesis for virtual and augmented environments", IEEE SIVE (2015) — https://core.ac.uk/download/53578982.pdf | Procedural, physically informed engine sound instead of samples. The exhaust excitation drives a pipe resonator. | `src/audio/SoundModel.cpp` |
| Doerfler & Wyse, differentiable pulse-train + Karplus-Strong resonator engine sound model, arXiv:2603.09391 (2026) — https://arxiv.org/abs/2603.09391 | Exhaust pulses through recursive (waveguide/Karplus-Strong) resonators. Here the pulses come from the simulated blast-pipe flow. | `src/audio/SoundModel.cpp`, `src/audio/Dsp.h` (`PipeWaveguide`) |
| M. J. Lighthill, "On sound generated aerodynamically I. General theory", *Proc. R. Soc. A* 211 (1952) | Jet noise: acoustic power ∝ ρU⁸D²/c⁵, so p_rms ∝ sqrt(ṁ U⁷). The spectrum peaks at Strouhal ≈ 0.2. Used for the blast nozzle, port release jets, drain cocks and safety valve. | `src/physics/Engine.cpp`, `src/audio/SoundModel.cpp` |
| R. H. Henrywood, A. Agarwal, "The aeroacoustics of a steam kettle", *Physics of Fluids* 25, 107101 (2013), doi:10.1063/1.4821782 | Whistle regimes: breathy/Helmholtz at low flow, and a tonal jet-edge/hole-tone above a flow threshold | `SoundModel::whistle` |
| "Steam whistle", Wikipedia — https://en.wikipedia.org/wiki/Steam_whistle | Pitch set by bell length (quarter-wave) and rising with valve opening. Multi-chime chords. | `SoundModel::whistle` |
| "What makes a steam locomotive chuff sound?", *Trains* magazine — https://www.trains.com/?p=194527 | Exhaust beats: two per revolution per double-acting cylinder | `src/audio/SoundModel.cpp` |
| J. O. Smith III, *Physical Audio Signal Processing* (CCRMA, online book) | Digital waveguide pipe with lossy reflection filter, modal resonators | `src/audio/Dsp.h` |
| A. Farnell, *Designing Sound* (MIT Press, 2010) | General procedural-audio method (noise sources shaped by physically motivated filters) | `src/audio/SoundModel.cpp` |
| M. R. Schroeder; J. Dattorro / "Freeverb" topology | Small stereo reverb for the listener environment | `src/audio/Dsp.h` |

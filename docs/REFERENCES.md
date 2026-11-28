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

## Engine speed, lubrication and sizing

| Source | Used for | Code |
|---|---|---|
| P. W. Willans, "Economy Trials of a Non-Condensing Steam-Engine: Simple, Compound and Triple", *Minutes of Proceedings of the ICE* 81 (1885); Watt medal 1888 — https://gracesguide.co.uk/P._W._Willans | Central-valve high-speed engines tested at ~400 rpm; Willans sets ran at 350–500 rpm driving dynamos | `Presets::highSpeed` |
| Belliss & Morcom forced (pressure) lubrication, A. C. Pain, c. 1890–1892 — https://en.wikipedia.org/wiki/Belliss_and_Morcom ; Science Museum object co8625812 — https://collection.sciencemuseumgroup.org.uk/objects/co8625812/high-speed-engine-with-forced-lubrication | Oil pump feeding every bearing cured the knock of reversing loads in double-acting engines and allowed 400–600 rpm, coupled directly to the dynamo | `Lubrication::Forced`, `EngineConfig::rpmLimit` |
| Belliss & Morcom engine, John Bland's timberyard, Museum Wales — https://museum.wales/collections/online/object/069875ed-1c14-3765-85d8-8c280fcfca8a | Twin engine at 100 psi and 428 rpm; before ~1890 few engines exceeded 120 rpm (vibration, lubrication) | `EngineConfig::rpmLimit` (drip/sight-feed 160 rpm) |
| "High-speed steam engine", Wikipedia — https://en.wikipedia.org/wiki/High-speed_steam_engine | Enclosed, short-stroke engines direct-coupled to generators | `Presets::highSpeed`, `setEngineRpm` |
| Mean piston speed 2·L·N; period practice ~200–900 ft/min (1–4.5 m/s) for stationary and mill engines — https://en.wikipedia.org/wiki/Mean_piston_speed ; *Scientific American*, "Piston Speed and Steam Engine Economy" | Piston-speed limit (4.5 m/s drip, 6 m/s forced) and bearing heating above it | `EngineConfig::pistonSpeedLimit`, `Engine::slowStep` |
| Design rule: steam-port area ∝ piston area × piston speed (port velocity ~30–40 m/s) | Valve ports, stop valve and exhaust pipe re-sized with bore, stroke and speed | `scaleHardware` |
| Equal inertia constant H = ½Jω²/S for machines of one type | Flywheel and alternator rotor re-sized with speed and rating | `scaleHardware` |

## Boiler types, draught and economizer

| Source | Used for | Code |
|---|---|---|
| *1911 Encyclopædia Britannica*, "Boiler" — https://en.wikisource.org/wiki/1911_Encyclop%C3%A6dia_Britannica/Boiler | Lancashire boilers: two internal flues, 60 psi (old) to 100–120 psi (compound-engine plants) | `applyBoilerType` (Lancashire) |
| Babcock & Wilcox Co., *Steam, Its Generation and Use* (Project Gutenberg #22657) — https://gutenberg.org/cache/epub/22657/pg22657-images.html | Water-tube boiler: drum over an inclined tube bank (10–15°), natural circulation, baffled gas passes; boiler efficiency definition; 1889 comparative test (B&W 70.5 %) | `applyBoilerType` (WaterTube), `drawBoilerWaterTube` |
| Spirax Sarco, "Shell boilers" — https://spiraxsarco.com/learn-about-steam/the-boiler-house/shell-boilers ; Hurst Boiler, Scotch marine boilers (≥ 81 %, ~5 ft² per boiler hp) — https://www.hurstboiler.com/boilers/scotch_marine | Scotch marine 3-pass wet-back: furnace, wet-back reversal chamber, return tubes | `applyBoilerType` (ScotchMarine), `drawBoilerScotch` |
| L. H. Fry, *A Study of the Locomotive Boiler* (1924), E = k1 − k2·M/G; grate limit (Wardale) — https://advanced-steam.org/5at/technical-terms/steam-loco-definitions/grate-limit-and-boiler-efficiency/ | Combustion efficiency falling linearly with the firing rate per grate | `FireboxConfig::fryK`, `Firebox::step` |
| "Blastpipe" / "Steam locomotive exhaust system" — https://en.wikipedia.org/wiki/Blastpipe | Self-regulating draught: the exhaust jet draws air through the fire in proportion to the steam used; blower when standing | `Draught::Blast` |
| Green's economiser on Lancashire boilers: 8–20 % coal saving (*Journal & Proceedings of the Engineering Association of NSW*) — https://openjournals.library.sydney.edu.au/EANSW/article/view/3390/3974 ; US DOE steam tip: ~1 % efficiency per 40 °F lower stack temperature | Economizer upgrade (counter-flow ε-NTU on the feedwater) | `EconomizerConfig`, `Firebox::step` |
| User-supplied ranking (thermal efficiency: Lancashire 65–75 %, locomotive 70–80 %, Scotch 80–88 %, water-tube 85–92 %, once-through 90–94 %) | Calibration targets at 75 % firing | `boilerEfficiencyRange`, `tests/test_boilers.cpp` |

## Once-through boiler and steam properties

| Source | Used for | Code |
|---|---|---|
| W. Wagner et al., "The IAPWS Industrial Formulation 1997 for the Thermodynamic Properties of Water and Steam", *J. Eng. Gas Turbines Power* 122 (2000) 150; IAPWS R7-97(2012) | Regions 1 and 2 (Gibbs equations, verification tables), B23 boundary; saturation tables up to 16.5 MPa | `src/physics/IF97.*`, `SteamTables` |
| Timo, Koykka & Majanne, "A generalized dynamic water side model for a once-through Benson boiler", IFAC World Congress 2011 | Lumped water-side model of a Benson boiler at sub- and supercritical pressure | `OnceThroughBoiler` |
| Kim & Choi, "Dynamic simulation of the water-steam flow in a supercritical once-through boiler", *J. Mech. Sci. Technol.* 31 (2017), doi:10.1007/s12206-017-0945-z; Go & Moon (2014) lumped water-wall model | Water-wall metal store, single-pass heating, fuel/water-ratio control | `OnceThroughBoiler` |
| Benson point / minimum once-through load (start-up separator, no drum above the minimum load) — once-through steam generator patents | 30 % minimum feed with start-up bypass to the condenser | `OnceThroughConfig::minFlowFrac` |

## Steam turbine

| Source | Used for | Code |
|---|---|---|
| A. Stodola, *Steam and Gas Turbines* (1927); D. H. Cooke, "On Prediction of Off-Design Multistage Turbine Pressures by Stodola's Ellipse", *J. Eng. Gas Turbines Power* 107(3):596 (1985), doi:10.1115/1.3239778; "Stodola's cone law" — https://en.wikipedia.org/wiki/Stodola%27s_cone_law | Blading flow m = m_d·sqrt((p1² − p2²)/(p1d² − p2d²))·sqrt(T1d/T1), solved against the governor valve | `Turbine::step` |
| Impulse blading efficiency η_B = 2ν(1 − ν)(1 − k cos β2), optimum ν = u/c ≈ 0.5 (NPTEL Turbomachines, Lecture 23 — https://archive.nptel.ac.in/content/storage2/courses/112104117/chapter_6/6_7.html); optimum velocity ratios by stage type (MIT 16.512, Lecture 27) | η = η_d(2r − r²), torque 2× design at standstill, falling linearly with speed | `Turbine::efficiency`, `Turbine::torque` |
| Baumann rule (1921): ~1 % efficiency per 1 % mean wetness; critique: *Proc. IMechE A* (2014), doi:10.1177/0957650914534838 | Wet-exhaust loss | `TurbineConfig::baumann` |
| IEEE Committee Report, "Dynamic Models for Steam and Hydro Turbines in Power System Studies", *IEEE Trans. PAS-92*(6):1904–1915 (1973); IEEE PES-TR1 (2013) "Dynamic Models for Turbine-Governors" (TGOV1, IEEEG1) | Proportional governor with droop, valve servo, steam-chest lag | `Turbine::step` |
| C. A. Parsons: 1884 turbo-generator (7.5 kW, ~18,000 rpm; Science Museum co8730004), first commercial three-phase turbo-alternator c.1900 (150 kW, 2520 rpm; co36792); ASME biography | 'turbine' preset (early Parsons, η ≈ 0.6) | `Presets::turbineEarly` |
| ASME Landmark #228 Philo 6 (1957, 31 MPa / 621 °C, first commercial supercritical unit); #226 Eddystone 1 (1960, 34.5 MPa / 650 °C) | 'supercritical' preset (250 bar / 540 °C, without reheat or regenerative feed heating) | `Presets::supercritical` |
| Turbomachinery tonal noise at the blade-passing frequency (blades × rotation rate) and its harmonics, over broadband flow noise (US 5,471,880; US 8,739,539) | Turbine sound | `SoundModel::turbine` |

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

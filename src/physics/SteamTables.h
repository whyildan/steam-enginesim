#pragma once
// Saturated water/steam properties.
//  * Saturation line p_sat(T) / T_sat(p): IAPWS-IF97 Region 4 (exact equations).
//  * Specific volumes, internal energies and enthalpies of saturated liquid and
//    vapour: tabulated reference values (IAPWS-IF97 derived steam tables,
//    10 kPa .. 3 MPa), interpolated linearly in ln(p); above 3 MPa (up to the
//    Region 1/2 limit, 16.5 MPa) a dense table built from IAPWS-IF97 Regions 1/2.
//  * Saturation entropies from IF97 Regions 1/2 (dense table, whole range).

namespace steam {

struct SatProps {
    double p;    // Pa
    double T;    // K
    double vf;   // m^3/kg  saturated liquid
    double vg;   // m^3/kg  saturated vapour
    double uf;   // J/kg
    double ug;   // J/kg
    double hf;   // J/kg
    double hg;   // J/kg
    double sf = 0; // J/(kg K)
    double sg = 0; // J/(kg K)
    double rhoF() const { return 1.0 / vf; }
    double rhoG() const { return 1.0 / vg; }
    double hfg() const { return hg - hf; }
};

namespace SteamTables {
    constexpr double kPmin = 10e3;   // Pa, table range
    constexpr double kPmax = 16.5e6; // Pa (IF97 Region 1/2 limit on the saturation line)

    double pSat(double T_K);          // IF97 Region 4, valid 273.15 .. 647.096 K
    double tSat(double p_Pa);         // IF97 Region 4, valid 611.213 Pa .. 22.064 MPa
    SatProps sat(double p_Pa);        // clamped to [kPmin, kPmax]
}

} // namespace steam

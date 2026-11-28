#pragma once
// Belt-driven 3-phase synchronous alternator feeding an isolated load.
//
// Classical steady-state phasor model (per unit, per phase), cf. P. Kundur,
// "Power System Stability and Control", ch. 3/5:
//     E = s * I_f                      (open-circuit EMF, s = speed in pu)
//     I = E / (R_a + j s X_s + Z_load) (Z_load from load admittance G - jB/s)
//     V = I * Z_load,  S = V I*
// The frequency follows the shaft: f = p * n_gen / 60 (p = pole pairs).
// An AVR (PI on terminal voltage, first-order field lag, ceiling) sets I_f.
// Losses: copper |I|^2 R_a, iron ~ s V^2, windage/friction ~ s^3.
// Shaft torque = (P + losses) * S_base / w_gen, reflected to the crank
// through the belt ratio.

#include <complex>

namespace steam {

struct AlternatorConfig {
    double ratedKVA     = 250.0;   // kVA
    double ratedVoltage = 400.0;   // V line-to-line
    int    polePairs    = 2;       // 2 pole pairs -> 1500 rpm at 50 Hz
    double ratedFreq    = 50.0;    // Hz
    double beltRatio    = 19.4;    // generator rpm / engine rpm (governor mid-band 77.3 rpm -> 1500 rpm)
    double xsPu         = 1.0;     // synchronous reactance
    double raPu         = 0.02;    // armature resistance
    double ironLossPu   = 0.012;
    double windagePu    = 0.008;
    double rotorInertia = 8.0;     // kg m^2 (at the generator shaft)
    double fieldMaxPu   = 2.4;     // AVR ceiling
    double fieldTau     = 0.35;    // s, field winding time constant
    double avrKp        = 2.0;
    double avrKi        = 5.0;
};

class Alternator {
public:
    explicit Alternator(const AlternatorConfig& cfg = {});
    void reset();
    // omegaEngine: crank speed [rad/s]; vSetPu: AVR setpoint; connected: main breaker;
    // gPu/bPu: load admittance at rated V and f (b > 0 = inductive / lagging).
    void step(double dt, double omegaEngine, double vSetPu, bool connected, double gPu, double bPu);

    double ratedGenOmega() const;             // rad/s at the generator shaft for rated frequency
    double ratedEngineOmega() const;          // rad/s at the crank for rated frequency
    double frequency() const { return freq_; }
    double speedPu() const { return s_; }
    double voltagePu() const { return std::abs(V_); }
    double voltageLine() const { return std::abs(V_) * cfg_.ratedVoltage; }
    double currentPu() const { return std::abs(I_); }
    double currentA() const;
    double powerW() const { return P_; }        // electrical output
    double reactiveVar() const { return Q_; }
    double powerFactor() const;
    double lossesW() const { return loss_; }
    double inputPowerW() const { return P_ + loss_; }
    double engineTorque() const { return torque_; } // N m at the crank (load on the engine)
    double fieldPu() const { return If_; }
    double emfPu() const { return std::abs(E_); }
    double reflectedInertia() const { return cfg_.rotorInertia * cfg_.beltRatio * cfg_.beltRatio; }
    double generatorAngle() const { return genAngle_; }
    const AlternatorConfig& config() const { return cfg_; }

private:
    AlternatorConfig cfg_;
    std::complex<double> E_{0, 0}, I_{0, 0}, V_{0, 0};
    double If_ = 0.05, integ_ = 0.0;
    double s_ = 0, freq_ = 0, P_ = 0, Q_ = 0, loss_ = 0, torque_ = 0, genAngle_ = 0;
};

} // namespace steam

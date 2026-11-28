#pragma once
// Physically informed sound synthesis. Every source is driven by simulated
// flows / forces from EngineFrame - there are no recorded samples.
//
//  Exhaust "chuff":   monopole source d(m_dot)/dt of the blast-pipe flow plus
//                     jet turbulence noise (Lighthill: p_rms ~ U^4, spectral
//                     peak at Strouhal St = f D / U ~ 0.2), fed through a
//                     smokebox Helmholtz resonance and a chimney waveguide.
//                     (Baldan et al. 2015; Doerfler & Wyse 2026 pulse-train +
//                     resonator idea, here with the pulses from the simulation.)
//  Whistle:           quarter-wave bells f = c_steam / (4 L_eff), tone onset
//                     above a flow threshold (jet-edge/hole-tone regime,
//                     Henrywood & Agarwal 2013), breathy noise, pitch rising
//                     slightly with jet velocity.
//  Drain cocks, safety valve, blower, injector: jet noise of their own flows.
//  Mechanical:        modal resonators excited at crank-angle events (dead
//                     centres, valve reversal), flywheel windage, condenser air pump.
//  Alternator:        2f magnetostriction hum + harmonics scaled with load
//                     current (pitch follows frequency), fan noise, motor-start
//                     growl, breaker clunk.
//  Turbine:           blade-passing tones Z * rps (and 2nd harmonic) for three
//                     blade rows, level ~ steam flow and tip speed, over a
//                     broadband steam roar and the hiss of the throttled
//                     governor valve (turbomachinery tonal noise at integer
//                     multiples of the blade-passing frequency).
//  Fire:              combustion roar scaled with heat release.
//  Listener:          distance attenuation, air absorption, ground reflection,
//                     reverb, limiter.

#include "audio/Dsp.h"
#include "physics/EngineConfig.h"
#include "physics/EngineSnapshot.h"

#include <array>
#include <vector>

namespace steam {

struct SoundMix {
    float master = 0.8f;
    float exhaust = 1.0f;
    float whistle = 0.8f;
    float mechanical = 0.8f;
    float steamLeaks = 0.8f;  // drain cocks, safety valve, blower, injector
    float fire = 0.6f;
    float distance = 15.0f;   // m
    float reverb = 1.0f;
};

class SoundModel {
public:
    void init(const EngineConfig& cfg, float sampleRate);
    void setMix(const SoundMix& m) { mix_ = m; }
    // Process one output sample from the current engine frame.
    void process(const EngineFrame& f, float& outL, float& outR);

private:
    float chuff(const EngineFrame& f);
    float whistle(const EngineFrame& f);
    void leaks(const EngineFrame& f, float& l, float& r);
    float mechanical(const EngineFrame& f);
    float generator(const EngineFrame& f);
    float fire(const EngineFrame& f);
    float turbine(const EngineFrame& f);
    void updateListener();

    EngineConfig cfg_;
    SoundMix mix_;
    float fs_ = 48000.0f;
    float invFs_ = 1.0f / 48000.0f;
    int ctrlCounter_ = 0;

    dsp::Noise noise_{0x1234567u}, noise2_{0x7654321u}, noise3_{0x0badf00du};

    // exhaust
    float prevExhaust_ = 0.0f;
    dsp::OnePole monoLp_, monoHp_;
    dsp::Svf jetBand1_, jetBand2_, portBand_;
    dsp::OnePole portEnv_, portBypassLp_;
    dsp::Biquad helmholtz_;
    dsp::PipeWaveguide chimney_;
    dsp::OnePole chimneyHp_;
    dsp::OnePole jetEnv_;
    float chimneyDiam_ = 0.4f;
    float nozzleDiam_ = 0.127f;

    dsp::OnePole condLp_;

    // whistle
    struct Chime {
        float freq = 400, phase = 0, amp = 0, jitter = 0;
        dsp::Svf breath;
    };
    std::vector<Chime> chimes_;
    dsp::OnePole whistleEnv_, whistleOnset_;
    float whistleBaseFreq_ = 400.0f;
    dsp::Biquad whistleHiss_;

    // leaks
    dsp::Biquad drainBand_[kMaxCylinders], drainHp_[kMaxCylinders];
    dsp::Biquad safetyBand1_, safetyBand2_;
    dsp::OnePole safetyFlutter_;
    dsp::Biquad injectorBand_;
    float injectorPhase_ = 0.0f;
    dsp::OnePole injectorEnv_;

    // mechanical
    std::array<dsp::Mode, 4> rodModes_;
    std::array<dsp::Mode, 3> valveModes_;
    std::array<dsp::Mode, 4> breakerModes_;
    dsp::Mode airPumpMode_;
    float prevCylCrank_[kMaxCylinders] = {0, 0};
    float prevValve_[kMaxCylinders] = {0, 0};
    float prevValveVel_[kMaxCylinders] = {0, 0};
    float airPumpPrev_ = 0, airPumpExc_ = 0, breakerExc_ = 0;
    int prevBreakerEvents_ = 0;
    // alternator
    float genPhase_ = 0;
    dsp::OnePole genEnv_;
    dsp::Biquad fanBand_, motorBand_;
    dsp::OnePole flywheelLp_;
    float knockExc_ = 0, valveExc_ = 0, excDecay_ = 0.97f;

    // turbine
    float bladePhase_[3] = {0, 0, 0}, bladePhase2_[3] = {0, 0, 0};
    dsp::OnePole turbEnv_;
    dsp::Svf turbRoar_, valveHiss_;

    // fire
    dsp::Biquad fireLp_, fireBand_;
    dsp::OnePole fireFlicker_;

    // listener / master
    dsp::OnePole airAbsorb_[2];
    dsp::DelayLine groundRefl_;
    float groundDelay_ = 10.0f;
    float distGain_ = 1.0f;
    dsp::Reverb reverb_;
    float reverbWet_ = 0.1f;
    dsp::DcBlocker dc_[2];
    float limiterEnv_ = 0.0f;
};

} // namespace steam

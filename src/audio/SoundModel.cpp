#include "audio/SoundModel.h"

#include "core/Constants.h"

#include <algorithm>
#include <cmath>

namespace steam {

using namespace dsp;

namespace {
constexpr int kControlInterval = 32;   // samples between filter coefficient updates
constexpr float kTwoPiF = 6.28318530718f;
constexpr float kAirC = 343.0f;

float soundSpeedGas(float T) { return std::sqrt(1.4f * 287.0f * T); }
} // namespace

void SoundModel::init(const EngineConfig& cfg, float sampleRate) {
    cfg_ = cfg;
    fs_ = sampleRate;
    invFs_ = 1.0f / fs_;
    const AcousticConfig& ac = cfg.acoustic;
    mix_.distance = static_cast<float>(ac.listenerDistance);

    turbEnv_.setTime(0.3f, fs_);

    // --- exhaust path -----------------------------------------------------------
    monoLp_.setLowpass(900.0f, fs_);
    monoHp_.setLowpass(18.0f, fs_);
    jetEnv_.setTime(0.0015f, fs_);
    portEnv_.setTime(0.001f, fs_);
    portBypassLp_.setLowpass(7000.0f, fs_);
    portBand_.set(3000.0f, 0.6f, fs_);
    nozzleDiam_ = static_cast<float>(std::sqrt(4.0 * cfg.exhaustPipeArea / kPi));
    chimneyDiam_ = static_cast<float>(ac.chimneyDiameter);
    const float cGas = soundSpeedGas(static_cast<float>(ac.gasTemperature));
    const float neckArea = static_cast<float>(kPi * 0.25 * sq(ac.chimneyDiameter));
    const float lEff = static_cast<float>(ac.chimneyLength + 0.85 * ac.chimneyDiameter);
    float fH = cGas / kTwoPiF * std::sqrt(neckArea / (static_cast<float>(ac.smokeboxVolume) * lEff));
    fH = std::clamp(fH, 40.0f, 400.0f); // keep the cavity boom in the audible range
    helmholtz_.bandpass(fH, 1.8f, fs_);
    chimney_.init(lEff, cGas, fs_, 0.80f, 1400.0f);
    chimneyHp_.setLowpass(28.0f, fs_);
    jetBand1_.set(500.0f, 0.8f, fs_);
    jetBand2_.set(1500.0f, 0.9f, fs_);
    condLp_.setLowpass(160.0f, fs_);

    // --- whistle ------------------------------------------------------------------
    chimes_.clear();
    for (double r : ac.whistleChimeRatios) {
        Chime c;
        c.freq = static_cast<float>(r);
        c.phase = static_cast<float>(chimes_.size()) * 0.37f;
        chimes_.push_back(c);
    }
    whistleEnv_.setTime(0.025f, fs_);
    whistleOnset_.setTime(0.06f, fs_);
    whistleHiss_.highpass(3500.0f, 0.7f, fs_);

    // --- leaks ----------------------------------------------------------------------
    for (int i = 0; i < kMaxCylinders; ++i) {
        drainBand_[i].bandpass(5200.0f + 700.0f * i, 0.6f, fs_);
        drainHp_[i].highpass(900.0f, 0.7f, fs_);
    }
    safetyBand1_.bandpass(1500.0f, 0.6f, fs_);
    safetyBand2_.bandpass(4200.0f, 0.8f, fs_);
    safetyFlutter_.setLowpass(35.0f, fs_);
    injectorBand_.bandpass(2800.0f, 3.0f, fs_);
    injectorEnv_.setTime(0.15f, fs_);

    // --- mechanical ------------------------------------------------------------------
    const float f0 = static_cast<float>(ac.rodKnockFreq);
    const float rodRatios[4] = {1.0f, 2.37f, 4.13f, 6.9f};
    const float rodDecay[4] = {0.09f, 0.06f, 0.035f, 0.02f};
    for (int i = 0; i < 4; ++i) rodModes_[i].set(f0 * rodRatios[i], rodDecay[i], fs_);
    const float valveF[3] = {1250.0f, 2700.0f, 4400.0f};
    for (int i = 0; i < 3; ++i) valveModes_[i].set(valveF[i], 0.02f, fs_);
    flywheelLp_.setLowpass(220.0f, fs_);
    // switchgear: breaker clunk (frame + contacts) and the condenser air pump
    const float brkF[4] = {85.0f, 310.0f, 1150.0f, 3400.0f};
    const float brkD[4] = {0.15f, 0.08f, 0.04f, 0.015f};
    for (int i = 0; i < 4; ++i) breakerModes_[i].set(brkF[i], brkD[i], fs_);
    airPumpMode_.set(55.0f, 0.12f, fs_);

    // --- alternator ---------------------------------------------------------------------
    fanBand_.bandpass(900.0f, 0.8f, fs_);
    genEnv_.setTime(0.05f, fs_);
    motorBand_.bandpass(180.0f, 1.5f, fs_);
    excDecay_ = std::exp(-1.0f / (0.0008f * fs_));

    // --- fire --------------------------------------------------------------------------
    fireLp_.lowpass(180.0f, 0.7f, fs_);
    fireBand_.bandpass(70.0f, 1.2f, fs_);
    fireFlicker_.setLowpass(3.0f, fs_);

    // --- listener ------------------------------------------------------------------------
    groundRefl_.init(static_cast<size_t>(fs_ * 0.05f));
    reverb_.init(fs_, 0.86f, 0.35f);
    updateListener();
}

void SoundModel::updateListener() {
    const float d = std::max(1.0f, mix_.distance);
    distGain_ = std::min(2.0f, 10.0f / d);
    const float fc = 1500.0f + 20000.0f * std::exp(-d / 80.0f);
    airAbsorb_[0].setLowpass(fc, fs_);
    airAbsorb_[1].setLowpass(fc, fs_);
    const float hs = 4.0f, hl = 1.7f;
    const float direct = std::sqrt(d * d + (hs - hl) * (hs - hl));
    const float refl = std::sqrt(d * d + (hs + hl) * (hs + hl));
    groundDelay_ = (refl - direct) / kAirC * fs_;
    const float baseWet = 0.22f; // inside / beside the engine house
    reverbWet_ = (baseWet + 0.30f * std::min(1.0f, d / 150.0f)) * mix_.reverb;
}

// ---------------------------------------------------------------------------
float SoundModel::chuff(const EngineFrame& f) {
    const float m = static_cast<float>(std::max(0.0, f.exhaustFlow));
    const float dm = (m - prevExhaust_) * fs_;
    prevExhaust_ = m;

    // monopole (volume-velocity derivative), band-limited
    float mono = monoLp_.lp(dm);
    mono -= monoHp_.lp(mono);
    mono *= 1.0f / 1200.0f;

    // jet turbulence: Lighthill U^4 pressure scaling, Strouhal-tracked spectrum
    const float U = static_cast<float>(f.exhaustJetVel);
    if (ctrlCounter_ == 0) {
        const float fc = std::clamp(0.2f * U / nozzleDiam_, 80.0f, 9000.0f);
        jetBand1_.set(fc, 0.7f, fs_);
        jetBand2_.set(fc * 2.7f, 0.9f, fs_);
        portBand_.set(std::clamp(static_cast<float>(f.portJetFreq), 300.0f, 9000.0f), 0.55f, fs_);
    }
    const float ur = U / 350.0f;
    const float amp = jetEnv_.lp(std::min(6.0f, ur * ur * ur * ur));
    const float n = noise_.white();
    const float turb = (jetBand1_.process(n) * 0.75f + jetBand2_.process(n) * 0.45f) * amp * 0.30f;

    // release jets in the exhaust passages: the sharp "ch" of each beat
    const float pe = portEnv_.lp(std::min(4.0f, static_cast<float>(f.portNoise)));
    const float port = portBand_.process(noise2_.white()) * pe * 0.22f;

    if (f.condensing) {
        // exhaust goes into the condenser shell, not to the open air: only a
        // muffled thump through the pipework and the release hiss in the cylinder
        const float thump = condLp_.lp(mono) * 2.5f;
        return (thump + port * 0.25f) * mix_.exhaust;
    }
    float src = mono + turb + port;
    src = 0.7f * src + 0.8f * helmholtz_.process(src);
    float y = chimney_.process(src * 0.45f);
    y -= chimneyHp_.lp(y);
    // part of the broadband jet noise escapes without the pipe colouring
    y += portBypassLp_.lp(port + turb) * 0.35f;
    return y * mix_.exhaust;
}

float SoundModel::whistle(const EngineFrame& f) {
    const float flow = static_cast<float>(f.whistleFlow);
    const double pRef = std::max(2.0e5, f.boilerPressure);
    const float flowMax = static_cast<float>(cfg_.whistleArea * 1.40e3 * pRef / 1.0e6);
    const float drive = flowMax > 0 ? std::clamp(flow / flowMax, 0.0f, 1.2f) : 0.0f;

    const float level = whistleEnv_.lp(std::pow(drive, 0.8f));
    const float onset = whistleOnset_.lp(smoothstep(0.10f, 0.45f, drive));
    if (level < 1e-4f && onset < 1e-4f) return 0.0f;

    // quarter-wave bell in steam: f = c / (4 L_eff)
    const float T = static_cast<float>(std::max(373.0, f.boilerTemp));
    const float cSteam = std::sqrt(1.30f * 461.5f * T);
    const float lEff = static_cast<float>(cfg_.acoustic.whistleBellLength) + 0.025f;
    const float f0 = cSteam / (4.0f * lEff);
    const float U = static_cast<float>(f.whistleJetVel);
    const float pitchMod = 1.0f + 0.035f * std::tanh((U - 300.0f) / 200.0f);

    float out = 0.0f;
    const float nb = noise3_.white();
    const float nChimes = static_cast<float>(chimes_.size());
    for (size_t i = 0; i < chimes_.size(); ++i) {
        Chime& c = chimes_[i];
        const float freq = f0 * c.freq * pitchMod;
        if (ctrlCounter_ == 0) c.breath.set(freq, 22.0f, fs_);
        // slow random pitch wander; much stronger while the tone is unstable (quilling)
        c.jitter += 0.02f * noise_.white() - 0.002f * c.jitter;
        const float fj = freq * (1.0f + c.jitter * 0.003f * (1.0f + 5.0f * (1.0f - onset)));
        c.phase += fj * invFs_;
        if (c.phase > 1.0f) c.phase -= 1.0f;
        const float ph = kTwoPiF * c.phase;
        // stopped pipe -> odd harmonics
        const float tone = std::sin(ph) + 0.30f * std::sin(3.0f * ph) + 0.12f * std::sin(5.0f * ph);
        const float breath = c.breath.process(nb);
        const float w = 1.0f - 0.12f * static_cast<float>(i);
        out += (tone * onset * 0.55f + breath * (0.5f + 0.8f * (1.0f - onset))) * w;
    }
    out /= std::sqrt(std::max(1.0f, nChimes));
    out += whistleHiss_.process(nb) * 0.12f;
    return out * level * mix_.whistle;
}

void SoundModel::leaks(const EngineFrame& f, float& l, float& r) {
    l = r = 0.0f;
    // cylinder drain cocks: one jet per cylinder, panned to its side
    const float uD = static_cast<float>(f.drainJetVel) / 300.0f;
    for (int i = 0; i < f.nCyl && i < kMaxCylinders; ++i) {
        const float flow = static_cast<float>(f.drainFlow[i]);
        if (flow <= 1e-5f) { drainBand_[i].process(0.0f); continue; }
        const float a = std::sqrt(flow / 0.15f) * std::min(1.5f, uD * uD);
        const float n = noise_.white();
        const float s = (drainBand_[i].process(n) + 0.5f * drainHp_[i].process(n)) * a * 0.35f;
        const float pan = f.nCyl == 1 ? 0.5f : (i == 0 ? 0.25f : 0.75f);
        l += s * (1.0f - pan) * 2.0f * 0.5f;
        r += s * pan * 2.0f * 0.5f;
    }
    // safety valve: choked jet roar with valve flutter
    const float sFlow = static_cast<float>(f.safetyFlow);
    if (sFlow > 1e-4f) {
        const float sMax = static_cast<float>(cfg_.boiler.safetyArea * 1.4e3 * f.boilerPressure / 1.0e6);
        const float a = std::sqrt(std::clamp(sFlow / std::max(1e-3f, sMax), 0.0f, 1.0f));
        const float flutter = 1.0f + 6.0f * safetyFlutter_.lp(noise2_.white());
        const float n = noise2_.white();
        const float s = (safetyBand1_.process(n) + 0.6f * safetyBand2_.process(n)) * a * flutter * 0.45f;
        l += s * 0.4f;
        r += s * 0.6f;
    } else {
        safetyFlutter_.lp(0.0f);
    }
    // injector: hiss + "singing"
    const float inj = injectorEnv_.lp(f.injectorSteam > 0.0 ? 1.0f : 0.0f);
    if (inj > 1e-3f) {
        injectorPhase_ += (1750.0f + 40.0f * noise3_.white()) * invFs_;
        if (injectorPhase_ > 1.0f) injectorPhase_ -= 1.0f;
        const float s = (injectorBand_.process(noise3_.white()) * 0.5f +
                         0.08f * std::sin(kTwoPiF * injectorPhase_)) * inj * 0.25f;
        l += s * 0.55f;
        r += s * 0.45f;
    }
    l *= mix_.steamLeaks;
    r *= mix_.steamLeaks;
}

float SoundModel::mechanical(const EngineFrame& f) {
    const float w = static_cast<float>(std::abs(f.omega));
    float knock = 0.0f, valve = 0.0f;
    const float pistonArea = static_cast<float>(0.25 * kPi * sq(cfg_.hp.bore));
    const float fRef = pistonArea * 8.0e5f;

    for (int i = 0; i < f.nCyl && i < kMaxCylinders; ++i) {
        float c = static_cast<float>(std::fmod(f.cylCrank[i], kTwoPi));
        if (c < 0) c += static_cast<float>(kTwoPi);
        const float p = prevCylCrank_[i];
        prevCylCrank_[i] = c;
        if (w > 0.05f) {
            const bool crossTDC = std::abs(c - p) > 3.0f;                 // wrapped through 0
            const bool crossBDC = (p < kPiF && c >= kPiF) || (p > kPiF && c <= kPiF);
            if (crossTDC || crossBDC) {
                const float wf = std::min(1.0f, w / 12.0f);
                const float ff = std::min(1.0f, static_cast<float>(std::abs(f.cylForce[i])) / fRef);
                knock += (0.12f + 0.88f * wf * wf) * (0.35f + 0.65f * ff);
            }
        }
        // valve reversal clatter
        const float v = static_cast<float>(f.valvePos[i]);
        const float vel = v - prevValve_[i];
        if (w > 0.05f && vel * prevValveVel_[i] < 0.0f) valve += 0.25f * std::min(1.0f, w / 10.0f);
        prevValve_[i] = v;
        if (vel != 0.0f) prevValveVel_[i] = vel;
    }

    // worn / overloaded bearings knock harder
    knock *= 1.0f + 4.0f * static_cast<float>(std::min(2.0, f.bearingDistress));

    // condenser air pump, driven off the crosshead: one stroke per revolution
    if (f.condensing && w > 0.3f) {
        const float c0 = static_cast<float>(std::fmod(f.crank, kTwoPi));
        if (c0 < airPumpPrev_ - 3.0f) airPumpExc_ += 0.35f * std::min(1.0f, w / 8.0f);
        airPumpPrev_ = c0;
    }

    // excite modal banks with a short noisy burst (clank rather than a click)
    knockExc_ += knock; valveExc_ += valve;
    const float n = noise3_.white();
    const float ek = knockExc_ * (0.6f + 0.4f * n), ev = valveExc_ * n;
    knockExc_ *= excDecay_; valveExc_ *= excDecay_;

    float out = 0.0f;
    const float rodW[4] = {1.0f, 0.6f, 0.35f, 0.2f};
    for (int i = 0; i < 4; ++i) out += rodModes_[i].process(ek) * rodW[i] * 0.12f;
    for (auto& m : valveModes_) out += m.process(ev) * 0.05f;
    out += airPumpMode_.process(airPumpExc_ * (0.6f + 0.4f * n)) * 0.25f;
    airPumpExc_ *= excDecay_;
    const float fw = std::min(1.0f, w / 9.0f);
    out += flywheelLp_.lp(noise2_.white()) * fw * fw * 0.05f;
    return out * mix_.mechanical;
}

float SoundModel::generator(const EngineFrame& f) {
    const float sp = static_cast<float>(f.genSpeedPu);
    float out = 0.0f;
    if (sp > 0.02f) {
        // magnetostriction / slot hum at 2f with harmonics; level rises with load current
        const float freq = static_cast<float>(f.genFreq);
        genPhase_ += freq * invFs_;
        if (genPhase_ > 1.0f) genPhase_ -= 1.0f;
        const float ph = kTwoPiF * genPhase_;
        const float load = genEnv_.lp(static_cast<float>(std::min(2.0, f.genCurrentPu)));
        const float v = static_cast<float>(std::min(1.3, f.genVoltPu));
        const float hum = std::sin(2.0f * ph) + 0.45f * std::sin(4.0f * ph) + 0.25f * std::sin(6.0f * ph)
                        + 0.12f * std::sin(24.0f * ph);  // slot harmonic
        out += hum * v * (0.015f + 0.06f * load);
        // cooling fan / brush noise
        out += fanBand_.process(noise3_.white()) * sp * sp * 0.05f;
        // induction motor: starting growl, then a quiet running hum
        if (f.motorStarting) out += (motorBand_.process(noise_.white()) * 0.5f + 0.25f * std::sin(2.0f * ph)) * 0.18f;
        else if (f.motorRunning) out += std::sin(2.0f * ph) * 0.01f;
    }
    // breaker operation: heavy mechanical clunk with an arc crack
    if (f.breakerEvents != prevBreakerEvents_) {
        breakerExc_ += 1.0f;
        prevBreakerEvents_ = f.breakerEvents;
    }
    const float n = noise2_.white();
    const float brW[4] = {1.0f, 0.7f, 0.4f, 0.25f};
    const float e = breakerExc_ * (0.5f + 0.5f * n);
    for (int i = 0; i < 4; ++i) out += breakerModes_[i].process(e) * brW[i] * 0.25f;
    breakerExc_ *= excDecay_;
    return out * mix_.mechanical;
}

float SoundModel::fire(const EngineFrame& f) {
    const float hr = static_cast<float>(f.heatRelease);
    if (hr < 1.0f) return 0.0f;
    const float flicker = 0.8f + 0.4f * std::clamp(fireFlicker_.lp(noise_.white()) * 25.0f, -1.0f, 1.0f);
    const float n = noise3_.white();
    const float roar = fireLp_.process(n) + 0.5f * fireBand_.process(n);
    return roar * std::sqrt(hr / 3.0e6f) * 0.25f * flicker * mix_.fire;
}

float SoundModel::turbine(const EngineFrame& f) {
    if (!f.isTurbine) return 0.0f;
    const float rps = static_cast<float>(std::max(0.0, f.omega)) / kTwoPiF;
    const float flow = turbEnv_.lp(static_cast<float>(f.turbFlow / std::max(0.05, cfg_.turbine.designFlow)));
    const float tip = std::min(1.3f, rps / 50.0f);
    float out = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float fb = static_cast<float>(cfg_.turbine.blades[i]) * rps;
        if (fb < 20.0f || fb > 0.45f * fs_) continue;
        bladePhase_[i] += fb * invFs_;
        if (bladePhase_[i] > 1.0f) bladePhase_[i] -= 1.0f;
        bladePhase2_[i] += 2.0f * fb * invFs_;
        if (bladePhase2_[i] > 1.0f) bladePhase2_[i] -= 1.0f;
        const float a = (0.010f + 0.035f * flow) * tip * tip * (1.0f - 0.25f * i);
        out += a * (std::sin(kTwoPiF * bladePhase_[i]) + 0.3f * std::sin(kTwoPiF * bladePhase2_[i]));
    }
    // broadband steam roar through the blading, centred near the first blade-passing tone
    turbRoar_.set(std::clamp(static_cast<float>(cfg_.turbine.blades[0]) * rps * 0.6f, 300.0f, 6000.0f), 0.7f, fs_);
    out += turbRoar_.process(noise2_.white()) * 0.06f * std::sqrt(std::max(0.0f, flow)) * (0.3f + 0.7f * tip);
    // throttled governor valve: hiss grows as the valve throttles (pressure ratio falls)
    const float pr = f.turbP0 > 1.0 ? static_cast<float>(f.turbP1 / f.turbP0) : 1.0f;
    const float jet = std::sqrt(std::max(0.0f, 1.0f - pr));
    valveHiss_.set(5000.0f, 0.9f, fs_);
    out += valveHiss_.process(noise_.white()) * 0.08f * jet * std::sqrt(std::max(0.0f, flow));
    return out * mix_.mechanical;
}

void SoundModel::process(const EngineFrame& f, float& outL, float& outR) {
    if (ctrlCounter_ == 0) updateListener();

    const float c = chuff(f);
    const float w = whistle(f);
    float leakL, leakR;
    leaks(f, leakL, leakR);
    const float m = mechanical(f) + generator(f) + turbine(f);
    const float fi = fire(f);

    float L = c * 0.52f + w * 0.58f + m * 0.5f + fi * 0.5f + leakL;
    float R = c * 0.48f + w * 0.42f + m * 0.5f + fi * 0.5f + leakR;

    // ground reflection (mono delay, slightly lower level)
    const float mono = 0.5f * (L + R);
    groundRefl_.write(mono);
    const float refl = groundRefl_.read(groundDelay_) * 0.45f;
    L += refl;
    R += refl;

    // air absorption + spherical spreading
    L = airAbsorb_[0].lp(L) * distGain_;
    R = airAbsorb_[1].lp(R) * distGain_;

    float wl, wr;
    reverb_.process(0.5f * (L + R), wl, wr);
    L = L * (1.0f - 0.5f * reverbWet_) + wl * reverbWet_ * 2.0f;
    R = R * (1.0f - 0.5f * reverbWet_) + wr * reverbWet_ * 2.0f;

    L = dc_[0].process(L) * mix_.master;
    R = dc_[1].process(R) * mix_.master;

    // peak limiter + soft clip
    const float peak = std::max(std::abs(L), std::abs(R));
    const float att = 1.0f - std::exp(-1.0f / (0.001f * fs_));
    const float rel = 1.0f - std::exp(-1.0f / (0.25f * fs_));
    limiterEnv_ += (peak - limiterEnv_) * (peak > limiterEnv_ ? att : rel);
    const float g = limiterEnv_ > 0.85f ? 0.85f / limiterEnv_ : 1.0f;
    outL = std::tanh(L * g);
    outR = std::tanh(R * g);

    if (++ctrlCounter_ >= kControlInterval) ctrlCounter_ = 0;
}

} // namespace steam

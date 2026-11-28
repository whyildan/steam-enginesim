#pragma once
// Small, allocation-free DSP building blocks for the sound model.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace steam::dsp {

constexpr float kPiF = 3.14159265358979f;

// xorshift white noise in [-1, 1]
class Noise {
public:
    explicit Noise(uint32_t seed = 0x9E3779B9u) : s_(seed ? seed : 1u) {}
    float white() {
        s_ ^= s_ << 13; s_ ^= s_ >> 17; s_ ^= s_ << 5;
        return static_cast<float>(static_cast<int32_t>(s_)) * (1.0f / 2147483648.0f);
    }
    // Paul Kellet's economy pink filter
    float pink() {
        const float w = white();
        b0_ = 0.99765f * b0_ + w * 0.0990460f;
        b1_ = 0.96300f * b1_ + w * 0.2965164f;
        b2_ = 0.57000f * b2_ + w * 1.0526913f;
        return (b0_ + b1_ + b2_ + w * 0.1848f) * 0.25f;
    }
private:
    uint32_t s_;
    float b0_ = 0, b1_ = 0, b2_ = 0;
};

class OnePole {
public:
    void setLowpass(float fc, float fs) { a_ = 1.0f - std::exp(-2.0f * kPiF * fc / fs); }
    void setTime(float seconds, float fs) { a_ = 1.0f - std::exp(-1.0f / (seconds * fs)); }
    float lp(float x) { y_ += a_ * (x - y_); return y_; }
    float hp(float x) { return x - lp(x); }
    float value() const { return y_; }
    void reset(float v = 0) { y_ = v; }
private:
    float a_ = 1.0f, y_ = 0.0f;
};

// RBJ cookbook biquad (transposed direct form II)
class Biquad {
public:
    void lowpass(float fc, float q, float fs)  { design(0, fc, q, fs); }
    void highpass(float fc, float q, float fs) { design(1, fc, q, fs); }
    void bandpass(float fc, float q, float fs) { design(2, fc, q, fs); } // 0 dB peak
    float process(float x) {
        const float y = b0_ * x + z1_;
        z1_ = b1_ * x - a1_ * y + z2_;
        z2_ = b2_ * x - a2_ * y;
        return y;
    }
    void reset() { z1_ = z2_ = 0; }
private:
    void design(int type, float fc, float q, float fs) {
        fc = std::clamp(fc, 10.0f, 0.45f * fs);
        const float w = 2.0f * kPiF * fc / fs;
        const float c = std::cos(w), s = std::sin(w), alpha = s / (2.0f * q);
        float b0, b1, b2;
        const float a0 = 1.0f + alpha;
        switch (type) {
            case 0: b0 = (1 - c) / 2; b1 = 1 - c; b2 = (1 - c) / 2; break;
            case 1: b0 = (1 + c) / 2; b1 = -(1 + c); b2 = (1 + c) / 2; break;
            default: b0 = alpha; b1 = 0; b2 = -alpha; break;
        }
        b0_ = b0 / a0; b1_ = b1 / a0; b2_ = b2 / a0;
        a1_ = -2.0f * c / a0; a2_ = (1.0f - alpha) / a0;
    }
    float b0_ = 1, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0, z1_ = 0, z2_ = 0;
};

// Topology-preserving state variable filter (Zavalishin / Cytomic):
// safe for audio-rate cutoff modulation.
class Svf {
public:
    void set(float fc, float q, float fs) {
        fc = std::clamp(fc, 15.0f, 0.45f * fs);
        g_ = std::tan(kPiF * fc / fs);
        k_ = 1.0f / q;
        a1_ = 1.0f / (1.0f + g_ * (g_ + k_));
        a2_ = g_ * a1_;
        a3_ = g_ * a2_;
    }
    // returns band-pass; low/high available after call
    float process(float x) {
        const float v3 = x - ic2_;
        const float v1 = a1_ * ic1_ + a2_ * v3;
        const float v2 = ic2_ + a2_ * ic1_ + a3_ * v3;
        ic1_ = 2.0f * v1 - ic1_;
        ic2_ = 2.0f * v2 - ic2_;
        low = v2; band = v1; high = x - k_ * v1 - v2;
        return band * k_; // normalised band-pass (0 dB peak)
    }
    float low = 0, band = 0, high = 0;
private:
    float g_ = 0.1f, k_ = 1.0f, a1_ = 0, a2_ = 0, a3_ = 0, ic1_ = 0, ic2_ = 0;
};

// Fractional delay line with linear interpolation.
class DelayLine {
public:
    void init(size_t maxSamples) {
        size_t n = 1;
        while (n < maxSamples + 2) n <<= 1;
        buf_.assign(n, 0.0f);
        mask_ = n - 1;
        w_ = 0;
    }
    void write(float x) { buf_[w_] = x; w_ = (w_ + 1) & mask_; }
    float read(float delay) const {
        delay = std::clamp(delay, 1.0f, static_cast<float>(mask_ - 1));
        const float rp = static_cast<float>(w_) - delay;
        const float fl = std::floor(rp);
        const float frac = rp - fl;
        const size_t i0 = static_cast<size_t>(static_cast<long long>(fl) & static_cast<long long>(mask_));
        const size_t i1 = (i0 + 1) & mask_;
        return buf_[i0] + frac * (buf_[i1] - buf_[i0]);
    }
private:
    std::vector<float> buf_;
    size_t mask_ = 0, w_ = 0;
};

class DcBlocker {
public:
    float process(float x) { const float y = x - x1_ + 0.9975f * y1_; x1_ = x; y1_ = y; return y; }
private:
    float x1_ = 0, y1_ = 0;
};

// Two-pole modal resonator: impulse response = decaying sinusoid.
class Mode {
public:
    void set(float freq, float decaySeconds, float fs) {
        const float r = std::exp(-1.0f / (decaySeconds * fs));
        const float w = 2.0f * kPiF * freq / fs;
        a1_ = 2.0f * r * std::cos(w);
        a2_ = -r * r;
        g_ = std::sin(w); // roughly normalised
    }
    float process(float x) {
        const float y = a1_ * y1_ + a2_ * y2_ + g_ * x;
        y2_ = y1_; y1_ = y;
        return y;
    }
private:
    float a1_ = 0, a2_ = 0, g_ = 0, y1_ = 0, y2_ = 0;
};

// Digital waveguide model of a straight open pipe (both ends open, two sign
// inversions per round trip -> positive loop gain). The loss filter models
// frequency-dependent radiation and wall losses at the open end
// (J.O. Smith, Physical Audio Signal Processing, ch. "Digital waveguide models").
class PipeWaveguide {
public:
    void init(float length, float soundSpeed, float fs, float loopGain, float lossCutoff) {
        delay_ = std::max(2.0f, 2.0f * length / soundSpeed * fs);
        line_.init(static_cast<size_t>(delay_) + 4);
        g_ = loopGain;
        loss_.setLowpass(lossCutoff, fs);
    }
    float process(float x) {
        const float fb = loss_.lp(line_.read(delay_)) * g_;
        const float y = x + fb;
        line_.write(y);
        return y;
    }
    float fundamental(float fs) const { return fs / delay_; }
private:
    DelayLine line_;
    OnePole loss_;
    float delay_ = 100, g_ = 0.7f;
};

// Compact stereo reverb after Schroeder/Moorer ("Freeverb" topology).
class Reverb {
public:
    void init(float fs, float roomSize, float damping) {
        static const int combL[4] = {1116, 1188, 1277, 1356};
        static const int apL[2] = {556, 441};
        const float scale = fs / 44100.0f;
        for (int c = 0; c < 2; ++c) {
            const int spread = c == 0 ? 0 : 23;
            for (int i = 0; i < 4; ++i) {
                combs_[c][i].len = static_cast<int>((combL[i] + spread) * scale);
                combs_[c][i].buf.assign(combs_[c][i].len, 0.0f);
            }
            for (int i = 0; i < 2; ++i) {
                aps_[c][i].len = static_cast<int>((apL[i] + spread) * scale);
                aps_[c][i].buf.assign(aps_[c][i].len, 0.0f);
            }
        }
        feedback_ = roomSize;
        damp_ = damping;
    }
    void process(float in, float& outL, float& outR) {
        float o[2] = {0, 0};
        for (int c = 0; c < 2; ++c) {
            for (auto& cb : combs_[c]) {
                float y = cb.buf[cb.idx];
                cb.store = y * (1.0f - damp_) + cb.store * damp_;
                cb.buf[cb.idx] = in + cb.store * feedback_;
                if (++cb.idx >= cb.len) cb.idx = 0;
                o[c] += y;
            }
            for (auto& ap : aps_[c]) {
                float b = ap.buf[ap.idx];
                float y = -o[c] + b;
                ap.buf[ap.idx] = o[c] + b * 0.5f;
                if (++ap.idx >= ap.len) ap.idx = 0;
                o[c] = y;
            }
        }
        outL = o[0] * 0.25f;
        outR = o[1] * 0.25f;
    }
private:
    struct Comb { std::vector<float> buf; int len = 1, idx = 0; float store = 0; };
    struct Ap { std::vector<float> buf; int len = 1, idx = 0; };
    Comb combs_[2][4];
    Ap aps_[2][2];
    float feedback_ = 0.8f, damp_ = 0.3f;
};

inline float smoothstep(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace steam::dsp

// gem_engine.h - Geminiz DSP: two six-stage optical phasers, two sweep generators, three ways of wiring them.
//
// SPDX-License-Identifier: MIT
//
// Header-only and free of the plugin framework so tests/dsp_test.cpp can drive it directly. All DSP is original; the model
// and every number are explained in docs/DESIGN.md.
//
//   generator 1 / generator 2 / pedal -> lamp (a small lag) -> photocell (quick to light, slower to dark) -> corner f
//   in -> drive -> (+ feedback) -> six first-order all-passes -> wet;   phasor out = dry + wet (MIX), three notches
//   B INPUT: In A = both phasors from the input, A left and B right; Out A = A into B (12 stages, both sides);
//            In B = left through A, right through B.
//
// The feedback loop (with its 60 Hz high-pass) is solved without a delay, so the peaks sit where the circuit puts them;
// it is soft-limited, so nothing can run away. Sweeps are computed every 16 samples and the all-pass coefficients glide in
// between. Every switch that would jump is covered by a 5 ms dip. Bypass (POWER off) is the input, bit for bit.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "gem_os.h"

namespace gmz {

constexpr float kPi = 3.14159265358979f;
constexpr int kCtl = 16;                       // control block, samples
constexpr int kStages = 6;
constexpr float kLoopHold = 1.1f;              // level in the loop above which the feedback backs off
constexpr float kCeiling = 0.87f;              // output peak
constexpr float kSeriesTrim = 0.25f;           // -2.5 dB for the two phasors in series
constexpr double kCentreHz = 520.0;            // where the sweep sits at CENTER noon (the middle notch)
constexpr double kRateLo = 0.1, kRateHi = 18.0;
constexpr float kStagger[kStages] = { 1.00f, 1.035f, 0.97f, 1.02f, 0.965f, 1.01f };   // part tolerances

inline float clamp01(float v) { return v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f; }     // NaN -> 0
inline double rateHz(double knob) { return kRateLo * std::pow(kRateHi / kRateLo, (std::min(10.0, std::max(1.0, knob)) - 1.0) / 9.0); }
inline double rateFrom01(double v) { return kRateLo * std::pow(kRateHi / kRateLo, std::min(1.0, std::max(0.0, v))); }
// DEPTH 1..10 -> the sweep's width in octaves
inline double depthOct(double knob) { return 0.4 + 4.6 * (std::min(10.0, std::max(1.0, knob)) - 1.0) / 9.0; }
inline float fbGain(float v01) { return 0.90f * std::pow(clamp01(v01), 0.8f); }

struct Settings
{
    float level = 1.0f;                        // linear
    double rate1 = 3.0, rate2 = 4.0;           // knobs, 1..10
    bool ratePed = false;
    bool square1 = false, square2 = false;
    double depthA = 8.0, depthB = 8.0;         // knobs, 1..10
    float fbA = 0.4f, fbB = 0.4f;              // 0..1
    int sweepA = 0;                            // 0 gen 1, 1 pedal
    int bInput = 0;                            // 0 In A, 1 Out A, 2 In B
    bool rev = false;
    int sweepB = 1;                            // 0 gen 1, 1 gen 2, 2 pedal
    bool onA = true, onB = true, engage = true;
    float pedal = 0.5f;
    bool sync1 = false, sync2 = false;
    double div1 = 4.0, div2 = 4.0;             // quarters
    double lock = 0.0;                         // gen 2 = lock x gen 1 (0 = free)
    float mix = 1.0f, width = 1.0f, center = 0.5f, drive = 0.0f, lag = 0.65f, env = 0.0f, tone = 0.0f;
    double bpm = 120.0, ppq = 0.0;
    bool playing = false;
    // BENT
    bool bend = false;
    float bleed = 0.0f, stuck = 0.0f, flicker = 0.0f, ripple = 0.0f, sag = 0.0f, wind = 0.0f;
    int wire = 0;
};

// one six-stage chain
struct Chain
{
    float s[kStages] = {};
    float hz = 0.0f;                           // the feedback high-pass state
    float last = 0.0f;
    float g = 1.0f;                            // the feedback's automatic gain (holds loud peaks without clipping)
    void reset() { *this = Chain(); }
};

struct Coef
{
    float a[kStages] = {};                     // all-pass coefficients, gliding
    float d[kStages] = {};
};

class Engine
{
public:
    void prepare(double sampleRate)
    {
        fs_ = sampleRate > 8000.0 ? sampleRate : 48000.0;
        hpG_ = (float)std::tan(kPi * 60.0 / fs_);
        toneG_ = (float)(1.0 - std::exp(-2.0 * kPi * 900.0 / fs_));
        step_ = (float)(1.0 / (0.005 * fs_));
        envUp_ = (float)(1.0 - std::exp(-1.0 / (0.004 * fs_)));
        envDn_ = (float)(1.0 - std::exp(-1.0 / (0.160 * fs_)));
        smooth_ = (float)(1.0 - std::exp(-1.0 / (0.012 * fs_)));
        gRel_ = (float)(1.0 - std::exp(-1.0 / (0.200 * fs_)));
        limRel_ = (float)std::exp(-1.0 / (0.150 * fs_));
        c1_.design(0.01); c2_.design(0.22);
        reset();
    }

    void reset()
    {
        for (auto& c : ch_) c.reset();
        cyc1_ = 0.0; cyc2_ = 0.0;
        count_ = 0; fresh_ = true;
        env_ = 0.0f; toneL_ = toneR_ = 0.0f; drvL_ = drvR_ = 0.0f;
        osL_.reset(); osR_.reset(); drvIn_ = 0.0f; lim_ = 0.0f;
        for (int k = 0; k < 2; ++k) { lamp_[k] = cell_[k] = 0.5f; }
        rng_ = 0x2545F491u; flick_ = 0.0f; hum_ = 0.0; sagE_ = 0.0f;
    }

    // what the sweep is doing (tests, DESIGN.md): the corner frequency of phasor 0 = A, 1 = B
    double cornerHz(int side) const { return hz_[side]; }
    float envelope() const { return env_; }

    void process(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        if (fresh_) snap(s);
        for (int i = 0; i < n; ++i)
        {
            const float xl = inL[i], xr = inR[i];
            const float l = std::isfinite(xl) ? std::max(-4.0f, std::min(4.0f, xl)) : 0.0f;
            const float r = std::isfinite(xr) ? std::max(-4.0f, std::min(4.0f, xr)) : 0.0f;

            // the envelope listens to the input
            const float mag = 0.5f * (std::fabs(l) + std::fabs(r));
            env_ += (mag > env_ ? envUp_ : envDn_) * (mag - env_);

            pos_ = i;
            if (count_ == 0) control(s);
            count_ = (count_ + 1) % kCtl;

            // switches that would jump: dip, change, come back
            const int wiring = s.bend ? 1 + s.wire : 0;          // 0 = stock
            const bool change = s.bInput != mode_ || wiring != wire_;
            duck_ = change ? std::max(0.0f, duck_ - step_) : std::min(1.0f, duck_ + step_);
            if (change && duck_ <= 0.0f) { mode_ = s.bInput; wire_ = wiring; for (auto& c : ch_) c.reset(); }

            onA_ += std::max(-step_, std::min(step_, (s.onA ? 1.0f : 0.0f) - onA_));
            onB_ += std::max(-step_, std::min(step_, (s.onB ? 1.0f : 0.0f) - onB_));
            engage_ += std::max(-step_, std::min(step_, (s.engage ? 1.0f : 0.0f) - engage_));
            mix_ += smooth_ * (s.mix - mix_);
            width_ += smooth_ * (s.width - width_);
            drive_ += smooth_ * (s.drive - drive_);
            tone_ += smooth_ * (s.tone - tone_);
            level_ += smooth_ * (s.level - level_);
            fbA_ += smooth_ * (kA_ - fbA_);
            fbB_ += smooth_ * (kB_ - fbB_);
            for (int k = 0; k < kStages; ++k) { co_[0].a[k] += co_[0].d[k]; co_[1].a[k] += co_[1].d[k]; }

            // the drive runs at four times the rate; it fades in over the plain signal when it is first turned up
            float yl = l, yr = r;
            const float want = drive_ > 1e-4f ? 1.0f : 0.0f;
            drvIn_ += std::max(-step_, std::min(step_, want - drvIn_));
            if (drvIn_ > 0.0f)
            {
                yl = l + drvIn_ * (drive(l, osL_, drvL_) - l);
                yr = r + drvIn_ * (drive(r, osR_, drvR_) - r);
            }
            else { drvL_ = l; drvR_ = r; }

            const float m = 0.5f * (yl + yr);
            const float cross = 0.5f * (1.0f - width_);
            float ol, orr;
            if (mode_ == 0)                                    // In A: both phasors from the input
            {
                const float a = phasor(ch_[0], 0, m + width_ * (yl - m), fbA_, onA_);
                const float b = phasor(ch_[1], 1, m + width_ * (yr - m), fbB_, onB_);
                ol = a + cross * (b - a); orr = b + cross * (a - b);
            }
            else if (mode_ == 1)                               // Out A: series, both sides
            {
                ol = phasor(ch_[1], 1, phasor(ch_[0], 0, yl, fbA_, onA_), fbB_, onB_);
                orr = phasor(ch_[3], 1, phasor(ch_[2], 0, yr, fbA_, onA_), fbB_, onB_);
                const float g = 1.0f - kSeriesTrim * std::min(1.0f, mix_ * 1.4f) * onA_ * onB_;   // twelve stages stack up louder
                ol *= g; orr *= g;
            }
            else                                               // In B: left through A, right through B
            {
                const float a = phasor(ch_[0], 0, yl, fbA_, onA_);
                const float b = phasor(ch_[1], 1, yr, fbB_, onB_);
                ol = a + cross * (b - a); orr = b + cross * (a - b);
            }
            if (duck_ < 1.0f) { ol = yl + (ol - yl) * duck_; orr = yr + (orr - yr) * duck_; }

            // our tone: a tilt round 900 Hz
            toneL_ += toneG_ * (ol - toneL_); toneR_ += toneG_ * (orr - toneR_);
            ol += tone_ * (ol - toneL_); orr += tone_ * (orr - toneR_);

            // the output limiter: a gain, not a clipper, so it adds no harmonics of its own
            ol *= level_; orr *= level_;
            lim_ = std::max(std::max(std::fabs(ol), std::fabs(orr)), lim_ * limRel_);
            if (lim_ > kCeiling) { const float g = kCeiling / lim_; ol *= g; orr *= g; }

            if (engage_ >= 1.0f) { outL[i] = ol; outR[i] = orr; }
            else if (engage_ <= 0.0f) { outL[i] = xl; outR[i] = xr; }
            else { outL[i] = xl + (ol - xl) * engage_; outR[i] = xr + (orr - xr) * engage_; }
        }
    }

private:
    // the op-amp in front, pushed: x / sqrt(1 + x^2), at 4x with first-order anti-derivative anti-aliasing
    float drive(float x, Resampler& os, float& x1) const
    {
        const float g = 1.0f + 7.0f * drive_ * drive_;
        const float a = std::min(1.0f, drive_ * 8.0f);
        const float norm = 1.0f / std::sqrt(g);
        float up[4];
        os.up(c1_.c, c2_.c, x, up, 4);
        for (float& v : up)
        {
            const float u = v * g, w = x1 * g, du = u - w;
            float y;
            if (std::fabs(du) > 1e-3f) y = (std::sqrt(1.0f + u * u) - std::sqrt(1.0f + w * w)) / du;
            else { const float c = 0.5f * (u + w); y = c / std::sqrt(1.0f + c * c); }
            const float dry = 0.5f * (v + x1);
            x1 = v;
            v = dry + a * (y * norm - dry);
        }
        return os.down(c1_.c, c2_.c, up, 4);
    }

    float phasor(Chain& c, int side, float x, float k, float on)
    {
        const float* a = co_[side].a;
        float P = 1.0f, S = 0.0f;
        for (int i = 0; i < kStages; ++i) { S = a[i] * S + (1.0f - a[i]) * c.s[i]; P *= a[i]; }
        const float h = 1.0f / (1.0f + hpG_);
        const float kg = k * c.g;
        float u = (x + kg * h * (S - c.hz)) / (1.0f - kg * h * P);
        const float m = std::fabs(u);
        if (m > kLoopHold) c.g *= 1.0f - 0.02f * std::min(1.0f, m / kLoopHold - 1.0f);   // loud peaks turn the feedback down
        else c.g += gRel_ * (1.0f - c.g);
        if (m > 3.0f)                          // backstop: the loop's op-amp runs out of swing
        {
            const float o = m - 3.0f, y = 3.0f + o / (1.0f + o);
            u = u < 0.0f ? -y : y;
        }
        float v = u;
        for (int i = 0; i < kStages; ++i)
        {
            const float y = a[i] * v + (1.0f - a[i]) * c.s[i];
            c.s[i] += (1.0f + a[i]) * (v - c.s[i]);
            v = y;
        }
        const float hp = (v - c.hz) * h;
        c.hz += 2.0f * hpG_ * hp;
        c.last = v;

        const float dry = 1.0f - 0.5f * mix_, wet = 0.5f * mix_;
        // make-up: a dry + wet sum is 3 dB down on average; feedback adds level, so take some back
        const float full = 1.25f * (1.0f - 0.17f * std::min(1.0f, std::fabs(k)));
        const float norm = 1.0f + std::min(1.0f, mix_ * 1.4f) * (full - 1.0f);   // unity at Mix 0
        const float out = norm * (dry * x + wet * v);
        return x + on * (out - x);
    }

    float noise()
    {
        rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
        return (float)(int32_t)rng_ * (1.0f / 2147483648.0f);
    }

    void snap(const Settings& s)
    {
        fresh_ = false;
        mode_ = s.bInput; wire_ = s.bend ? 1 + s.wire : 0; duck_ = 1.0f;
        onA_ = s.onA; onB_ = s.onB; engage_ = s.engage;
        mix_ = s.mix; width_ = s.width; drive_ = s.drive; tone_ = s.tone; level_ = s.level;
        fbA_ = kA_ = fbGain(s.fbA); fbB_ = kB_ = fbGain(s.fbB);
        cyc1_ = 0.0; cyc2_ = 0.0;
        if (s.sync1 && s.playing) cyc1_ = s.ppq / s.div1;
        if (s.sync2 && s.playing) cyc2_ = s.ppq / s.div2;
        double m[2];
        targets(s, m);
        for (int k = 0; k < 2; ++k) lamp_[k] = cell_[k] = (float)m[k];
        first_ = true;
        count_ = 0;
    }

    static double wave(double cyc, bool square)
    {
        const double p = cyc - std::floor(cyc);
        if (square) return p < 0.5 ? 1.0 : 0.0;
        return 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * p);
    }

    // where each lamp is told to be, 0..1
    void targets(const Settings& s, double m[2]) const
    {
        const float e = clamp01(env_ * 3.0f);
        const double ped = clamp01(s.pedal + s.env * e);
        const double g1 = wave(cyc1_, s.square1);
        const double g2 = wave(s.lock > 0.0 ? cyc1_ * s.lock : cyc2_, s.square2);
        m[0] = s.sweepA == 1 ? ped : g1;
        m[1] = s.sweepB == 2 ? ped : (s.sweepB == 1 ? g2 : g1);
        if (s.rev) m[1] = 1.0 - m[1];
    }

    void control(const Settings& s)
    {
        const double dt = kCtl / fs_;
        // ---- the generators --------------------------------------------------------------------------------------
        if (!first_)
        {
            const double ped = clamp01(s.pedal + s.env * clamp01(env_ * 3.0f));
            if (s.sync1 && !s.ratePed)
            {
                if (s.playing) cyc1_ = (s.ppq + pos_ * s.bpm / (60.0 * fs_)) / s.div1;
                else cyc1_ += dt * s.bpm / (60.0 * s.div1);
            }
            else cyc1_ += dt * (s.ratePed ? rateFrom01(ped) : rateHz(s.rate1));
            if (s.sync2)
            {
                if (s.playing) cyc2_ = (s.ppq + pos_ * s.bpm / (60.0 * fs_)) / s.div2;
                else cyc2_ += dt * s.bpm / (60.0 * s.div2);
            }
            else cyc2_ += dt * rateHz(s.rate2);
            if (cyc1_ > 4096.0 && s.lock <= 0.0) cyc1_ -= 4096.0;
            if (cyc1_ > 49152.0) cyc1_ -= 49152.0;             // a multiple of every lock ratio's period
            if (cyc2_ > 4096.0) cyc2_ -= 4096.0;
        }

        double tgt[2];
        targets(s, tgt);
        const bool bent = wire_ != 0;                        // the board as it is now: changes wait for the dip
        const int wire = wire_ - 1;
        if (bent && s.sag > 0.0f)                              // a tired supply: loud input drags the lamps down
        {
            sagE_ += 0.05f * (clamp01(env_ * 3.0f) - sagE_);
            for (double& t : tgt) t *= 1.0 - 0.95 * s.sag * sagE_;
        }

        // ---- lamp and photocell ----------------------------------------------------------------------------------
        const double lag = clamp01(s.lag);
        const double up = 0.020 * std::pow(0.03, lag);         // 20 ms slow .. 0.6 ms quick
        const float aL = (float)(1.0 - std::exp(-dt / (0.5 * up + 1e-4)));
        const float aUp = (float)(1.0 - std::exp(-dt / up));
        const float aDn = (float)(1.0 - std::exp(-dt / (3.0 * up)));
        for (int k = 0; k < 2; ++k)
        {
            lamp_[k] += aL * ((float)tgt[k] - lamp_[k]);
            cell_[k] += (lamp_[k] > cell_[k] ? aUp : aDn) * (lamp_[k] - cell_[k]);
        }

        if (bent && s.flicker > 0.0f) { if (noise() > 0.93f) flick_ = noise(); }
        if (bent && s.ripple > 0.0f) { hum_ += dt * 100.0; hum_ -= std::floor(hum_); }

        // ---- corners -> coefficients -----------------------------------------------------------------------------
        const double base = std::log2(kCentreHz) + 3.0 * (clamp01(s.center) - 0.5);
        for (int k = 0; k < 2; ++k)
        {
            double oct = base + depthOct(k == 0 ? s.depthA : s.depthB) * ((double)cell_[k] - 0.5);
            if (bent)
            {
                if (s.flicker > 0.0f) oct += 1.6 * s.flicker * flick_ * (k == 0 ? 1.0 : -0.7);
                if (s.ripple > 0.0f) oct += 0.9 * s.ripple * std::sin(2.0 * 3.14159265358979323846 * hum_);
                if (s.bleed > 0.0f) oct += 2.5 * s.bleed * ch_[k == 0 ? 1 : 0].last;   // the other phasor's sound in this lamp
            }
            const double f = std::min(0.40 * fs_, std::max(20.0, std::pow(2.0, oct)));
            hz_[k] = f;
            const float g = (float)std::tan(3.14159265358979323846 * f / fs_);
            for (int i = 0; i < kStages; ++i)
            {
                float gi = g * kStagger[i];
                if (bent)
                {
                    if (wire == 1 && (i & 1))                // CROSSED: every other cell looks at the other lamp
                    {
                        const double o = base + depthOct(k == 0 ? s.depthB : s.depthA) * ((double)cell_[1 - k] - 0.5);
                        gi = (float)std::tan(3.14159265358979323846 * std::min(0.40 * fs_, std::pow(2.0, o)) / fs_);
                    }
                    if (s.stuck > 0.0f && (i == 1 || i == 4))  // two cells that no longer see the light
                    {
                        const float fixed = (float)std::tan(3.14159265358979323846 * (i == 1 ? 180.0 : 2600.0) / fs_);
                        gi += s.stuck * (fixed - gi);
                    }
                }
                const float a = (gi - 1.0f) / (gi + 1.0f);
                if (first_) { co_[k].a[i] = a; co_[k].d[i] = 0.0f; }
                else co_[k].d[i] = (a - co_[k].a[i]) * (1.0f / kCtl);
            }
        }
        float ka = fbGain(s.fbA), kb = fbGain(s.fbB);
        if (bent)
        {
            ka += s.wind * (1.12f - ka); kb += s.wind * (1.12f - kb);
            if (wire == 2) { ka = -ka; kb = -kb; }           // FLIP: the feedback wire turned round
        }
        kA_ = ka; kB_ = kb;
        first_ = false;
    }

    int pos_ = 0;                              // samples since the block's ppq
    double fs_ = 48000.0, cyc1_ = 0.0, cyc2_ = 0.0, hum_ = 0.0;
    double hz_[2] = { kCentreHz, kCentreHz };
    float hpG_ = 0.0f, toneG_ = 0.0f, step_ = 0.0f, envUp_ = 0.0f, envDn_ = 0.0f, smooth_ = 0.0f;
    Chain ch_[4];
    Coef co_[2];
    float lamp_[2] = {}, cell_[2] = {};
    HalfBandCoefs<kN1> c1_;
    HalfBandCoefs<kN2> c2_;
    Resampler osL_, osR_;
    float gRel_ = 0.0f, limRel_ = 0.0f, lim_ = 0.0f, drvIn_ = 0.0f;
    float env_ = 0.0f, toneL_ = 0.0f, toneR_ = 0.0f, drvL_ = 0.0f, drvR_ = 0.0f, flick_ = 0.0f, sagE_ = 0.0f;
    float onA_ = 1.0f, onB_ = 1.0f, engage_ = 1.0f, mix_ = 1.0f, width_ = 1.0f, drive_ = 0.0f, tone_ = 0.0f, level_ = 1.0f;
    float fbA_ = 0.0f, fbB_ = 0.0f, kA_ = 0.0f, kB_ = 0.0f, duck_ = 1.0f;
    int count_ = 0, mode_ = 0, wire_ = 0;
    uint32_t rng_ = 1;
    bool fresh_ = true, first_ = true;
};

}  // namespace gmz

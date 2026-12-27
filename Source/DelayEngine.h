// DelayEngine.h - audio engine of the DDD-1020: a dual digital delay in the style of a mid-1980s 12-bit rack unit.
// Plain C++17 without JUCE, header-only, so it can be tested with any compiler.
//
// It has two characters. VINTAGE was fitted to recordings of a KORG SDD-1200 and to its LFO circuit: a 12-bit companded memory with its
// noise, a soft transient attack, a bandwidth that follows FACTOR, and the unit's filter, feedback and modulation tapers. It is not a
// component-for-component simulation. MODERN keeps the same controls and calibration without the limitations: a clean path, flat
// bandwidth, linear tapers, a sine LFO and symmetric modulation. docs/ENGINE.md lists the parameters.
//
// To save CPU the memory's quantiser is a lookup table, the smoothers rest once they have settled, the start of the delay memory is
// mirrored past its end so that reads never wrap, and the sinc phase differences are stored. test/compare_engine.cpp checks that this
// gives the same output, sample by sample, as the plain version in test/ref/DelayEngineRef.h.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

namespace delay
{
constexpr float  kMinDelayMs     = 0.5f;
constexpr float  kMaxDelayMs     = 1024.f;   // free-running limit (the original's range)
constexpr float  kMaxSyncDelayMs = 4000.f;   // tempo sync / ratio-link limit
constexpr float  kModSpan        = 1.0f;     // largest relative delay excess the buffer is sized for (Modern swings up to x1.95 of the set time)
constexpr double kMaxDelaySec    = 4.0 * (1.0 + kModSpan) + 0.1;
constexpr float  kMaxLoopGain    = 0.96f;    // Cross FB: worst-case gain around the A<->B loop is capped here

enum Routing { Parallel = 0, Serial, CrossFeedback, OpenFeedback };

// Output taps: what each plugin output channel listens to. The original has these as jacks on each unit:
// +MIX / -MIX (direct and effect through their level knobs), DIR / EFF (fixed level, before the knobs).
enum Tap { TapOff = 0, TapAMixPlus, TapAMixMinus, TapBMixPlus, TapBMixMinus, TapADirect, TapBDirect, TapAEffect, TapBEffect, kNumTaps };

// What each routing patches by default (the editor applies this when you pick a routing; presets set taps explicitly).
inline void defaultTaps (int routing, int& l, int& r, int& c)
{
    c = TapOff;
    switch (routing)
    {
        case Serial:       l = TapBMixPlus;  r = TapBMixMinus; break;   // chorus delay: B +Mix / -Mix
        case OpenFeedback: l = TapAMixMinus; r = TapAMixPlus;  break;   // manual p.12: A -Mix left, A +Mix right
        default:           l = TapAMixPlus;  r = TapBMixPlus;  break;
    }
}
enum ModMode { Separate = 0, InPhase, OutPhase };
enum Mode { Vintage = 0, Modern };

// Monotone cubic (Fritsch-Carlson) interpolation through a small table; used for the measured knob tapers.
inline float monoInterp (const float* xs, const float* ys, int n, float x)
{
    if (x <= xs[0]) return ys[0];
    if (x >= xs[n - 1]) return ys[n - 1];
    float d[16], m[16];
    for (int i = 0; i < n - 1; ++i) d[i] = (ys[i + 1] - ys[i]) / (xs[i + 1] - xs[i]);
    m[0] = d[0]; m[n - 1] = d[n - 2];
    for (int i = 1; i < n - 1; ++i) m[i] = d[i - 1] * d[i] <= 0.f ? 0.f : 0.5f * (d[i - 1] + d[i]);
    for (int i = 0; i < n - 1; ++i)
        if (d[i] == 0.f) { m[i] = m[i + 1] = 0.f; }
        else
        {
            const float a = m[i] / d[i], b = m[i + 1] / d[i], h = a * a + b * b;
            if (h > 9.f) { const float t = 3.f / std::sqrt (h); m[i] = t * a * d[i]; m[i + 1] = t * b * d[i]; }
        }
    int k = 0; while (k < n - 2 && x > xs[k + 1]) ++k;
    const float w = xs[k + 1] - xs[k], t = (x - xs[k]) / w, t2 = t * t, t3 = t2 * t;
    return (2 * t3 - 3 * t2 + 1) * ys[k] + (t3 - 2 * t2 + t) * w * m[k] + (-2 * t3 + 3 * t2) * ys[k + 1] + (t3 - t2) * w * m[k + 1];
}

// ---- Knob tapers ----
// FEEDBACK dial (0..10) -> loop gain: S-shaped logistic fitted to the six measured points (+-0.03), 1.10 (the manual's 110 %) at +10.
inline float feedbackVintage (float v10)
{
    constexpr float k = 0.633f, v0 = 4.84f;
    auto sg = [] (float x) { return 1.f / (1.f + std::exp (-x)); };
    const float v = std::clamp (v10, 0.f, 10.f), lo = sg (-k * v0);
    return 1.10f * (sg (k * (v - v0)) - lo) / (sg (k * (10.f - v0)) - lo);
}
// FREQUENCY dial (0..10) -> LFO rate in Hz from the unit's circuit: a triangle oscillator (Schmitt trigger R26 / R29, integrator
// R28 C13) whose rate is set by a 100 k exponential-taper pot (a = 3.47) with R31 = 360 ohm in series with its low end.
// f = alpha R26 / (4 R28 C13 R29 (1 + Rth / R28)). About 0.036 Hz at 0, 1.0 Hz at 4, 4.8 Hz at 8, 10.1 Hz at 10.
inline float lfoRateCircuit (float v10)
{
    constexpr float R26 = 150e3f, R28 = 1e6f, C13 = 0.1e-6f, R29 = 37.4e3f, R31 = 360.f, Rp = 100e3f, a = 3.47f;
    const float p = std::clamp (v10, 0.f, 10.f) * 0.1f;
    const float tau = (std::exp (a * p) - 1.f) / (std::exp (a) - 1.f);
    const float rup = Rp * (1.f - tau), rdn = R31 + Rp * tau, tot = rup + rdn;
    return (rdn / tot) / (R28 + rup * rdn / tot) * R26 / (4.f * C13 * R29);
}
// Vintage: the same model with a soft ceiling at 8 Hz (smooth minimum, knee width 0.5 Hz, so the knee sits at about dial 9.2 to 9.6).
inline float rateFromFrequency (float v10, bool vintage = true)
{
    const float m = lfoRateCircuit (v10);
    if (! vintage) return m;
    constexpr float c = 8.f, k = 0.5f;
    const float h = std::max (k - std::fabs (m - c), 0.f) / k;
    return std::min (m, c) - h * h * k * 0.25f;
}

// Filter (EFF / DIR, relative to the unfiltered path), fitted from the ten measured dial positions: one-pole shelf, corner 1.43 kHz
// (high cut) / 1.47 kHz (low cut), with the plateau depth P and a broadband passband loss G0 that both depend on the dial.
// Positions are |dial| = 0 / 2 / 4 / 6 / 8 / 10; the plateau is fully reached by 8, as on the unit.
struct FilterShape { float g0Db, plateauDb; };
inline FilterShape filterVintage (float v10, bool highCut)
{
    static const float xs[] = { 0.f, 2.f, 4.f, 6.f, 8.f, 10.f };
    static const float hg[] = { 0.f, -2.11f, -4.39f, -4.84f, -2.50f, -2.07f }, hp[] = { 0.f, -1.0f, -3.9f, -7.8f, -21.1f, -21.6f };
    static const float lg[] = { 0.f, -4.12f, -2.79f, -0.68f, -0.17f, -0.16f }, lp[] = { 0.f, -4.8f, -11.6f, -18.2f, -20.1f, -20.1f };
    const float v = std::clamp (v10, 0.f, 10.f);
    int k = std::min (4, (int) (v * 0.5f)); const float t = (v - xs[k]) / 2.f;
    const float* g = highCut ? hg : lg; const float* p = highCut ? hp : lp;
    return { g[k] + t * (g[k + 1] - g[k]), p[k] + t * (p[k + 1] - p[k]) };
}
inline FilterShape filterModern (float v10) { return { 0.f, -24.f * std::clamp (v10, 0.f, 10.f) * 0.1f }; }

struct UnitParams
{
    float inputGain = 1.f;      // linear
    float delayMs   = 128.f;    // 0.5 .. 4000 (the plugin keeps free mode <= 1024)
    float feedback  = 0.f;      // -1.1 .. +1.1 (negative = inverted phase, set by the 180 degree box)
    float filter    = 0.f;      // -1 (low cut) .. 0 (flat) .. +1 (high cut): the dial / 10
    float modAmount = 0.f;      // INTENSITY / 10 (0..1)
    float modRateHz = 0.5f;     // LFO rate in Hz (see rateFromFrequency)
    float direct    = 1.f;      // linear
    float effect    = 0.5f;     // linear
    float clockFactor = 1.f;    // delay / range (0.25..1): the memory clock position; sets the bandwidth (Vintage) and the centre of the modulation window
};

struct Params
{
    UnitParams a, b;
    int   routing   = Parallel;
    int   modMode   = Separate;
    int   tapL = TapAMixPlus, tapR = TapBMixPlus, tapC = TapOff;   // output taps (C is added to both sides, -3 dB)
    int   mode      = Vintage;  // Vintage: 12-bit companded memory with its noise, measured tapers; Modern: clean, linear
    float clockHz   = 0.f;      // 0 = run at host rate; otherwise converter sample rate (aliasing lo-fi)
    float duckAmount    = 0.f;     // 0..1  (how far the delay level is pulled down while you play)
    float duckThreshDb  = -30.f;   // input level above which ducking engages
    float duckReleaseMs = 300.f;   // time for the delay level to come back
};

struct Meters   // updated every sample by the engine, read by the UI
{
    float inPeak[2] = { 0.f, 0.f };   // headroom: peak of input + feedback sum (1.0 = 0 dBFS)
    float lfo[2]    = { 0.f, 0.f };   // current LFO value -1..+1
    float duck      = 0.f;            // current ducker gain reduction 0..1
};

inline float softClip (float x, float knee, float room)
{
    const float a = std::fabs (x);
    if (a <= knee) return x;
    const float y = knee + room * std::tanh ((a - knee) / room);
    return x < 0.f ? -y : y;
}

// Delay-memory quantiser with logarithmic (mu-law) companding, like the original's
// "12bit quantitized + analog logarithm compression". Full scale is +/-3.0 (above the soft clipper's ceiling).
inline float quantise (float x, int bits)
{
    constexpr double S = 3.0, mu = 255.0;
    static const double lg = std::log1p (mu);
    const double levels = (double) ((1 << (std::clamp (bits, 2, 24) - 1)) - 1);
    const double u = std::clamp ((double) x / S, -1.0, 1.0);
    double y = std::log1p (mu * std::fabs (u)) / lg;
    y = std::round (y * levels) / levels;
    const double a = (std::exp (y * lg) - 1.0) / mu;
    return (float) ((u < 0.0 ? -a : a) * S);
}

// The 12-bit case of quantise() as a lookup, with exactly the same results (the memory of a Vintage unit calls it every
// sample, and log1p + exp + round in double were the largest single cost of the engine).
// The tables are built once, at run time, from the same maths as quantise() and with the same maths library, so the lookup
// cannot drift from it on any platform: out[k] is the value of step k; thr[k] is the smallest |x| that quantise() puts on
// step k or higher (found by bisection over the float bit patterns); start[] is the step at the bottom of each bucket of
// |x| (the top 9 mantissa bits of the float), from which at most two comparisons with thr[] reach the right step.
struct Quantiser12
{
    static constexpr int kLevels = 2047;                       // (1 << (12 - 1)) - 1, as in quantise()
    static constexpr int kShift = 14;                          // 23 - 9 mantissa bits per bucket (20 KB of start steps)
    static constexpr uint32_t kLoBits = 0x36800000u;           // 2^-18: below this every |x| is on step 0 (checked)
    static constexpr uint32_t kHiBits = 0x40800000u;           // 4.0: from here on every |x| is on the top step (checked)
    static constexpr int kBuckets = (int) ((kHiBits - kLoBits) >> kShift);

    float out[kLevels + 1];
    float thr[kLevels + 3];                                    // thr[kLevels + 1 ..] = +inf, so a step past the top never happens
    uint16_t start[kBuckets];
    bool exact = true;                                         // false only if the maths library broke the assumptions (then quantise() is used)

    static int stepOf (float ax)                               // the step quantise (ax, 12) lands on, ax >= 0
    {
        constexpr double S = 3.0, mu = 255.0;
        static const double lg = std::log1p (mu);
        const double u = std::clamp ((double) ax / S, -1.0, 1.0);
        const double y = std::log1p (mu * std::fabs (u)) / lg;
        return (int) std::round (y * (double) kLevels);
    }
    static float fromBits (uint32_t b) { float f; std::memcpy (&f, &b, 4); return f; }
    static uint32_t toBits (float f) { uint32_t b; std::memcpy (&b, &f, 4); return b; }

    Quantiser12()
    {
        constexpr double S = 3.0, mu = 255.0;
        const double lg = std::log1p (mu);
        for (int k = 0; k <= kLevels; ++k)
        {
            const double y = (double) k / (double) kLevels;    // = std::round (y * levels) / levels in quantise()
            out[k] = (float) (((std::exp (y * lg) - 1.0) / mu) * S);
        }
        thr[0] = 0.f;
        for (int k = 1; k <= kLevels; ++k)
        {
            uint32_t lo = 0, hi = kHiBits;                     // smallest bit pattern b with stepOf (b) >= k
            while (lo < hi) { const uint32_t mid = lo + (hi - lo) / 2; if (stepOf (fromBits (mid)) >= k) hi = mid; else lo = mid + 1; }
            thr[k] = fromBits (lo);
        }
        thr[kLevels + 1] = thr[kLevels + 2] = std::numeric_limits<float>::infinity();
        int k = 0;
        for (int j = 0; j < kBuckets; ++j)
        {
            const float lowEdge = fromBits (kLoBits + ((uint32_t) j << kShift));
            while (k < kLevels && thr[k + 1] <= lowEdge) ++k;
            start[j] = (uint16_t) k;
            const float highEdge = fromBits (kLoBits + ((uint32_t) (j + 1) << kShift) - 1u);
            if (k + 2 < kLevels && thr[k + 3] <= highEdge) exact = false;   // a bucket would need more than two steps
        }
        // assumptions of the lookup: monotone steps, step 0 below 2^-18, top step from 4.0
        if (stepOf (fromBits (kLoBits)) != 0 || stepOf (fromBits (kHiBits)) != kLevels || thr[1] <= fromBits (kLoBits)) exact = false;
        for (int i = 1; i <= kLevels && exact; ++i) if (! (thr[i] > thr[i - 1]) || stepOf (thr[i]) != i) exact = false;
    }

    float operator() (float x) const
    {
        const uint32_t b = toBits (x) & 0x7fffffffu;           // |x|
        int k;
        if (b < kLoBits) k = 0;
        else if (b >= kHiBits) { if (b > 0x7f800000u) return quantise (x, 12); k = kLevels; }   // NaN: as before
        else
        {
            const float ax = fromBits (b);
            k = start[(b - kLoBits) >> kShift];
            k += ax >= thr[k + 1] ? 1 : 0;
            k += ax >= thr[k + 1] ? 1 : 0;
        }
        return x < 0.f ? -out[k] : out[k];
    }
};
inline const Quantiser12& quantiser12() { static const Quantiser12 q; return q; }
inline float quantise12 (float x)
{
    const auto& q = quantiser12();
    return q.exact ? q (x) : quantise (x, 12);
}

// 2nd-order Butterworth (RBJ), double precision so low cut-offs stay well behaved.
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void design (double fs, double fc, bool highpass, double q = 0.70710678118)
    {
        fc = std::clamp (fc, 5.0, 0.45 * fs);
        const double w0 = 6.283185307179586 * fc / fs, c = std::cos (w0);
        const double alpha = std::sin (w0) / (2.0 * q);
        const double a0 = 1.0 + alpha;
        if (highpass) { b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; b2 = b0; }
        else          { b0 = (1 - c) / 2 / a0; b1 =  (1 - c) / a0; b2 = b0; }
        a1 = -2.0 * c / a0; a2 = (1.0 - alpha) / a0;
    }
    // RBJ peaking EQ (gain in dB)
    void designPeak (double fs, double fc, double q, double gainDb)
    {
        fc = std::clamp (fc, 20.0, 0.45 * fs);
        const double A = std::pow (10.0, gainDb / 40.0), w0 = 6.283185307179586 * fc / fs, c = std::cos (w0), al = std::sin (w0) / (2.0 * q);
        const double a0 = 1.0 + al / A;
        b0 = (1.0 + al * A) / a0; b1 = -2.0 * c / a0; b2 = (1.0 - al * A) / a0; a1 = -2.0 * c / a0; a2 = (1.0 - al / A) / a0;
    }
    float process (float x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
    void reset() { z1 = z2 = 0; }
};

// Windowed-sinc fractional-delay table for Modern (16 taps, 512 phases, Kaiser window, DC gain 1 per phase): flat to about 20 kHz at 48 kHz.
struct SincTable
{
    static constexpr int taps = 16, phases = 512;
    float t[(phases + 1) * taps];
    float d[(phases + 1) * taps] = {};                      // d = next phase - this phase, per tap (the same float result readSinc used to compute); last row 0
    static double i0 (double x) { double s = 1, term = 1; for (int k = 1; k < 40; ++k) { term *= (x / (2.0 * k)) * (x / (2.0 * k)); s += term; } return s; }
    SincTable()
    {
        constexpr double beta = 7.5, cut = 0.93, pi = 3.14159265358979323846;
        const double norm = i0 (beta);
        for (int p = 0; p <= phases; ++p)
        {
            const double f = (double) p / phases;
            double sum = 0, h[taps];
            for (int k = 0; k < taps; ++k)
            {
                const double x = (double) (k - 7) - f;             // tap k - 7 relative to the integer part, minus the fraction
                const double sinc = std::fabs (x) < 1e-9 ? cut : std::sin (pi * cut * x) / (pi * x);
                const double r = x / 8.0, w = std::fabs (r) >= 1.0 ? 0.0 : i0 (beta * std::sqrt (1.0 - r * r)) / norm;
                h[k] = sinc * w; sum += h[k];
            }
            for (int k = 0; k < taps; ++k) t[p * taps + k] = (float) (h[k] / sum);
        }
        for (int i = 0; i < phases * taps; ++i) d[i] = t[i + taps] - t[i];
    }
};
inline const SincTable& sincTable() { static const SincTable s; return s; }

class DelayUnit
{
public:
    void prepare (double sampleRate, unsigned seed = 1u)
    {
        fs = sampleRate;
        const int need = (int) (fs * kMaxDelaySec) + 32;
        size = 1; while (size < need) size <<= 1;
        mask = size - 1;
        buf.assign ((size_t) (size + kGuard), 0.f);   // the first kGuard samples are mirrored past the end, so reads never wrap
        smoothCoef = 1.f - (float) std::exp (-1.0 / (0.020 * fs));
        ctlCoef    = 1.f - (float) std::exp (-1.0 / (0.005 * fs));
        peakDecay  = (float) std::exp (-1.0 / (0.400 * fs));
        fadeStep   = (float) (1.0 / (0.030 * fs));
        poleCoef   = 1.f - (float) std::exp (-6.283185307179586 * kDepthPoleHz / fs);
        // filter: one-pole shelf corners fitted on the unit (1.43 kHz high cut, 1.47 kHz low cut), trapezoidal one-poles
        const double gh = std::tan (3.141592653589793 * 1430.0 / fs), gl = std::tan (3.141592653589793 * 1466.0 / fs);
        hcCoef = (float) (gh / (1.0 + gh));
        lcCoef = (float) (gl / (1.0 + gl));
        // Vintage memory: soft transient attack (peak envelope vs a slowed copy), signal-proportional noise
        envRel  = (float) std::exp (-1.0 / (0.040 * fs));
        envAtk  = 1.f - (float) std::exp (-1.0 / (kSoftAttackMs * 0.001 * fs));
        fenvAtk = 1.f - (float) std::exp (-1.0 / (kFeedbackSoftMs * 0.001 * fs));
        noiseRel = (float) std::exp (-1.0 / (0.008 * fs));
        rng = 2463534242u * (seed + 1u);
        lastMode = -1; lastFactor = -1.f;
        reset();
    }

    void reset()
    {
        std::fill (buf.begin(), buf.end(), 0.f);
        writePos = 0; aa.reset(); rc.reset(); bw1.reset(); bw2.reset(); bw3.reset(); pk.reset();
        lp1 = hp1 = dcState = 0.f; s1 = s2 = 0.f; peakIn = 0.f; clkPhase = 0.0; held = 0.f;
        raw = direct = 0.f; envF = envS = envN = 0.f; fenvF = fenvS = 0.f; lfoLp = 0.f; fadeT = 1.f;
        snap = true; lastClock = -1.f; settled = false;
    }

    void setGlobals (int mode, float clockRate)
    {
        vintage = mode == Vintage;
        memScale = vintage ? kMemCeiling : 1.f;
        memInv   = 1.f / memScale;
        if (mode != lastMode)
        {
            lastMode = mode;
            dcCoef = 1.f - (float) std::exp (-6.283185307 * (vintage ? 24.0 : 8.0) / fs);   // unit: -1.7 dB at 36 Hz
            lastFactor = -1.f;
        }
        if (clockRate != lastClock)
        {
            lastClock = clockRate; clockHz = clockRate;
            clkOn = clockRate > 0.f && (double) clockRate < fs;
            if (clkOn)   // deliberately gentle 2-pole filters: some aliasing leaks through, like a real converter
            {
                aa.design (fs, 0.42 * clockRate, false);
                rc.design (fs, 0.42 * clockRate, false);
            }
        }
    }

    // fbLimit: the largest feedback magnitude this unit may use (the engine lowers it in Cross FB so the
    // A<->B loop cannot run away).
    void setParams (const UnitParams& p, float fbLimit = 1.1f)
    {
        const float before[9] = { targetDelay, inT, fbT, dT, eT, fGT, fPT, modT, qFT };
        pr = p;
        targetDelay = std::clamp (p.delayMs, kMinDelayMs, kMaxSyncDelayMs) * 0.001f * (float) fs;
        inT  = p.inputGain;
        fbT  = std::clamp (p.feedback, -fbLimit, fbLimit);
        dT   = p.direct;
        eT   = p.effect;
        modT = std::clamp (p.modAmount, 0.f, 1.f);
        qFT  = std::clamp (-std::log (std::clamp (p.clockFactor, 0.25f, 1.f)) * 0.7213475f, 0.f, 1.f);   // position in the 4:1 clock range, 0 = x1, 1 = x0.25

        // filter (left = low cut, right = high cut). Vintage: the measured shape per dial position; Modern: linear in dB, no loss.
        const float v10 = std::fabs (std::clamp (p.filter, -1.f, 1.f)) * 10.f;
        filtSide = v10 < 0.02f ? 0 : (p.filter > 0.f ? 1 : -1);
        const FilterShape fsh = filtSide == 0 ? FilterShape { 0.f, 0.f } : (vintage ? filterVintage (v10, filtSide > 0) : filterModern (v10));
        fGT = std::pow (10.f, fsh.g0Db / 20.f);
        fPT = std::pow (10.f, fsh.plateauDb / 20.f);

        if (vintage && std::fabs (p.clockFactor - lastFactor) > 1e-4f) updateBandwidth (p.clockFactor);
        lastFactor = vintage ? p.clockFactor : -1.f;

        if (snap)
        {
            curDelay = lastTarget = targetDelay; inS = inT; fbS = fbT; dS = dT; eS = eT; fG = fGT; fP = fPT; modS = modT; qFS = qFT;
            snap = false;
        }
        else if (! vintage && std::fabs (targetDelay - lastTarget) > 0.15f * std::max (targetDelay, lastTarget))
        {   // Modern: a large step in delay time crossfades to the new tap instead of gliding (no pitch swoop, no click)
            fadeFrom = curDelay; fadeT = 0.f; curDelay = targetDelay;
        }
        lastTarget = targetDelay;
        const float after[9] = { targetDelay, inT, fbT, dT, eT, fGT, fPT, modT, qFT };
        if (std::memcmp (before, after, sizeof (before)) != 0) settled = false;   // a target moved: the smoothers run again
    }

    // Step 1 of a sample: compute this unit's effect signal (after the filter). lfo = the unit's triangle LFO, -1..+1.
    float read (float lfo)
    {
        // The smoothers. Once a step changes none of them, every later step gives the same values again until a target moves
        // (setParams clears `settled`), so they are skipped in between: same output, less work.
        if (! settled)
        {
            const float was[9] = { curDelay, inS, fbS, dS, eS, fG, fP, modS, qFS };
            curDelay += (targetDelay - curDelay) * smoothCoef;   // gliding delay time = analog-style pitch sweep (Vintage)
            inS += (inT - inS) * ctlCoef;  fbS += (fbT - fbS) * ctlCoef;
            dS  += (dT  - dS)  * ctlCoef;  eS  += (eT  - eS)  * ctlCoef;
            fG  += (fGT - fG)  * ctlCoef;  fP  += (fPT - fP)  * ctlCoef;
            modS += (modT - modS) * ctlCoef;  qFS += (qFT - qFS) * ctlCoef;
            const float now[9] = { curDelay, inS, fbS, dS, eS, fG, fP, modS, qFS };
            settled = std::memcmp (was, now, sizeof (was)) == 0;    // bit for bit: the next step would repeat this one exactly
        }

        // Modulation. The unit's control voltage is a crossfade of the FACTOR dial and the LFO triangle (INTENSITY is the fader); the
        // memory clock is exponential in it, so in log-delay terms (4:1 range = 2 octaves) the delay is  D * 4^e  with
        //   Vintage: e = -p (0.5 (1 - 2 qF) + 0.4833 l')    (l' = the triangle after the 6.6 Hz pole; the window centre moves towards the middle as p rises)
        //   Modern:  e = -0.4833 p l                         (symmetric around the set time, equal swing up and down in log-time)
        float m = 1.f;
        if (modS > 1e-4f)
        {
            float e;
            if (vintage) { lfoLp += poleCoef * (lfo - lfoLp); e = -modS * (0.5f * (1.f - 2.f * qFS) + kQHalf * lfoLp); }
            else         { e = -kQHalf * modS * lfo; }
            m = std::exp2 (2.f * e);
        }
        else lfoLp += poleCoef * (lfo - lfoLp);

        float x;
        if (vintage) x = readHermite (std::clamp (curDelay * m, 3.f, (float) (size - 8)));
        else
        {
            x = readSinc (std::clamp (curDelay * m, 9.f, (float) (size - 16)));
            if (fadeT < 1.f)
            {
                const float y = readSinc (std::clamp (fadeFrom * m, 9.f, (float) (size - 16)));
                const float th = 1.5707963f * fadeT;
                x = x * std::sin (th) + y * std::cos (th);
                fadeT += fadeStep;
            }
        }
        x *= memScale;
        if (clkOn) x = rc.process (x);            // converter reconstruction filter
        if (vintage)   // the unit's Factor-dependent shelf and ~16 kHz cutoff
        {
            x = bw2.process (bw1.process (x));
            if (bw6) x = bw3.process (x);
            x = pk.process (x);
        }

        if (filtSide != 0 || std::fabs (fG - 1.f) > 1e-4f || std::fabs (fP - 1.f) > 1e-4f)
        {
            // out = G0 * (P*x + (1-P)*S), S = one-pole low-pass (high cut) or high-pass (low cut)
            lp1 = onePole (s1, x, hcCoef);
            hp1 = x - onePole (s2, x, lcCoef);
            const float s = filtSide >= 0 ? lp1 : hp1;
            x = fG * (fP * x + (1.f - fP) * s);
        }
        raw = x;
        return raw;
    }

    // Step 2: feed the unit. `in` = unit input, `fbSig` = signal on its feedback input. With feedDelay = false
    // the input only reaches the direct output, not the delay line (used by B in Cross FB, so B is fed purely by A's echoes).
    void write (float in, float fbSig, bool feedDelay = true)
    {
        float inG = in * inS;
        direct = inG;
        float fbc = fbSig * fbS;
        if (vintage) fbc = softenFeedback (fbc);                   // the loop also loses the peaks of every repeat
        float w = (feedDelay ? inG : 0.f) + fbc;
        peakIn = std::max (std::fabs (w), peakIn * peakDecay);
        // protection: Vintage clips where the unit does (onset -17.9 dBFS, soft knee to a ceiling at -14.5 dBFS, with the unit's even-order
        // distortion); Modern leaves a lot more room. DC cannot build up either way
        if (vintage)
        {
            w += kEvenH2 * w * w;                                  // H2 rises 1 dB per dB (0.14 % at -32.5 dBFS)
            w = softClip (w * memInv, 0.7f, 0.3f);                 // memory domain: ceiling = 1.0
        }
        else w = softClip (w, 1.f, 0.8f);
        dcState += dcCoef * (w - dcState);
        w -= dcState;
        if (vintage) w = softenTransients (w);
        if (clkOn)                                // converter: anti-alias filter -> sample & hold at the clock rate
        {
            w = aa.process (w);
            clkPhase += (double) clockHz / fs;
            if (clkPhase >= 1.0) { clkPhase -= 1.0; held = w; }
            w = held;
        }
        if (vintage)
        {
            w = q12exact ? (*q12) (w) : quantise (w, 12);
            w += addNoise (w);
        }
        buf[(size_t) writePos] = w;
        if (writePos < kGuard) buf[(size_t) (size + writePos)] = w;
        writePos = (writePos + 1) & mask;
    }

    float rawEffect() const { return raw; }
    float directSignal() const { return direct; }
    float inputPeak() const { return peakIn; }
    float mixPlus  (float duckGain = 1.f) const { return direct * dS + raw * eS * duckGain; }
    float mixMinus (float duckGain = 1.f) const { return direct * dS - raw * eS * duckGain; }

    // measured on the unit (U_BURSTS): onset loss of 1 ms bursts -10.8 dB (-12 dBFS) / -4.8 dB (-30 dBFS), 2 ms -5.4 / -3.6, 5 ms -1.2, >= 10 ms < 1 dB
    static constexpr float kSoftAttackMs = 1.5f;
    static constexpr float kFeedbackSoftMs = 4.f;       // extra attack time of the loop's transient loss (first repeat of a click loses about 5 dB more)
    static constexpr float kSoftAttackFloor = 0.05f;   // level below which the softening fades out (memory domain, ceiling = 1)
    static constexpr float kNoiseProp = 0.0078f;        // signal-proportional noise: about -45 dB below the signal
    static constexpr float kMemCeiling = 0.18836f;      // Vintage memory ceiling in digital full scale: -14.5 dBFS (clip onset -17.9 dBFS)
    static constexpr float kEvenH2 = 0.118f;            // y = x + k x^2: second harmonic 0.14 % at -32.5 dBFS, 0.56 % at -20.5 dBFS
    // idle noise (uniform amplitude, digital full scale): memory floor -100.5 dB re clip peak, input stage -99.8 dB re clip peak at LEVEL 7
    static constexpr float kHissMemory = 2.083e-6f, kHissInput = 2.26e-6f;
    static constexpr float kQHalf = 0.4833f;            // half swing of the control voltage in clock-range units (Vp / 2 Fmax = 2.9 V / 6 V)
    static constexpr float kDepthPoleHz = 6.63f;        // C10 across R21 (0.12 uF, 200 k)
    static constexpr int kGuard = 16;                   // mirrored samples past the end of the delay memory (>= the sinc length)

private:
    static float onePole (float& st, float x, float G)   // TPT one-pole low-pass
    {
        const float v = (x - st) * G, y = v + st;
        st = y + v;
        return y;
    }
    // floor of a read position (|rp| < 2^31): exact, the same as std::floor
    static double floorPos (double rp) { const int i = (int) rp; return (double) (i - ((double) i > rp ? 1 : 0)); }

    float readHermite (float d) const
    {
        const double rp = (double) writePos - (double) d;
        const double fl = floorPos (rp);
        const float  f  = (float) (rp - fl);
        const int i0 = (int) fl;
        const float* p = buf.data() + ((i0 - 1) & mask);   // 4 samples in a row (the guard covers the wrap)
        const float y0 = p[0], y1 = p[1], y2 = p[2], y3 = p[3];
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
    float readSinc (float d) const
    {
        const double rp = (double) writePos - (double) d;
        const double fl = floorPos (rp);
        const float pos = (float) (rp - fl) * (float) SincTable::phases;
        const int ip = (int) pos; const float fr = pos - (float) ip;
        const int i0 = (int) fl - 7;
        const float* h0 = sinc->t + ip * SincTable::taps;
        const float* dh = sinc->d + ip * SincTable::taps;
        const float* p = buf.data() + (i0 & mask);         // 16 samples in a row (the guard covers the wrap)
        float h[SincTable::taps];                          // this phase's coefficients: element by element, so the compiler can vectorise it
        for (int k = 0; k < SincTable::taps; ++k) h[k] = h0[k] + fr * dh[k];
        float s = 0.f;                                     // summed in the original order, so the result is unchanged
        for (int k = 0; k < SincTable::taps; ++k) s += p[k] * h[k];
        return s;
    }

    // The unit's compander does not follow a fast attack: a peak envelope (instant attack) is compared with a copy that rises
    // over about 1.5 ms. The ratio (with a small floor, so quiet signals are left alone) scales the signal going into the memory.
    float softenTransients (float w)
    {
        const float a = std::fabs (w);
        envF = a > envF ? a : envF * envRel;
        envS = envF > envS ? envS + (envF - envS) * envAtk : envF;
        return w * (envS + kSoftAttackFloor) / (envF + kSoftAttackFloor);
    }
    // Extra transient loss inside the loop (Vintage): the same peak-envelope-versus-slowed-copy idea as above with a longer attack, applied to the
    // fed-back signal only, so clicks fall about 7 dB (energy) per pass at +8 .. +10 as measured, sustained notes are untouched.
    float softenFeedback (float w)
    {
        const float a = std::fabs (w);
        fenvF = a > fenvF ? a : fenvF * envRel;
        fenvS = fenvF > fenvS ? fenvS + (fenvF - fenvS) * fenvAtk : fenvF;
        return w * (fenvS + kSoftAttackFloor * memScale) / (fenvF + kSoftAttackFloor * memScale);
    }
    float nextRandom()   // uniform -1..1 (xorshift32)
    {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return (float) (int) rng * (1.f / 2147483648.f);
    }
    float addNoise (float w)
    {
        const float a = std::fabs (w);
        envN = a > envN ? a : envN * noiseRel;
        return nextRandom() * (kNoiseProp * envN + (kHissMemory + kHissInput * inS) * memInv);   // input-stage noise scales with the LEVEL gain
    }
    // Factor-dependent shelf and cutoff of the unit's effect path: a peaking section plus a 4th-order low-pass, fitted per Factor
    // (x0.25 / x0.5625 / x1) on the unit and interpolated in log2(Factor).
    void updateBandwidth (float factor)
    {
        static const float lx[3] = { -2.f, -0.83007f, 0.f };
        static const float f0[3] = { 6999.f, 7514.f, 10368.f }, qq[3] = { 0.98f, 0.86f, 0.49f }, gd[3] = { -1.83f, -2.09f, -3.13f };
        // cut-off per Factor (x0.25 / x0.5625 / x1): the response at 16 kHz is -3.6 / -6.0 / -8.9 dB at both 48 and 96 kHz (unit: -3.6 dB at x0.25, -8.9 dB at x1)
        static const float lpf48[3] = { 15855.f, 15153.f, 14801.f }, lpf96[3] = { 17092.f, 16156.f, 15808.f };
        const float* lpf = fs > 50000.0 ? lpf96 : lpf48;
        const float x = std::log2 (std::clamp (factor, 0.25f, 1.f));
        const int k = x < lx[1] ? 0 : 1; const float t = (x - lx[k]) / (lx[k + 1] - lx[k]);
        auto mix = [&] (const float* v) { return v[k] + t * (v[k + 1] - v[k]); };
        // fitted at 48 kHz, where the bilinear transform steepens a 4th-order low-pass; at higher rates a 6th-order one (a little lower) is as steep
        bw6 = fs > 50000.0;
        if (bw6)
        {
            const double fc = 0.93 * mix (lpf);
            bw1.design (fs, fc, false, 0.5176381); bw2.design (fs, fc, false, 0.7071068); bw3.design (fs, fc, false, 1.9318517);
        }
        else
        {
            bw1.design (fs, mix (lpf), false, 0.5411961);
            bw2.design (fs, mix (lpf), false, 1.3065630);
        }
        pk.designPeak (fs, mix (f0), mix (qq), mix (gd));
    }

    UnitParams pr;
    double fs = 44100.0;
    std::vector<float> buf;
    int size = 0, mask = 0, writePos = 0;
    float targetDelay = 0.f, curDelay = 0.f, smoothCoef = 0.f, ctlCoef = 0.f;
    float inT = 1, fbT = 0, dT = 1, eT = 0.5f;
    float inS = 1, fbS = 0, dS = 1, eS = 0.5f;
    float raw = 0, direct = 0;
    bool  vintage = true; int lastMode = -1; float lastFactor = -1.f;
    int   filtSide = 0; float fGT = 1.f, fPT = 1.f, fG = 1.f, fP = 1.f, hcCoef = 0.f, lcCoef = 0.f, lp1 = 0.f, hp1 = 0.f, s1 = 0.f, s2 = 0.f;
    float modS = 0.f, modT = 0.f, qFS = 0.f, qFT = 0.f, lfoLp = 0.f, poleCoef = 0.f, lastTarget = 0.f, fadeFrom = 0.f, fadeT = 1.f, fadeStep = 0.f;
    float memScale = kMemCeiling, memInv = 1.f / kMemCeiling;
    const SincTable* sinc = &sincTable();
    const Quantiser12* q12 = &quantiser12();
    const bool q12exact = q12->exact;
    float dcCoef = 0.f, dcState = 0.f;
    float fenvF = 0.f, fenvS = 0.f, fenvAtk = 0.f;
    float envRel = 0.f, envAtk = 0.f, envF = 0.f, envS = 0.f, noiseRel = 0.f, envN = 0.f; unsigned rng = 1u;
    Biquad aa, rc, bw1, bw2, bw3, pk; bool bw6 = false; bool clkOn = false; float clockHz = 0.f, lastClock = -1.f, held = 0.f; double clkPhase = 0.0;
    float peakIn = 0.f, peakDecay = 0.f;
    bool  snap = true;
    bool  settled = false;                              // the smoothers have reached their resting values (see read())
};

class Engine
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; a.prepare (fs, 1u); b.prepare (fs, 2u);
        detDecay    = (float) std::exp (-1.0 / (0.020 * fs));
        duckAtkCoef = 1.f - (float) std::exp (-1.0 / (0.005 * fs));
        rateCoef    = 1.f - (float) std::exp (-1.0 / (0.020 * fs));
        reset();
    }
    void reset()
    {
        a.reset(); b.reset(); phaseA = phaseB = 0.25f;
        det = duck = 0.f; rateA = rateB = -1.f;
    }

    void setParams (const Params& p)
    {
        P = p;
        duckThr = std::pow (10.f, p.duckThreshDb / 20.f);                                           // cached: used every sample
        duckRelCoef = 1.f - (float) std::exp (-1.0 / (std::max (1.f, p.duckReleaseMs) * 0.001 * fs));
        a.setGlobals (p.mode, p.clockHz);
        b.setGlobals (p.mode, p.clockHz);

        // Loop protection. Worst case (all peaks lining up) gain around the A <-> B loop is limited to kMaxLoopGain,
        // so stacked repeats always decay instead of building into a drone. The self-oscillation of a single unit
        // (feedback beyond 100 %) is left alone, as on the hardware.
        UnitParams ua = p.a, ub = p.b;
        float limA = 1.1f, limB = 1.1f;
        const float fa = std::fabs (ua.feedback), fb = std::fabs (ub.feedback);
        if (p.routing == CrossFeedback)
        {
            const float prod = fa * fb;                 // gain of one full A -> B -> A trip
            if (prod > kMaxLoopGain * kMaxLoopGain)
            {
                const float s = std::sqrt (kMaxLoopGain * kMaxLoopGain / prod);
                limA = fa * s; limB = fb * s;
            }
        }
        else if (p.routing == OpenFeedback)
        {
            // A's feedback input is fed from B +Mix, and B's input from A's effect: worst-case gain around that loop
            const float g = fa * ub.inputGain * (std::fabs (ub.direct) + std::fabs (ub.effect));
            if (g > kMaxLoopGain) limA = fa * kMaxLoopGain / g;
        }
        if (p.modMode != Separate) ub.modRateHz = ua.modRateHz;   // B runs on A's LFO
        a.setParams (ua, limA); b.setParams (ub, limB);
    }

    void process (float inL, float inR, float& outL, float& outR)
    {
        // LFO shape: Vintage keeps the unit's triangle; Modern uses a sine (same peak, same phase and direction), which has no corners at the turnarounds.
        const bool sine = P.mode == Modern;
        const float lfoA = sine ? lfoSine (phaseA) : tri (phaseA);
        float lfoB;
        if (P.modMode == Separate) lfoB = sine ? lfoSine (phaseB) : tri (phaseB);
        else                       lfoB = (P.modMode == InPhase) ? lfoA : -lfoA;
        if (rateA < 0.f) { rateA = P.a.modRateHz; rateB = P.b.modRateHz; }   // first sample: no glide
        rateA += (P.a.modRateHz - rateA) * rateCoef;  rateB += (P.b.modRateHz - rateB) * rateCoef;   // dial moves glide, no clicks
        advance (phaseA, rateA);
        advance (phaseB, rateB);

        // Input is detected automatically: Parallel keeps a stereo source stereo (L -> A, R -> B); the other
        // routings have a single input, so they use the mono sum. A mono / dual-mono source behaves the same either way.
        float srcA, srcB;
        if (P.routing == Parallel) { srcA = inL; srcB = inR; }
        else                       { srcA = srcB = 0.5f * (inL + inR); }

        // ducker: listens to the source and lowers the delay (effect) level while you play
        const float level = std::max (std::fabs (inL), std::fabs (inR));
        det = std::max (level, det * detDecay);
        const float tgt = det > duckThr ? 1.f : 0.f;
        duck += (tgt - duck) * (tgt > duck ? duckAtkCoef : duckRelCoef);
        const float duckGain = 1.f - P.duckAmount * duck;

        const float rA = a.read (lfoA);
        const float rB = b.read (lfoB);

        switch (P.routing)
        {
            case Serial:
                a.write (srcA, rA);
                b.write (a.mixPlus(), rB);                // A +Mix -> Input B (manual p.11); ducked once, at the output
                break;
            case CrossFeedback:
                a.write (srcA, rB);                       // A hears the source and B's echoes ...
                b.write (srcB, rA, false);                // ... B hears only A's echoes (dry still passes): ping-pong
                break;
            case OpenFeedback:                            // manual p.12: A effect -> Input B, B +Mix -> A's Feedback Input
                b.write (rA, rB);                         // B's own loop stays; its input is A's effect
                a.write (srcA, b.mixPlus());              // A's own loop is cancelled by the plug
                break;
            case Parallel:
            default:
                a.write (srcA, rA);
                b.write (srcB, rB);
                break;
        }
        {
            const float c = tap (P.tapC, duckGain) * 0.70710678f;
            outL = tap (P.tapL, duckGain) + c;
            outR = tap (P.tapR, duckGain) + c;
        }
        outL = softClip (outL, 0.9f, 0.1f);
        outR = softClip (outR, 0.9f, 0.1f);

        M.inPeak[0] = a.inputPeak();  M.inPeak[1] = b.inputPeak();
        M.lfo[0] = lfoA;              M.lfo[1] = lfoB;
        M.duck = P.duckAmount * duck;
    }

    const Meters& meters() const { return M; }

private:
    float tap (int t, float duckGain) const
    {
        switch (t)
        {
            case TapAMixPlus:  return a.mixPlus (duckGain);
            case TapAMixMinus: return a.mixMinus (duckGain);
            case TapBMixPlus:  return b.mixPlus (duckGain);
            case TapBMixMinus: return b.mixMinus (duckGain);
            case TapADirect:   return a.directSignal();
            case TapBDirect:   return b.directSignal();
            case TapAEffect:   return a.rawEffect() * duckGain;
            case TapBEffect:   return b.rawEffect() * duckGain;
            default:           return 0.f;
        }
    }
    static float tri (float ph) { return 4.f * std::fabs (ph - 0.5f) - 1.f; }
    static float lfoSine (float ph) { return std::cos (6.2831853f * ph); }   // = the triangle's phase: 0 at ph = 0.25, falling to -1 at 0.5
    void advance (float& ph, float hz) { ph += hz / (float) fs; if (ph >= 1.f) ph -= 1.f; }

    DelayUnit a, b;
    Params P;
    Meters M;
    double fs = 44100.0;
    float phaseA = 0.25f, phaseB = 0.25f;
    float det = 0.f, duck = 0.f, detDecay = 0.f, duckAtkCoef = 0.f, duckThr = 0.03f, duckRelCoef = 0.f, rateCoef = 0.f, rateA = -1.f, rateB = -1.f;
};
} // namespace delay

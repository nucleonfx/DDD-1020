// compare_engine.cpp - checks that the optimised engine (Source/DelayEngine.h) produces exactly the same output as the
// plain reference engine (test/ref/DelayEngineRef.h), sample by sample, and measures the CPU cost of both.
//
//   g++ -std=c++17 -O2 -o compare_engine test/compare_engine.cpp && ./compare_engine            (compare + benchmark)
//   ./compare_engine bench                                                                     (benchmark only)
//   ./compare_engine ftz                                                                       (compare with denormals flushed, as in the plugin)
//   ./compare_engine quantall                                                                  (every float through both quantisers, ~30 s)
//
// The parameters are mapped the way PluginProcessor::processBlock does it (once per block), for every factory preset,
// both characters, three sample rates, with a static part and a part where the dials are moved every block.
#include "../Source/DelayEngine.h"
#include "../Source/DialMapping.h"
#include "../Source/Presets.h"
#include "ref/DelayEngineRef.h"
#include <chrono>
#if defined(__SSE__)
#include <xmmintrin.h>
#endif
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>

using ValueMap = std::map<std::string, float>;

static ValueMap defaults()
{
    ValueMap v { { "routing", 0 }, { "tapl", delay::TapAMixPlus }, { "tapr", delay::TapBMixPlus }, { "tapc", delay::TapOff }, { "modmode", 0 },
                 { "mode", 0 }, { "ratio", 0 }, { "duckamt", 0 }, { "duckthr", -30 }, { "duckrel", 300 } };
    for (const char* u : { "a_", "b_" })
    {
        const std::string p = u;
        v[p + "level"] = 7; v[p + "range"] = (float) delay::kDefaultRange; v[p + "factor"] = 0.5f; v[p + "sync"] = 0;
        v[p + "feedback"] = 3; v[p + "filter"] = 0; v[p + "modint"] = 0; v[p + "modfreq"] = 3; v[p + "direct"] = 10; v[p + "effect"] = 5;
    }
    return v;
}

static ValueMap presetValues (const delay::FactoryPreset& fp)
{
    ValueMap v = defaults();
    int routing = 0;
    for (auto& x : fp.values) if (x.id == "routing") routing = (int) std::lround (x.value);
    int l, r, c; delay::defaultTaps (routing, l, r, c);
    v["tapl"] = (float) l; v["tapr"] = (float) r; v["tapc"] = (float) c;
    for (auto& x : fp.values) v[x.id] = x.value;
    return v;
}

// PluginProcessor::applyParams, for either engine's Params type
template <class P>
static P mapParams (ValueMap& v, int mode, double bpm)
{
    P p;
    p.mode = mode;
    const bool vin = mode == delay::Vintage;
    auto unit = [&] (const std::string& u, auto& up)
    {
        up.inputGain = delay::levelGain (v[u + "level"]);
        up.feedback  = delay::feedbackFromDial (v[u + "feedback"], vin);
        up.filter    = v[u + "filter"] * 0.1f;
        up.modAmount = delay::modAmountFromDial (v[u + "modint"]);
        up.modRateHz = delay::modRateFromDial (v[u + "modfreq"], vin);
        up.direct    = v[u + "direct"] * 0.1f;
        up.effect    = v[u + "effect"] * 0.1f;
    };
    unit ("a_", p.a); unit ("b_", p.b);
    auto delay = [&] (const std::string& u)
    {
        return delay::resolveDelayMs (std::clamp ((int) std::lround (v[u + "range"]), 0, delay::kNumRanges - 1), v[u + "factor"], v[u + "sync"] > 0.5f, bpm);
    };
    p.a.delayMs = delay ("a_");
    const int ratio = (int) std::lround (v["ratio"]);
    p.b.delayMs = ratio > 0 ? delay::ratioDelayMs (p.a.delayMs, ratio) : delay ("b_");
    p.routing = (int) std::lround (v["routing"]);
    p.modMode = (int) std::lround (v["modmode"]);
    p.tapL = std::clamp ((int) std::lround (v["tapl"]), 0, delay::kNumTaps - 1);
    p.tapR = std::clamp ((int) std::lround (v["tapr"]), 0, delay::kNumTaps - 1);
    p.tapC = std::clamp ((int) std::lround (v["tapc"]), 0, delay::kNumTaps - 1);
    p.a.clockFactor = delay::clockFactorFor (p.a.delayMs, std::clamp ((int) std::lround (v["a_range"]), 0, delay::kNumRanges - 1));
    p.b.clockFactor = delay::clockFactorFor (p.b.delayMs, std::clamp ((int) std::lround (v["b_range"]), 0, delay::kNumRanges - 1));
    p.duckAmount = v["duckamt"] * 0.01f;
    p.duckThreshDb = v["duckthr"];
    p.duckReleaseMs = v["duckrel"];
    return p;
}

// deterministic test signal: plucks, a stereo sweep, silence, a hot saw (clipping), quiet noise with clicks
struct Source
{
    unsigned s = 12345u;
    double fs;
    explicit Source (double rate) : fs (rate) {}
    float rnd() { s = s * 1664525u + 1013904223u; return (float) ((int) (s >> 8) - (1 << 23)) / (float) (1 << 23); }
    void get (long n, float& l, float& r)
    {
        const double t = (double) n / fs, seg = std::fmod (t, 3.0);
        if (seg < 0.5)
        {
            const double tp = std::fmod (seg, 0.125);
            const float e = (float) std::exp (-tp * 60.0) * 0.25f;
            l = e * rnd(); r = e * rnd() * 0.7f;
        }
        else if (seg < 1.0)
        {
            const double u = (seg - 0.5) / 0.5, f = 50.0 * std::pow (300.0, u);
            const double ph = 2.0 * 3.141592653589793 * 50.0 * 0.5 * (std::pow (300.0, u) - 1.0) / std::log (300.0);
            l = (float) (0.5 * std::sin (ph)); r = (float) (0.5 * std::sin (ph * 1.01 + 0.3)); (void) f;
        }
        else if (seg < 1.5) { l = r = 0.f; }
        else if (seg < 2.0)
        {
            const double ph = std::fmod (seg * 110.0, 1.0);
            l = r = (float) (2.0 * (ph - 0.5));
        }
        else
        {
            l = 0.01f * rnd(); r = 0.01f * rnd();
            if (std::fmod (seg, 0.25) < 1.0 / fs) { l += 0.8f; r -= 0.6f; }
        }
    }
};

static bool same (float a, float b) { uint32_t x, y; std::memcpy (&x, &a, 4); std::memcpy (&y, &b, 4); return x == y; }

struct Result { long mismatches = 0; double maxDiff = 0.0; long first = -1; };

static Result runCase (const delay::FactoryPreset& fp, int mode, double fs, int block, bool automate, int seconds = 3)
{
    auto ref = std::make_unique<delay_ref::Engine>();
    auto opt = std::make_unique<delay::Engine>();
    ref->prepare (fs); opt->prepare (fs);
    ValueMap v = presetValues (fp);
    Source src (fs);
    Result res;
    const long total = (long) (seconds * fs);
    long n = 0; int blk = 0;
    while (n < total)
    {
        if (automate && n > total / 3)
        {   // move the dials a little every block (glides, crossfades, filter changes, rate glides)
            const float ph = (float) blk * 0.037f;
            v["a_factor"] = 0.5f + 0.45f * std::sin (ph);
            v["b_factor"] = 0.5f + 0.45f * std::cos (ph * 1.3f);
            v["a_filter"] = 9.5f * std::sin (ph * 0.7f);
            v["b_modint"] = 5.f + 5.f * std::sin (ph * 0.9f);
            v["a_modfreq"] = 5.f + 5.f * std::sin (ph * 0.4f);
            v["a_feedback"] = 9.f * std::sin (ph * 0.3f);
            if (blk % 97 == 0) v["a_range"] = (float) ((blk / 97) % delay::kNumRanges);
            if (blk % 151 == 0) v["routing"] = (float) ((blk / 151) % 4);
            if (blk % 173 == 0) v["modmode"] = (float) ((blk / 173) % 3);
            if (blk % 211 == 0) v["ratio"] = (float) ((blk / 211) % 3);
            if (blk % 199 == 0) v["duckamt"] = (float) ((blk / 199) % 2) * 80.f;
        }
        if (automate && blk == 600) { ref->reset(); opt->reset(); }   // what the Vintage / Modern switch does
        const auto pr = mapParams<delay_ref::Params> (v, mode, 120.0);
        const auto po = mapParams<delay::Params> (v, mode, 120.0);
        ref->setParams (pr); opt->setParams (po);
        const int m = (int) std::min<long> (block, total - n);
        for (int i = 0; i < m; ++i, ++n)
        {
            float l, r; src.get (n, l, r);
            float rl, rr, ol, orr;
            ref->process (l, r, rl, rr);
            opt->process (l, r, ol, orr);
            const auto& mr = ref->meters(); const auto& mo = opt->meters();
            const bool ok = same (rl, ol) && same (rr, orr) && same (mr.inPeak[0], mo.inPeak[0]) && same (mr.inPeak[1], mo.inPeak[1])
                            && same (mr.lfo[0], mo.lfo[0]) && same (mr.lfo[1], mo.lfo[1]) && same (mr.duck, mo.duck);
            if (! ok)
            {
                if (res.first < 0) res.first = n;
                ++res.mismatches;
                res.maxDiff = std::max ({ res.maxDiff, (double) std::fabs (rl - ol), (double) std::fabs (rr - orr) });
            }
        }
        ++blk;
    }
    return res;
}

template <class E, class P>
static double bench (const delay::FactoryPreset& fp, int mode, double fs, double seconds)
{
    auto e = std::make_unique<E>();
    e->prepare (fs);
    ValueMap v = presetValues (fp);
    const auto p = mapParams<P> (v, mode, 120.0);
    Source src (fs);
    const long total = (long) (seconds * fs);
    std::vector<float> inL ((size_t) total), inR ((size_t) total);
    for (long n = 0; n < total; ++n) src.get (n, inL[(size_t) n], inR[(size_t) n]);
    float acc = 0.f;
    const auto t0 = std::chrono::steady_clock::now();
    for (long n = 0; n < total; n += 512)
    {
        e->setParams (p);
        const long m = std::min<long> (512, total - n);
        for (long i = n; i < n + m; ++i) { float l, r; e->process (inL[(size_t) i], inR[(size_t) i], l, r); acc += l + r; }
    }
    const auto t1 = std::chrono::steady_clock::now();
    if (acc == 12345.f) std::printf (" ");
    return std::chrono::duration<double, std::nano> (t1 - t0).count() / (double) total;   // ns per stereo sample frame
}

int main (int argc, char** argv)
{
    const bool benchOnly = argc > 1 && std::string (argv[1]) == "bench";
    if (argc > 1 && std::string (argv[1]) == "quantall")
    {
        const auto& q = delay::quantiser12();
        long bad = 0;
        for (uint64_t b = 0; b <= 0xffffffffull; ++b)
        {
            const uint32_t bb = (uint32_t) b; float x; std::memcpy (&x, &bb, 4);
            if (std::isnan (x)) continue;
            const float r = delay::quantise (x, 12), o = q (x);
            if (! same (r, o)) ++bad;
        }
        std::printf ("quantiser: table exact = %d, %ld of 2^32 bit patterns differ\n", (int) q.exact, bad);
        return bad ? 1 : 0;
    }
    if (argc > 1 && std::string (argv[1]) == "ftz")
    {   // flush denormals to zero, as the plugin does (juce::ScopedNoDenormals)
       #if defined(__SSE__)
        _mm_setcsr (_mm_getcsr() | 0x8040);
        std::printf ("FTZ/DAZ on\n");
       #endif
    }
    const auto& presets = delay::factoryPresets();
    int failed = 0, cases = 0;
    if (! benchOnly)
    {
        for (double fs : { 44100.0, 48000.0, 96000.0 })
            for (int mode : { 0, 1 })
                for (size_t i = 0; i < presets.size(); ++i)
                    for (bool aut : { false, true })
                    {
                        const int block = aut ? 61 : 256;
                        const auto r = runCase (presets[i], mode, fs, block, aut);
                        ++cases;
                        if (r.mismatches)
                        {
                            ++failed;
                            std::printf ("DIFF  %-26s %s %6.0f Hz %s: %ld samples differ (first at %ld), max %.3g (%.1f dBFS)\n",
                                         presets[i].name.c_str(), mode ? "Modern " : "Vintage", fs, aut ? "automated" : "static   ",
                                         r.mismatches, r.first, r.maxDiff, 20.0 * std::log10 (r.maxDiff + 1e-30));
                        }
                    }
        std::printf ("%d of %d cases bit-identical\n", cases - failed, cases);
    }
    // benchmark: average over all presets, 48 kHz
    for (int mode : { 0, 1 })
    {
        double tr = 0, to = 0;
        for (auto& fp : presets)
        {
            tr += bench<delay_ref::Engine, delay_ref::Params> (fp, mode, 48000.0, 2.0);
            to += bench<delay::Engine, delay::Params> (fp, mode, 48000.0, 2.0);
        }
        tr /= (double) presets.size(); to /= (double) presets.size();
        std::printf ("%s: reference %.1f ns/frame (%.2f %% of a core at 48 kHz), optimised %.1f ns/frame (%.2f %%), %.2fx\n",
                     mode ? "Modern " : "Vintage", tr, tr * 48000.0 * 1e-7, to, to * 48000.0 * 1e-7, tr / to);
    }
    return failed ? 1 : 0;
}

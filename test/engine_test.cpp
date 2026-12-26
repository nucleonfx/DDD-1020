// engine_test.cpp - behaviour checks of the DDD-1020 engine. No JUCE needed:
//   g++ -std=c++17 -O2 -o engine_test test/engine_test.cpp && ./engine_test
#include "../Source/DelayEngine.h"
#include "../Source/DialMapping.h"
#include "../Source/Presets.h"
#include <cstdio>
#include <functional>
#include <map>
#include <set>
#include <utility>

using namespace delay;

namespace
{
constexpr double kRate = 48000.0, kTwoPi = 6.283185307179586;
constexpr float kLevel = 0.05f;              // test level: below the clip level of the memory
int checks = 0, failures = 0;

void check (bool ok, const char* what)
{
    ++checks;
    if (! ok) ++failures;
    std::printf ("%s %s\n", ok ? "ok:  " : "FAIL:", what);
}
bool near (double value, double target, double tolerance) { return std::fabs (value - target) <= tolerance; }
double dB (double gain) { return 20.0 * std::log10 (gain + 1e-30); }

struct Stereo { std::vector<float> l, r; };
using Signal = std::function<float (int)>;

Signal click (float level) { return [level] (int i) { return i == 0 ? level : 0.f; }; }
Signal tone (double hz, double level) { return [hz, level] (int i) { return (float) (level * std::sin (kTwoPi * hz * i / kRate)); }; }
Signal silence() { return [] (int) { return 0.f; }; }

Stereo run (const Params& p, int length, const Signal& left, const Signal& right)
{
    Engine e;
    e.prepare (kRate);
    e.setParams (p);
    Stereo out { std::vector<float> ((size_t) length), std::vector<float> ((size_t) length) };
    for (int i = 0; i < length; ++i) e.process (left (i), right (i), out.l[(size_t) i], out.r[(size_t) i]);
    return out;
}
Stereo run (const Params& p, int length, const Signal& both) { return run (p, length, both, both); }

// both units: 128 ms, one echo, effect only
Params plain()
{
    Params p;
    for (auto* u : { &p.a, &p.b }) { u->direct = 0.f; u->effect = 1.f; u->feedback = 0.f; u->delayMs = 128.f; }
    return p;
}
void route (Params& p, int routing) { p.routing = routing; defaultTaps (routing, p.tapL, p.tapR, p.tapC); }

int loudest (const std::vector<float>& v, int from = 0, int to = -1)
{
    int best = from;
    for (int i = from; i < (to < 0 ? (int) v.size() : to); ++i)
        if (std::fabs (v[(size_t) i]) > std::fabs (v[(size_t) best])) best = i;
    return best;
}
float peakNear (const std::vector<float>& v, int at, int width = 24)
{
    float m = 0.f;
    for (int i = std::max (0, at - width); i <= std::min ((int) v.size() - 1, at + width); ++i) m = std::max (m, std::fabs (v[(size_t) i]));
    return m;
}
double rms (const std::vector<float>& v, int from, int to)
{
    double s = 0;
    for (int i = from; i < to; ++i) s += (double) v[(size_t) i] * v[(size_t) i];
    return std::sqrt (s / (to - from));
}
// level of unit A's echo against the input, in dB
double toneGain (Params p, double hz, double level = kLevel)
{
    p.a.delayMs = 0.5f;
    return dB (rms (run (p, 48000, tone (hz, level)).l, 24000, 48000) / (level / std::sqrt (2.0)));
}
// everything that is not the tone (noise and distortion), in dB relative to the tone
double residual (Params p, double level)
{
    const auto y = run (p, 96000, tone (1000.0, level)).l;
    double c = 0, s = 0, rest = 0, all = 0;
    for (int i = 48000; i < 96000; ++i) { c += y[(size_t) i] * std::cos (kTwoPi * i / 48.0) / 24000; s += y[(size_t) i] * std::sin (kTwoPi * i / 48.0) / 24000; }
    for (int i = 48000; i < 96000; ++i)
    {
        const double d = y[(size_t) i] - c * std::cos (kTwoPi * i / 48.0) - s * std::sin (kTwoPi * i / 48.0);
        rest += d * d;
        all += (double) y[(size_t) i] * y[(size_t) i];
    }
    return 10.0 * std::log10 (rest / all + 1e-30);
}
// loss of a short 1 kHz burst on its way through the delay, in dB
double burstLoss (float level, int samples)
{
    Params p = plain();
    p.a.delayMs = 8.f;
    p.tapL = TapADirect;
    p.tapR = TapAEffect;
    const auto out = run (p, 24000, [=] (int i)
    {
        const int k = i - 4800;
        if (k < 0 || k >= samples) return 0.f;
        return (float) (level * 0.5 * (1.0 - std::cos (kTwoPi * k / samples)) * std::sin (kTwoPi * k / 48.0));
    });
    return dB (peakNear (out.r, 5584, 800) / peakNear (out.l, 5000, 800));
}
// shortest and longest delay (ms) during the LFO cycle, 128 ms range, measured with clicks
std::pair<double, double> modulationWindow (float factorDial, float intensity)
{
    Params p = plain();
    p.a.delayMs = msFromRange (3, factorDial);
    p.a.clockFactor = clockFactorFor (p.a.delayMs, 3);
    p.a.modAmount = modAmountFromDial (intensity);
    p.a.modRateHz = 0.5f;
    constexpr int period = 7200, length = 8 * 48000;
    const auto out = run (p, length, [] (int i) { return i % period == 0 ? 0.05f : 0.f; }).l;
    double lo = 1e9, hi = 0;
    for (int at = period * 14; at < length - period; at += period)
    {
        const double ms = (loudest (out, at + 20, at + period) - at) / 48.0;
        lo = std::min (lo, ms);
        hi = std::max (hi, ms);
    }
    return { lo, hi };
}

//==============================================================================
void delayTimes()
{
    for (auto [ms, samples] : { std::pair<float, int> { 0.5f, 24 }, { 77.3f, 3710 }, { 128.f, 6144 }, { 1024.f, 49152 }, { 4000.f, 192000 }, { 9000.f, 192000 } })
    {
        Params p = plain();
        p.a.delayMs = ms;
        check (near (loudest (run (p, 200000, click (kLevel)).l), samples, 4), "delay time is right (0.5, 77.3, 128, 1024 and 4000 ms; longer is limited to 4000)");
    }
}

void routings()
{
    Params p = plain();
    p.b.delayMs = 32.f;
    auto out = run (p, 24000, click (kLevel));
    check (near (loudest (out.l), 6144, 4) && near (loudest (out.r), 1536, 4), "Parallel: A left, B right");
    out = run (p, 24000, click (kLevel), silence());
    check (peakNear (out.l, 6144) > 0.05f * kLevel && peakNear (out.r, 1536) < 0.001f * kLevel, "Parallel: a stereo source stays stereo");

    route (p, Serial);
    out = run (p, 24000, click (kLevel));
    const int k = loudest (out.l);
    check (near (k, 6144 + 1536, 10) && out.l[(size_t) k] > 0.f && near (out.r[(size_t) k], -out.l[(size_t) k], 0.02 * kLevel), "Serial: A then B; -Mix is +Mix inverted");
    check (peakNear (run (p, 24000, click (kLevel), silence()).l, 7680) > 0.02f * kLevel, "Serial: a left-only source feeds the chain");

    p = plain();
    route (p, CrossFeedback);
    p.a.feedback = p.b.feedback = 0.7f;
    out = run (p, 24000, click (kLevel));
    const float first = peakNear (out.l, 6144);
    check (first > 0.05f * kLevel && peakNear (out.r, 6144) < 0.02f * first, "Cross FB: A sounds first, B is silent");
    check (peakNear (out.r, 12288) > 0.2f * first && peakNear (out.l, 12288) < 0.02f * first, "Cross FB: B answers one delay later: ping-pong");

    p = plain();
    route (p, OpenFeedback);
    p.b.delayMs = 32.f;
    p.a.feedback = 0.5f;
    out = run (p, 24000, click (kLevel));
    const float echo = peakNear (out.r, 6144);
    check (out.l[(size_t) loudest (out.l, 6000, 6300)] < 0.f && out.r[(size_t) loudest (out.r, 6000, 6300)] > 0.f, "Open FB: A -Mix left, A +Mix right");
    check (peakNear (out.r, 12288) < 0.1f * echo && peakNear (out.r, 13824) > 0.1f * echo, "Open FB: repeats after A + B, not after A");
}

void outputTaps()
{
    Params p = plain();
    p.tapL = p.tapR = TapOff;
    auto out = run (p, 12000, click (kLevel));
    check (out.l[0] == 0.f && peakNear (out.l, 6144) == 0.f, "Off is silent");
    p.tapC = TapADirect;
    out = run (p, 100, click (kLevel));
    check (near (out.l[0], kLevel * 0.7071, 0.001) && out.l[0] == out.r[0], "Centre: both sides at -3 dB, independent of the Direct knob");
}

void loopsStayBounded()
{
    const auto burst = [] (int i) { return i < 4800 ? 0.4f : 0.f; };
    for (int routing : { CrossFeedback, OpenFeedback })
    {
        Params p = plain();
        route (p, routing);
        p.a.delayMs = 100.f;
        p.b.delayMs = 130.f;
        p.a.feedback = p.b.feedback = 1.1f;
        if (routing == OpenFeedback) { p.b.direct = 1.f; p.b.feedback = 0.f; }
        const auto out = run (p, 60 * 48000, burst);
        check (rms (out.l, 50 * 48000, 60 * 48000) < 1e-3, "Cross FB and Open FB at 110 %: the loop gain is capped, the tail dies away");
    }
    Params p = plain();
    p.a.feedback = 1.1f;
    p.a.delayMs = 8.f;
    const auto y = run (p, 5 * 48000, burst).l;
    check (std::fabs (y[(size_t) loudest (y)]) <= 1.0001f, "110 % feedback of one unit stays below full scale");
    p.a.feedback = 0.9f;
    p.a.delayMs = 20.f;
    const auto dc = run (p, 3 * 48000, [] (int) { return kLevel; }).l;
    double mean = 0;
    for (int i = 2 * 48000; i < 3 * 48000; ++i) mean += dc[(size_t) i] / 48000.0;
    check (std::fabs (mean) < 0.03 * kLevel, "DC does not build up in the loop");
}

void ducker()
{
    auto level = [] (float amount, int routing, int from, int to)
    {
        Params p = plain();
        route (p, routing);
        p.a.delayMs = p.b.delayMs = 50.f;
        p.duckAmount = amount;
        p.duckThreshDb = -60.f;
        p.duckReleaseMs = 50.f;
        return rms (run (p, 48000, [] (int i) { return i < 24000 ? kLevel * (float) std::sin (0.0576 * i) : 0.f; }).l, from, to);
    };
    check (level (1.f, Parallel, 12000, 24000) < 0.05 * level (0.f, Parallel, 12000, 24000), "Ducker at 100 %: echoes are gone while playing");
    check (near (level (0.5f, Parallel, 12000, 24000) / level (0.f, Parallel, 12000, 24000), 0.5, 0.06), "Ducker at 50 %: half level");
    check (near (level (0.5f, Serial, 12000, 24000) / level (0.f, Serial, 12000, 24000), 0.5, 0.06), "Serial: A's echoes are ducked once, not twice");
}

void meters()
{
    Engine e;
    e.prepare (kRate);
    Params p = plain();
    p.b.modRateHz = 2.f;
    e.setParams (p);
    float lo = 1.f, hi = -1.f, l, r;
    for (int i = 0; i < 48000; ++i)
    {
        const float x = tone (440.0, kLevel) (i);
        e.process (x, x, l, r);
        lo = std::min (lo, e.meters().lfo[1]);
        hi = std::max (hi, e.meters().lfo[1]);
    }
    check (near (dB (e.meters().inPeak[0] / kLevel), 0.0, 0.5), "Input meter reads digital full scale");
    check (lo < -0.99f && hi > 0.99f, "LFO lamp swings from -1 to +1");
}

void dials()
{
    check (near (factorFromDial (0.f), 0.25, 1e-6) && near (factorFromDial (0.5f), 0.5, 1e-6) && near (factorFromDial (1.f), 1.0, 1e-6), "FACTOR: x0.25, x0.5 in the middle, x1");
    bool fits = true;
    for (float ms : { 0.5f, 0.9f, 2.f, 3.3f, 8.f, 25.f, 64.f, 128.f, 250.f, 700.f, 1024.f })
    {
        int range = 0;
        float dial = 0.f;
        rangeFromMs (ms, 3, range, dial);
        fits = fits && near (msFromRange (range, dial), ms, 0.01 * ms);
    }
    check (fits, "every time from 0.5 to 1024 ms has a range and factor");
    check (levelGain (0.f) == 0.f && near (levelGain (7.f), 1.0, 1e-6) && near (dB (levelGain (10.f)), 12.0, 0.01), "LEVEL: 0 = off, 7 = unity, 10 = +12 dB");
    check (feedbackFromDial (0.f) == 0.f && near (feedbackFromDial (10.f), 1.1, 1e-5) && near (feedbackFromDial (-10.f), -1.1, 1e-5), "FEEDBACK: 110 % at both ends");
    bool rising = true;
    for (float v = 0.f; v < 9.95f; v += 0.05f) rising = rising && modRateFromDial (v + 0.05f) >= modRateFromDial (v) && feedbackFromDial (v + 0.05f) >= feedbackFromDial (v);
    check (rising, "FREQUENCY and FEEDBACK rise over the whole dial");
    check (near (modRateFromDial (0.f), 0.036, 0.002) && near (modRateFromDial (4.f), 0.99, 0.05) && near (modRateFromDial (8.f), 4.75, 0.1), "FREQUENCY: 0.036 Hz at 0, 1 Hz at 4, 4.8 Hz at 8");
}

void tempo()
{
    int note = -1;
    check (near (resolveDelayMs (4, 0.75f, true, 120.0, &note), 375.0, 0.01) && note == noteFromName ("1/8."), "Sync: snaps to the nearest note in the range");
    check (near (resolveDelayMs (1, 0.5f, true, 120.0, &note), 4.0, 0.01) && note == -1, "Sync: stays free if no note fits");
    check (noteFromName ("1/8d") == noteFromName ("1/8.") && noteFromName ("1/7") == -1, "note names are recognised");
    check (near (ratioDelayMs (250.f, 1), 375.0, 0.01) && near (ratioDelayMs (100.f, 2), 161.8, 0.01), "B follows A at x1.5 or x1.618");
    TapTempo t;
    check (t.tap (1000.0) < 0.f && near (t.tap (1500.0), 500.0, 0.01), "Tap: two taps give a time");
    t.tap (2000.0);
    t.tap (2520.0);
    check (near (t.tap (3040.0), 510.0, 1.0) && t.tap (9000.0) < 0.f, "Tap: averages, and starts again after a pause");
}

void presets()
{
    const auto& list = factoryPresets();
    int original = 0;
    bool finite = true, loudness = true;
    std::set<std::string> names;
    for (const auto& preset : list)
    {
        names.insert (preset.name);
        original += isOriginalPreset (preset.name) ? 1 : 0;
        std::map<std::string, float> v { { "modmode", 0.f }, { "ratio", 0.f }, { "duckamt", 0.f }, { "duckthr", -30.f }, { "duckrel", 300.f }, { "routing", 0.f } };
        for (const char* u : { "a_", "b_" })
            for (auto [id, value] : { std::pair<const char*, float> { "level", 7.f }, { "range", 3.f }, { "factor", 0.5f }, { "sync", 0.f }, { "feedback", 3.f },
                                      { "filter", 0.f }, { "modint", 0.f }, { "modfreq", 3.f }, { "direct", 10.f }, { "effect", 5.f } })
                v[std::string (u) + id] = value;
        for (const auto& x : preset.values) v[x.id] = x.value;
        Params p;
        route (p, (int) v["routing"]);
        if (v.count ("tapl") > 0) { p.tapL = (int) v["tapl"]; p.tapR = (int) v["tapr"]; p.tapC = (int) v["tapc"]; }
        p.modMode = (int) v["modmode"];
        p.duckAmount = v["duckamt"] * 0.01f;
        p.duckThreshDb = v["duckthr"];
        p.duckReleaseMs = v["duckrel"];
        for (auto [u, id] : { std::pair<UnitParams*, std::string> { &p.a, "a_" }, { &p.b, "b_" } })
        {
            u->inputGain = levelGain (v[id + "level"]);
            u->delayMs = resolveDelayMs ((int) v[id + "range"], v[id + "factor"], v[id + "sync"] > 0.5f, 120.0);
            u->clockFactor = clockFactorFor (u->delayMs, (int) v[id + "range"]);
            u->feedback = feedbackFromDial (v[id + "feedback"]);
            u->filter = v[id + "filter"] * 0.1f;
            u->modAmount = modAmountFromDial (v[id + "modint"]);
            u->modRateHz = modRateFromDial (v[id + "modfreq"]);
            u->direct = v[id + "direct"] * 0.1f;
            u->effect = v[id + "effect"] * 0.1f;
        }
        if (v["ratio"] > 0.f) p.b.delayMs = ratioDelayMs (p.a.delayMs, (int) v["ratio"]);

        unsigned seed = 12345;
        double in = 0, out = 0;
        const auto y = run (p, 8 * 48000, [&seed, &in] (int i)       // called twice per sample (left, right): the same noise for both
        {
            static float held = 0.f;
            static int last = -1;
            if (i != last) { seed = seed * 1664525u + 1013904223u; held = i < 24000 ? ((float) (seed >> 8) / 16777216.f - 0.5f) * 0.6f : 0.f; last = i; in += held * held; }
            return held;
        });
        for (size_t i = 0; i < y.l.size(); ++i)
        {
            finite = finite && std::fabs (y.l[i]) <= 1.0001f && std::fabs (y.r[i]) <= 1.0001f;     // also false for NaN
            if (i < 24000) out += 0.5 * (y.l[i] * y.l[i] + y.r[i] * y.r[i]);
        }
        const double gain = 10.0 * std::log10 (out / in);
        loudness = loudness && gain < 6.0 && gain > -9.0;
    }
    check (list.size() == 23 && names.size() == list.size() && original == 9, "23 presets with their own names, nine of them from the manual");
    check (list[(size_t) startupPresetIndex()].name == "Initial", "the plugin starts on Initial");
    check (finite, "every preset stays finite and below full scale");
    check (loudness, "every preset plays within +6 / -9 dB of the input");
}

//==============================================================================
// What was measured on the hardware
void measuredCharacter()
{
    struct Row { float dial; double low, mid, high; };      // echo / direct in dB at 100 Hz, 1 kHz, 10 kHz
    double worst = 0;
    for (const auto& row : { Row { -10.f, -18.6, -5.5, -3.5 }, { -6.f, -17.9, -5.9, -4.1 }, { -4.f, -14.6, -7.3, -6.4 }, { -2.f, -9.4, -6.8, -7.8 }, { 2.f, -2.5, -2.7, -6.5 },
                             { 4.f, -4.7, -5.7, -11.4 }, { 6.f, -5.1, -6.6, -15.6 }, { 8.f, -3.0, -4.5, -22.7 }, { 10.f, -2.6, -4.0, -22.5 } })
    {
        Params p = plain();
        p.a.filter = row.dial * 0.1f;
        worst = std::max ({ worst, std::fabs (toneGain (p, 100) - row.low), std::fabs (toneGain (p, 1000) - row.mid), std::fabs (toneGain (p, 10000) - row.high) });
    }
    check (worst < 1.0, "FILTER: the nine measured positions within 1 dB");

    Params p = plain();
    const double ref = toneGain (p, 1000);
    check (near (toneGain (p, 36) - ref, -1.7, 0.8) && near (toneGain (p, 8000) - ref, -2.9, 1.0) && toneGain (p, 18000) - ref < -12.0, "bandwidth at x1: -1.7 dB at 36 Hz, -3 dB at 8 kHz, cutoff near 16 kHz");
    p.a.clockFactor = 0.25f;
    check (near (toneGain (p, 8000) - toneGain (p, 1000), -1.8, 1.0) && toneGain (p, 12000) - toneGain (p, 1000) > -1.5, "bandwidth at x0.25 is wider");

    const double loud = burstLoss (0.094f, 48), quiet = burstLoss (0.013f, 48);
    check (loud < -7.0 && loud > -12.5 && quiet > loud + 2.0 && quiet < -2.0 && std::fabs (burstLoss (0.094f, 960)) < 1.0, "1 ms bursts lose 8 to 11 dB, less when quiet; 20 ms bursts pass");

    p = plain();
    p.a.delayMs = 10.f;
    const double noise = residual (p, 0.057);
    check (noise > -52.0 && noise < -40.0, "noise follows the signal at about -45 dB");
    const double idle = dB (rms (run (p, 48000, silence()).l, 0, 48000));
    check (near (idle, -115.0, 2.2), "idle noise is about -115 dBFS");
    const auto hot = run (p, 48000, tone (1000.0, 0.9)).l;
    check (near (dB (std::fabs (hot[(size_t) loudest (hot, 24000)])), -14.7, 0.7), "the memory clips at about -14.5 dBFS");

    check (near (feedbackFromDial (4.f), 0.40, 0.03) && near (feedbackFromDial (6.f), 0.78, 0.03) && near (feedbackFromDial (-6.f), -0.78, 0.03), "FEEDBACK follows the measured S-curve");
    check (near (modRateFromDial (10.f), 8.0, 1e-4), "the LFO stops at 8 Hz");
}

void modulation()
{
    const auto x1 = modulationWindow (1.f, 5.f), quarter = modulationWindow (0.f, 5.f), full = modulationWindow (0.5f, 10.f), off = modulationWindow (0.f, 0.f);
    check (near (x1.first, 73, 12) && near (x1.second, 127, 14) && near (quarter.first, 34, 8) && near (quarter.second, 72, 12), "INTENSITY 5: the measured delay windows at x1 and x0.25");
    check (full.first < 45 && near (full.second, 125, 15), "INTENSITY 10 sweeps nearly the whole 4:1 range");
    check (near (off.first, 32, 1) && near (off.second, 32, 1), "INTENSITY 0: no modulation");
}

void quantiserTable()
{
    const auto& q = quantiser12();
    long wrong = 0;
    for (uint64_t bits = 0; bits <= 0xffffffffull; bits += 977)
    {
        const uint32_t b = (uint32_t) bits;
        float x, y;
        std::memcpy (&x, &b, 4);
        if (std::isnan (x)) continue;
        y = quantise (x);
        const float z = q (x);
        if (std::memcmp (&y, &z, 4) != 0) ++wrong;
    }
    check (q.exact && wrong == 0, "the lookup quantiser equals the formula (4.4 million values)");
}
} // namespace

int main()
{
    for (auto* test : { delayTimes, routings, outputTaps, loopsStayBounded, ducker, meters, dials, tempo, presets, measuredCharacter, modulation, quantiserTable }) test();
    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}

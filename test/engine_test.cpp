// engine_test.cpp - behaviour checks of the DDD-1020 engine. No JUCE needed. Run it from the root of the repository:
//   g++ -std=c++17 -O2 -o engine_test test/engine_test.cpp && ./engine_test
#include "../Source/DelayEngine.h"
#include "../Source/DialMapping.h"
#include "../Source/Presets.h"
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <cstdio>
#include <cstring>
#include <vector>
using namespace delay;
static int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { std::printf("FAIL: %s\n", msg); ++fails; } else std::printf("ok:   %s\n", msg); } while (0)
static const double fs = 48000.0;

static Params base()
{
    Params p; p.mode = Modern;   // the clean path: structural tests (times, routings, loops) are about the wiring, not the character
    for (auto* u : { &p.a, &p.b }) { u->direct = 0; u->effect = 1; u->feedback = 0; u->delayMs = 128; }
    return p;
}
static void route (Params& p, int r) { p.routing = r; defaultTaps (r, p.tapL, p.tapR, p.tapC); }
// largest magnitude within +/-24 samples of k (the 16 kHz memory bandwidth smears a one-sample click slightly)
static float pk (const std::vector<float>& v, int k, int w = 24)
{
    float m = 0; for (int i = std::max (0, k - w); i < std::min ((int) v.size(), k + w + 1); ++i) m = std::max (m, std::fabs (v[i]));
    return m;
}
static std::vector<float> impulse (Engine& e, int n, float amp = 0.5f, bool right = false)
{
    std::vector<float> o (n);
    for (int i = 0; i < n; ++i) { float l, r, in = i == 0 ? amp : 0.f; e.process (in, in, l, r); o[i] = right ? r : l; }
    return o;
}
static int peak (const std::vector<float>& v, int from = 0, int to = -1)
{
    if (to < 0) to = (int) v.size();
    int k = from;
    for (int i = from; i < to; ++i) if (std::fabs (v[i]) > std::fabs (v[k])) k = i;
    return k;
}
static double sineGainDb (Params p, float hz, float amp = 0.5f)
{
    if (p.mode == Vintage) amp *= 0.1f;   // Vintage clips at -14.5 dBFS
    Engine e; e.prepare (fs); p.a.delayMs = p.b.delayMs = 0.5f; e.setParams (p);
    double s = 0; int cnt = 0;
    for (int i = 0; i < 48000; ++i) { float x = amp * std::sin (6.2831853f * hz * i / 48000.f); float l, r; e.process (x, x, l, r); if (i > 24000) { s += l * l; cnt++; } }
    return 20.0 * std::log10 (std::sqrt (s / cnt) / (amp * 0.7071));
}
// delay-time swing of the effect (peak-to-peak, ms) from the instantaneous phase of a 300 Hz tone (complex demodulation); delay and LFO as given
static double swingMs (Params p, double lfoHz)
{
    Engine e; e.prepare (fs); p.a.delayMs = 33.5f; p.a.modRateHz = (float) lfoHz; p.a.direct = 0; p.a.effect = 1; p.tapL = TapAEffect; e.setParams (p);
    const double f0 = 300.0, w = 6.283185307179586 * f0 / fs, a = std::exp (-6.283185307179586 * 200.0 / fs);
    const int N = (int) (fs * 10);
    double yi[4] = {}, yq[4] = {}, xi[4] = {}, xq[4] = {}, last = 0, mn = 1e9, mx = -1e9;
    const double per = 1000.0 / f0;
    for (int i = 0; i < N; ++i)
    {
        const double x = 0.2 * std::sin (w * i); float l, r; e.process ((float) x, (float) x, l, r);
        const double c = std::cos (w * i), s = std::sin (w * i);
        double ai = l * c, aq = -l * s, bi = x * c, bq = -x * s;
        for (int k = 0; k < 4; ++k) { yi[k] += (1 - a) * (ai - yi[k]); yq[k] += (1 - a) * (aq - yq[k]); xi[k] += (1 - a) * (bi - xi[k]); xq[k] += (1 - a) * (bq - xq[k]); ai = yi[k]; aq = yq[k]; bi = xi[k]; bq = xq[k]; }
        if (i < 24000) continue;
        const double re = yi[3] * xi[3] + yq[3] * xq[3], im = yq[3] * xi[3] - yi[3] * xq[3];
        double d = -std::atan2 (im, re) / (6.283185307179586 * f0) * 1000.0;          // delay in ms modulo one period
        while (d - last > per / 2) d -= per; while (d - last < -per / 2) d += per; last = d;
        if (i > fs * 4) { mn = std::min (mn, d); mx = std::max (mx, d); }
    }
    return mx - mn;
}

int main()
{
    const int N = 96000;
    { Engine e; e.prepare (fs); Params p = base(); p.a.delayMs = 128; p.b.delayMs = 32; e.setParams (p);
      auto L = impulse (e, N); e.reset(); e.setParams (p); auto R = impulse (e, N, 0.5f, true);
      CHECK (std::abs (peak (L) - 6144) <= 3, "Parallel A: 128 ms = 6144 samples @48k");
      CHECK (std::abs (peak (R) - 1536) <= 3, "Parallel B: 32 ms = 1536 samples"); }
    { Engine e; e.prepare (fs); Params p = base(); p.a.delayMs = 1024; e.setParams (p);
      CHECK (std::abs (peak (impulse (e, N)) - 49152) <= 3, "Delay time 1024 ms (maximum)"); }
    { Engine e; e.prepare (fs); Params p = base(); p.a.delayMs = 0.5f; e.setParams (p);
      CHECK (std::abs (peak (impulse (e, 2000)) - 24) <= 3, "Delay time 0.5 ms (minimum)"); }
    { Engine e; e.prepare (fs); Params p = base(); p.a.delayMs = 77.3f; e.setParams (p);
      CHECK (std::abs (peak (impulse (e, N)) - 3710) <= 3, "Delay time continuous: 77.3 ms ~ 3710 samples"); }
    { Engine e; e.prepare (fs); Params p = base(); p.a.feedback = 0.5f; e.setParams (p);
      auto L = impulse (e, N);
      const float e1 = pk (L, 6144), e2 = pk (L, 12288), e3 = pk (L, 18432);
      CHECK (std::fabs (e2 / e1 - 0.5f) < 0.1f && std::fabs (e3 / e2 - 0.5f) < 0.1f, "Feedback +50%: each repeat is half the one before");
      e.reset(); p.a.feedback = -0.5f; e.setParams (p); L = impulse (e, N);
      CHECK (L[peak (L, 11000, 13500)] < -0.1f && L[peak (L, 17000, 19800)] > 0.04f, "Feedback -50%: echoes alternate in polarity"); }
    { Engine e; e.prepare (fs); Params p = base(); route (p, Serial); p.b.delayMs = 32; e.setParams (p);
      std::vector<float> L (N), R (N);
      for (int i = 0; i < N; ++i) { float in = i == 0 ? 0.5f : 0.f; e.process (in, in, L[i], R[i]); }
      int k = peak (L);
      CHECK (std::abs (k - (6144 + 1536)) <= 8, "Serial: 128 ms + 32 ms = 160 ms");
      CHECK (L[k] > 0.15f && R[k] < -0.15f, "Serial: +Mix positive, -Mix inverted"); }
    { Engine e; e.prepare (fs); Params p = base(); route (p, CrossFeedback); p.a.feedback = p.b.feedback = 0.7f; e.setParams (p);
      std::vector<float> L (N), R (N);
      for (int i = 0; i < N; ++i) { float in = i == 0 ? 0.5f : 0.f; e.process (in, in, L[i], R[i]); }
      const float c1 = pk (L, 6144);
      CHECK (c1 > 0.3f && pk (R, 6144) < 0.01f, "Cross FB: A echoes first (left), B is silent at that time");
      CHECK (std::fabs (pk (R, 12288) / c1 - 0.7f) < 0.12f, "Cross FB: B repeats A's echo one delay later (right, x B feedback)");
      CHECK (std::fabs (pk (L, 18432) / c1 - 0.49f) < 0.12f && pk (L, 12288) < 0.01f, "Cross FB: A hears B's echo, not its own -> true ping-pong");
      Engine e2; e2.prepare (fs); p.a.direct = p.b.direct = 1.f; p.a.effect = p.b.effect = 0.f; e2.setParams (p);
      float l0 = 0, r0 = 0; e2.process (0.5f, 0.5f, l0, r0);
      CHECK (std::fabs (l0 - 0.5f) < 0.02f && std::fabs (r0 - 0.5f) < 0.02f, "Cross FB: dry signal still reaches both channels (centred)"); }
    { Engine e; e.prepare (fs); Params p = base(); e.setParams (p);   // Parallel: stereo stays stereo
      std::vector<float> L (N), R (N);
      for (int i = 0; i < N; ++i) { float in = i == 0 ? 0.5f : 0.f; e.process (in, 0.f, L[i], R[i]); }
      CHECK (pk (L, 6144) > 0.3f && peak (R) == 0 && R[peak (R)] == 0.f, "Auto input, Parallel: a left-only source stays on the left");
      Engine e2; e2.prepare (fs); route (p, Serial); p.b.delayMs = 32; e2.setParams (p);
      for (int i = 0; i < N; ++i) { float in = i == 0 ? 0.5f : 0.f; e2.process (in, 0.f, L[i], R[i]); }
      CHECK (std::fabs (L[peak (L)]) > 0.1f, "Auto input, Serial: a left-only source still feeds the chain (mono sum)");
      Engine e3; e3.prepare (fs); p = base(); e3.setParams (p);
      for (int i = 0; i < N; ++i) { float in = i == 0 ? 0.5f : 0.f; e3.process (in, in, L[i], R[i]); }
      CHECK (pk (L, 6144) > 0.3f && pk (R, 6144) > 0.3f, "Auto input: a mono / dual-mono source feeds both units"); }
    { Engine e; e.prepare (fs); Params p = base(); p.a.feedback = 1.1f; p.a.delayMs = 8; p.a.direct = 1; e.setParams (p);
      float mx = 0; bool ok = true;
      for (int i = 0; i < 48000 * 5; ++i) { float l, r; e.process (i < 100 ? 0.8f : 0.f, 0.f, l, r); if (! std::isfinite (l)) ok = false; mx = std::max (mx, std::fabs (l)); }
      CHECK (ok && mx <= 1.0001f, "110% feedback self-oscillates but stays <= 1.0 and finite"); }
    { Engine e; e.prepare (fs); Params p = base(); p.a.delayMs = 128; p.a.modAmount = 0.5f; p.a.modRateHz = 2.f; e.setParams (p);
      std::vector<float> out (48000 * 4); int minD = 1 << 30, maxD = 0;
      for (int i = 0; i < (int) out.size(); ++i) { float in = (i % 4800 == 0 && i < 48000 * 3) ? 0.5f : 0.f; float l, r; e.process (in, in, l, r); out[i] = l; }
      for (int s = 0; s < 48000 * 3; s += 4800) { int d = peak (out, s + 1, std::min ((int) out.size(), s + 12000)) - s; minD = std::min (minD, d); maxD = std::max (maxD, d); }
      std::printf ("      delay swing %d..%d samples (nominal 6144)\n", minD, maxD);
      CHECK (maxD > 6144 * 1.28 && minD < 6144 * 0.78, "Modulation swings delay time widely (+/-35 % at full intensity)"); }
    { auto run = [&] (int mode) { Engine e; e.prepare (fs); Params p = base(); p.a.delayMs = p.b.delayMs = 8; p.a.modAmount = 0.45f; p.a.modRateHz = 3; p.b = p.a; p.modMode = mode; e.setParams (p);
        double diff = 0; for (int i = 0; i < 24000; ++i) { float x = 0.5f * std::sin (i * 0.05f), l, r; e.process (x, x, l, r); if (i > 12000) diff += std::fabs (l - r); } return diff; };
      CHECK (run (InPhase) < 1e-3, "In-phase mode: A and B identical");
      CHECK (run (OutPhase) > 5.0, "Out-of-phase mode: A and B differ"); }
    { double s8 = 0, s12 = 0, s16 = 0, s24 = 0, n8 = 0, n12 = 0, n16 = 0, n24 = 0;
      for (int i = 0; i < 48000; ++i) { float x = 0.3f * std::sin (6.2831853f * 440.f * i / 48000.f);
        auto acc = [&] (int b, double& s, double& n) { float y = quantise (x, b); s += x * x; n += (y - x) * (y - x); };
        acc (8, s8, n8); acc (12, s12, n12); acc (16, s16, n16); acc (24, s24, n24); }
      double a = 10 * std::log10 (s8 / n8), b = 10 * std::log10 (s12 / n12), c = 10 * std::log10 (s16 / n16), d = 10 * std::log10 (s24 / n24);
      std::printf ("      companded SNR @ -10 dBFS: 8-bit %.1f | 12-bit %.1f | 16-bit %.1f | 24-bit %.1f dB\n", a, b, c, d);
      CHECK (a > 30 && a < 45 && b > 55 && c > 80 && d > 110 && a < b && b < c && c < d, "Bit depth 8/12/16/24: SNR rises with depth");
      Engine e; e.prepare (fs); Params p = base(); p.mode = Vintage; p.a.delayMs = 0.5f; e.setParams (p);
      float pk = 0; for (int i = 0; i < 4800; ++i) { float x = 0.05f * std::sin (6.2831853f * 440.f * i / 48000.f), l, r; e.process (x, x, l, r); if (i > 2400) pk = std::max (pk, std::fabs (l)); }
      CHECK (pk > 0.047f && pk < 0.053f, "Vintage (12-bit companded) path passes a tone (-26 dBFS) at unity gain"); }
    { auto run = [&] (float amount) { Engine e; e.prepare (fs); Params p = base(); p.a.delayMs = 200; p.duckAmount = amount; p.duckThreshDb = -40; p.duckReleaseMs = 50; e.setParams (p);
        std::vector<float> o (48000);
        for (int i = 0; i < 48000; ++i) { float x = i < 19200 ? 0.5f * std::sin (6.2831853f * 440.f * i / 48000.f) : 0.f, l, r; e.process (x, x, l, r); o[i] = l; } return o; };
      auto off = run (0.f), on = run (1.f);
      auto rms = [] (const std::vector<float>& v, int a, int b) { double s = 0; for (int i = a; i < b; ++i) s += v[i] * v[i]; return std::sqrt (s / (b - a)); };
      double during = rms (on, 12000, 18500) / rms (off, 12000, 18500), after = rms (on, 26880, 28560) / rms (off, 26880, 28560);
      std::printf ("      ducker: level while playing = %.3f, after release = %.3f (relative to no ducking)\n", during, after);
      CHECK (during < 0.05, "Ducker: delay level pulled down while input is playing");
      CHECK (after > 0.85, "Ducker: delay level recovers after the input stops");
      auto half = run (0.5f); double h = rms (half, 12000, 18500) / rms (off, 12000, 18500);
      CHECK (h > 0.4 && h < 0.6, "Ducker: amount 50% gives about half level"); }

    { Engine e; e.prepare (fs); Params p = base(); p.a.delayMs = 4000; e.setParams (p);
      auto L = impulse (e, 200000);
      CHECK (std::abs (peak (L) - 192000) <= 1, "Delay time 4000 ms (tempo-sync maximum)");
      e.reset(); p.a.delayMs = 9000; e.setParams (p);
      CHECK (std::abs (peak (impulse (e, 200000)) - 192000) <= 1, "Delay times above 4000 ms are clamped"); }
    { double s6 = 0, n6 = 0, s8 = 0, n8 = 0;
      for (int i = 0; i < 48000; ++i) { float x = 0.3f * std::sin (6.2831853f * 440.f * i / 48000.f);
        float y6 = quantise (x, 6), y8 = quantise (x, 8); s6 += x * x; n6 += (y6 - x) * (y6 - x); s8 += x * x; n8 += (y8 - x) * (y8 - x); }
      double a = 10 * std::log10 (s6 / n6), b = 10 * std::log10 (s8 / n8);
      std::printf ("      companded SNR @ -10 dBFS: 6-bit %.1f dB | 8-bit %.1f dB\n", a, b);
      CHECK (a > 18 && a < 32 && a < b, "6-bit companded: about 25 dB SNR (very lo-fi)"); }
    { auto goertzel = [] (const std::vector<float>& x, int from, int to, double hz) {
          const double w = 6.283185307 * hz / 48000.0, co = 2 * std::cos (w); double s1 = 0, s2 = 0;
          for (int i = from; i < to; ++i) { double s = x[i] + co * s1 - s2; s2 = s1; s1 = s; }
          return std::sqrt (s1 * s1 + s2 * s2 - co * s1 * s2) * 2.0 / (to - from); };
      auto run = [&] (float clockHz, float hz) { Engine e; e.prepare (fs); Params p = base(); p.a.delayMs = 0.5f; p.clockHz = clockHz; e.setParams (p);
          std::vector<float> o (48000);
          for (int i = 0; i < 48000; ++i) { float x = 0.5f * std::sin (6.2831853f * hz * i / 48000.f), l, r; e.process (x, x, l, r); o[i] = l; } return o; };
      auto pass = run (8000.f, 1000.f);
      double g1k = goertzel (pass, 24000, 48000, 1000);
      CHECK (g1k > 0.44, "Clock 8 kHz: 1 kHz tone passes almost unchanged");
      auto host = run (0.f, 7000.f), clk = run (8000.f, 7000.f);
      double aliasHost = goertzel (host, 24000, 48000, 1000), aliasClk = goertzel (clk, 24000, 48000, 1000);
      double direct7k = goertzel (clk, 24000, 48000, 7000);
      std::printf ("      7 kHz input: 1 kHz alias product = %.4f at 8 kHz clock vs %.5f at host rate; 7 kHz itself = %.4f\n", aliasClk, aliasHost, direct7k);
      CHECK (aliasClk > 0.05 && aliasHost < 0.005, "Clock 8 kHz: 7 kHz folds down to 1 kHz (aliasing), host rate does not");
      CHECK (direct7k < 0.05, "Clock 8 kHz: content above the converter bandwidth is strongly attenuated");
      double g3_8 = goertzel (run (8000.f, 3000.f), 24000, 48000, 3000), g3_4 = goertzel (run (4000.f, 3000.f), 24000, 48000, 3000);
      std::printf ("      3 kHz tone level: %.3f at 8 kHz clock, %.3f at 4 kHz clock\n", g3_8, g3_4);
      CHECK (g3_4 < g3_8 * 0.5, "Clock 4 kHz is much duller than 8 kHz (3 kHz tone)"); }
    { Engine e; e.prepare (fs); Params p = base(); p.clockHz = 100000.f; p.a.delayMs = 0.5f; e.setParams (p);
      float pk = 0; for (int i = 0; i < 4800; ++i) { float x = 0.3f * std::sin (6.2831853f * 440.f * i / 48000.f), l, r; e.process (x, x, l, r); if (i > 2400) pk = std::max (pk, std::fabs (l)); }
      CHECK (pk > 0.29f && pk < 0.31f, "Clock above host rate is ignored (clean passthrough)"); }
    { Engine e; e.prepare (fs); Params p = base(); p.duckAmount = 0.8f; p.duckThreshDb = -40; p.duckReleaseMs = 100; p.b.modAmount = 1; p.b.modRateHz = 2; e.setParams (p);
      float mnLfo = 1, mxLfo = -1, peakA = 0, duckPlay = 0;
      for (int i = 0; i < 48000; ++i) { float x = 0.4f * std::sin (6.2831853f * 440.f * i / 48000.f), l, r; e.process (x, x, l, r);
        if (i > 24000) { peakA = std::max (peakA, e.meters().inPeak[0]); duckPlay = std::max (duckPlay, e.meters().duck); }
        mnLfo = std::min (mnLfo, e.meters().lfo[1]); mxLfo = std::max (mxLfo, e.meters().lfo[1]); }
      for (int i = 0; i < 48000; ++i) { float l, r; e.process (0, 0, l, r); }
      std::printf ("      meters: input peak %.3f, duck %.2f while playing, %.3f after silence, LFO %.2f..%.2f\n", peakA, duckPlay, e.meters().duck, mnLfo, mxLfo);
      CHECK (std::fabs (peakA - 0.4f) < 0.03f, "Meter: input peak tracks the signal level");
      CHECK (duckPlay > 0.7f && e.meters().duck < 0.05f, "Meter: duck reduction rises while playing, returns to 0");
      CHECK (mnLfo < -0.95f && mxLfo > 0.95f, "Meter: LFO value swings -1..+1"); }
    { // range selector x factor dial (manual p.6-7)
      CHECK (kNumRanges == 6 && kRangeMs[0] == 2.f && kRangeMs[3] == 128.f && kRangeMs[5] == 1024.f, "Range selector: 2, 8, 32, 128, 512, 1024 ms");
      CHECK (std::fabs (factorFromDial (0.f) - 0.25f) < 1e-6f && std::fabs (factorFromDial (0.5f) - 0.5f) < 1e-6f && std::fabs (factorFromDial (1.f) - 1.f) < 1e-6f,
             "Factor dial: x0.25 ... x1 with x0.5 exactly in the middle");
      CHECK (std::fabs (msFromRange (3, 1.f) - 128.f) < 1e-3f && std::fabs (msFromRange (3, 0.f) - 32.f) < 1e-3f && std::fabs (msFromRange (5, 0.5f) - 512.f) < 1e-2f,
             "Delay = range x factor (128 ms range spans 32 .. 128 ms)");
      CHECK (msFromRange (0, 0.f) >= kMinDelayMs, "Shortest delay is 0.5 ms");
      int r; float d; bool ok = true;
      for (float ms : { 0.5f, 0.9f, 2.f, 3.3f, 8.f, 25.f, 64.f, 100.f, 128.f, 250.f, 400.f, 700.f, 1024.f }) { rangeFromMs (ms, 3, r, d); if (std::fabs (msFromRange (r, d) - std::max (ms, 0.5f)) > 0.01f * ms) ok = false; }
      CHECK (ok, "rangeFromMs: range + factor reproduce any time from 0.5 to 1024 ms");
      rangeFromMs (100.f, 3, r, d); CHECK (r == 3, "rangeFromMs keeps the current range when the time fits it");
      rangeFromMs (250.f, 3, r, d); CHECK (r == 4, "rangeFromMs moves to the next range when it does not");
      CHECK (std::fabs (levelGain (7.f) - 1.f) < 1e-6f && levelGain (0.f) == 0.f && levelGain (10.f) > 3.9f && levelGain (1.f) < 0.07f, "Level knob: 0 = off, 7 = unity, 10 = +12 dB");
      CHECK (std::fabs (feedbackFromDial (10.f) - 1.1f) < 1e-6f && std::fabs (feedbackFromDial (-10.f) + 1.1f) < 1e-6f && feedbackFromDial (0.f) == 0.f, "Feedback dial: -10..+10 = -110..+110 % at the ends");
      CHECK (std::fabs (modRateFromDial (0.f) - 0.036f) < 0.002f && std::fabs (modRateFromDial (10.f, true) - 8.f) < 1e-4f && std::fabs (modRateFromDial (10.f, false) - 10.03f) < 0.1f, "Frequency dial: 0.036 Hz at 0, Vintage ceiling 8 Hz, Modern about 10 Hz at 10");
      CHECK (modAmountFromDial (0.f) == 0.f && std::fabs (modAmountFromDial (10.f) - 1.f) < 1e-6f && std::fabs (modAmountFromDial (5.f) - 0.5f) < 1e-6f, "Intensity dial: 0 .. 1"); }
    { // tempo sync: the range picks the band, the factor dial snaps to a note inside it
      CHECK (std::fabs (msFromNote (8, 120.0) - 500.f) < 0.01f && std::fabs (msFromNote (5, 120.0) - 250.f) < 0.01f && std::fabs (msFromNote (7, 120.0) - 375.f) < 0.01f, "Tempo: 1/4, 1/8 and dotted 1/8 at 120 BPM = 500, 250, 375 ms");
      CHECK (std::fabs (msFromNote (6, 90.0) - 444.44f) < 0.05f, "Tempo: 1/4 triplet at 90 BPM = 444.4 ms");
      bool sorted = true; for (int i = 1; i < kNumNotes; ++i) if (kNoteBeats[i] <= kNoteBeats[i - 1]) sorted = false;
      CHECK (sorted, "Note table is sorted ascending");
      CHECK (std::string (kNoteNames[7]) == "1/8." && noteFromName ("1/8.") == 7 && noteFromName ("1/8d") == 7 && noteFromName ("1/16T") == 1 && noteFromName ("1/7") == -1, "Note names parse (dotted, triplet)");
      int note = -1;
      float ms = resolveDelayMs (4, 0.75f, true, 120.0, &note);   // 512 ms band = 128 .. 512 ms: dial near 0.75 is about 363 ms
      CHECK (note == 7 && std::fabs (ms - 375.f) < 0.01f, "Sync: 512 ms range at 120 BPM, dial about 360 ms -> dotted 1/8 (375 ms)");
      ms = resolveDelayMs (4, 1.f, true, 120.0, &note); CHECK (note == 8 && std::fabs (ms - 500.f) < 0.01f, "Sync: dial fully up -> 1/4 (500 ms, just inside the band)");
      ms = resolveDelayMs (4, 0.f, true, 120.0, &note); CHECK (note == 3 && std::fabs (ms - 166.67f) < 0.1f, "Sync: dial fully down -> the shortest note inside the band (1/8T = 166.7 ms; 1/16 = 125 ms is just outside 128..512)");
      ms = resolveDelayMs (1, 0.5f, true, 120.0, &note); CHECK (note == -1 && std::fabs (ms - msFromRange (1, 0.5f)) < 1e-4f, "Sync: no note fits the 8 ms band -> the delay stays free");
      ms = resolveDelayMs (4, 0.75f, false, 120.0, &note); CHECK (note == -1 && std::fabs (ms - msFromRange (4, 0.75f)) < 1e-4f, "Sync off: plain range x factor");
      for (int rg = 0; rg < kNumRanges; ++rg) for (double bpm : { 60.0, 90.0, 120.0, 174.0 })
          for (float x = 0.f; x <= 1.001f; x += 0.1f) { int n; float m = resolveDelayMs (rg, x, true, bpm, &n); if (n >= 0 && (m < kRangeMs[rg] * 0.249f || m > kRangeMs[rg] * 1.002f)) sorted = false; }
      CHECK (sorted, "Sync: a snapped note always lies inside the range band");
      CHECK (kRatioValue[0] == 0.f && std::fabs (ratioFor (1) - 1.5f) < 1e-6f && std::fabs (ratioFor (2) - 1.618034f) < 1e-6f, "Ratio keys: off, dotted (x1.5), golden (x1.618)");
      CHECK (std::fabs (ratioDelayMs (250.f, 1) - 375.f) < 0.01f && std::fabs (ratioDelayMs (1024.f, 2) - 1656.9f) < 0.5f && ratioDelayMs (0.5f, 1) >= kMinDelayMs, "B = A x ratio"); }
    { TapTempo t;
      CHECK (t.tap (1000.0) < 0.f, "Tap: first tap gives no tempo yet");
      CHECK (std::fabs (t.tap (1500.0) - 500.f) < 0.01f, "Tap: two taps 500 ms apart = 500 ms");
      t.tap (2000.0); t.tap (2520.0);
      CHECK (std::fabs (t.tap (3040.0) - 510.f) < 1.f, "Tap: averages the recent intervals");
      CHECK (t.tap (3045.0) > 0.f && std::fabs (t.tap (3045.0) - 510.f) < 1.f, "Tap: double triggers (<60 ms) are ignored");
      CHECK (t.tap (9000.0) < 0.f, "Tap: a pause over 2 s starts a new measurement");
      CHECK (std::fabs (t.tap (9400.0) - 400.f) < 0.01f, "Tap: new measurement works"); }

    { // ducker is global: it pulls down the effect of BOTH units, and the dry signal is untouched
      auto run = [&] (float amount, double& eL, double& eR) { Engine e; e.prepare (fs); Params p = base();
          p.a.direct = 1.f; p.a.effect = 0.f; p.b.direct = 0.f; p.b.effect = 1.f; p.a.delayMs = p.b.delayMs = 5; p.duckAmount = amount; p.duckThreshDb = -40; p.duckReleaseMs = 50; e.setParams (p);
          eL = eR = 0; for (int i = 0; i < 9600; ++i) { float x = 0.5f * std::sin (6.2831853f * 440.f * i / 48000.f), l, r; e.process (x, x, l, r); if (i > 4800) { eL += l * l; eR += r * r; } } };
      double l0, r0, l1, r1; run (0.f, l0, r0); run (1.f, l1, r1);
      CHECK (std::fabs (l1 - l0) / l0 < 1e-3 && r1 < 0.01 * r0, "Ducker is global: B's effect is ducked too, A's dry signal is untouched"); }
    { // loop protection: worst-case Cross FB settings must decay (no drone)
      auto tail = [&] (Params p) { Engine e; e.prepare (fs); e.setParams (p); float mx = 0; bool ok = true;
          for (int i = 0; i < 48000 * 60; ++i) { float x = i < 4800 ? 0.4f : 0.f, l, r; e.process (x, x, l, r); if (! std::isfinite (l)) ok = false;
              if (i > 48000 * 50) mx = std::max ({ mx, std::fabs (l), std::fabs (r) }); }
          return ok ? mx : 99.f; };
      Params p = base(); route (p, CrossFeedback); p.a.delayMs = 100; p.b.delayMs = 130; p.a.feedback = p.b.feedback = 1.1f; p.a.effect = p.b.effect = 1.f;
      float t1 = tail (p);
      std::printf ("      worst-case tail after 50 s: cross %.2g\n", t1);
      CHECK (t1 < 1e-3f, "Cross FB at 110% / 110%: loop gain is capped, the tail dies away");
      }
    { // in-loop DC blocker: a DC offset must not build up in a feedback loop
      Engine e; e.prepare (fs); Params p = base(); p.a.feedback = 0.9f; p.a.delayMs = 20; e.setParams (p);
      double mean = 0; int n = 0;
      for (int i = 0; i < 48000 * 3; ++i) { float l, r; e.process (0.3f, 0.f, l, r); if (i > 48000 * 2) { mean += l; ++n; } }
      CHECK (std::fabs (mean / n) < 0.01, "DC offset is removed inside the feedback loop"); }
    { // ---------- measured filter shapes (Vintage) and the linear Modern filter ----------
      struct Row { int v; double lo, mid, hi; };   // unit: EFF/DIR dB at 100 Hz / 1 kHz / 10 kHz (filter dial, Factor x1)
      const Row rows[] = { { -10, -18.6, -5.5, -3.5 }, { -6, -17.9, -5.9, -4.1 }, { -4, -14.6, -7.3, -6.4 }, { -2, -9.4, -6.8, -7.8 },
                           { 2, -2.5, -2.7, -6.5 }, { 4, -4.7, -5.7, -11.4 }, { 6, -5.1, -6.6, -15.6 }, { 8, -3.0, -4.5, -22.7 }, { 10, -2.6, -4.0, -22.5 } };
      double worst = 0;
      for (auto& r : rows)
      {
          Params p = base(); p.mode = Vintage; p.a.clockFactor = 1.f; p.a.filter = r.v * 0.1f;
          worst = std::max ({ worst, std::fabs (sineGainDb (p, 100) - r.lo), std::fabs (sineGainDb (p, 1000) - r.mid), std::fabs (sineGainDb (p, 10000) - r.hi) });
      }
      std::printf ("      Vintage filter vs the unit's nine measured positions: worst error %.2f dB\n", worst);
      CHECK (worst < 1.0, "Vintage filter reproduces the measured dial positions within 1 dB (100 Hz / 1 kHz / 10 kHz)");
      Params p = base(); p.mode = Vintage; p.a.filter = 0.8f; double h8 = sineGainDb (p, 10000); p.a.filter = 1.f; double h10 = sineGainDb (p, 10000);
      CHECK (std::fabs (h8 - h10) < 1.0, "Vintage filter: the high cut is fully developed by +8 (as on the unit)");
      p = base(); p.mode = Modern; p.a.filter = 0.5f; double m5 = sineGainDb (p, 10000), m5lo = sineGainDb (p, 100); p.a.filter = 1.f; double m10 = sineGainDb (p, 10000), m10lo = sineGainDb (p, 100);
      p.a.filter = 0.8f; double m8 = sineGainDb (p, 10000);
      std::printf ("      Modern high cut: 10 kHz %.1f / %.1f / %.1f dB at +5 / +8 / +10\n", m5, m8, m10);
      CHECK (m5 < -7.5 && m5 > -11.5 && m10 < m8 - 1.5 && m10 < -16.0 && std::fabs (m5lo) < 0.5 && std::fabs (m10lo) < 0.5, "Modern filter: linear in dB all the way to +10, lows untouched, no loss");
      p = base(); p.mode = Modern; p.a.filter = -1.f; double lo = sineGainDb (p, 100), hi = sineGainDb (p, 10000);
      CHECK (lo < -17.0 && std::fabs (hi) < 0.3, "Modern filter: left = low cut, highs untouched");
      p = base(); p.b.filter = 1.f; CHECK (std::fabs (sineGainDb (p, 10000)) < 0.3, "Filter is per unit (A unaffected by B's filter)"); }
    { // ---------- effect-path bandwidth ----------
      auto rel = [&] (float cf, float hz) { Params p = base(); p.mode = Vintage; p.a.clockFactor = cf; return sineGainDb (p, hz) - sineGainDb (p, 1000); };
      std::printf ("      Vintage bandwidth x1: 36 Hz %.1f, 8 kHz %.1f, 16 kHz %.1f, 18 kHz %.1f dB; x0.25: 8 kHz %.1f, 12 kHz %.1f dB\n",
                   rel (1.f, 36), rel (1.f, 8000), rel (1.f, 16000), rel (1.f, 18000), rel (0.25f, 8000), rel (0.25f, 12000));
      CHECK (std::fabs (rel (1.f, 36) + 1.7) < 0.8 && std::fabs (rel (1.f, 8000) + 2.9) < 1.0 && rel (1.f, 18000) < -12.f && rel (1.f, 18000) > -19.f, "Vintage bandwidth (Factor x1): -1.7 dB at 36 Hz, -3 dB shelf at 8 kHz, cutoff near 16 kHz");
      CHECK (std::fabs (rel (0.25f, 8000) + 1.8) < 1.0 && rel (0.25f, 12000) > -1.5, "Vintage bandwidth: the shelf is shallower at Factor x0.25 (about -2 dB at 8 kHz, open again by 12 kHz)");
      Params p = base(); p.mode = Modern;
      CHECK (std::fabs (sineGainDb (p, 16000)) < 0.3 && std::fabs (sineGainDb (p, 10000)) < 0.3 && std::fabs (sineGainDb (p, 100)) < 0.3, "Modern bandwidth: flat (no shelf, no 16 kHz cutoff)"); }
    { // ---------- Vintage memory character ----------
      auto burstLossDb = [&] (int mode, float amp, int samples) {
          Engine e; e.prepare (fs); Params p = base(); p.mode = mode; p.a.delayMs = 8; p.a.direct = 1; p.a.effect = 1; p.tapL = TapADirect; p.tapR = TapAEffect; e.setParams (p);
          std::vector<float> D (24000), E (24000);
          for (int i = 0; i < 24000; ++i) { float x = 0.f; if (i >= 4800 && i < 4800 + samples) { const float ph = (float) (i - 4800) / samples; x = amp * 0.5f * (1.f - std::cos (6.2831853f * ph)) * std::sin (6.2831853f * 1000.f * (i - 4800) / 48000.f); }
              float l, r; e.process (x, x, l, r); D[i] = l; E[i] = r; }
          return 20.0 * std::log10 (pk (E, 5200 + 384, 800) / pk (D, 5000, 800)); };
      const double l1 = burstLossDb (Vintage, 0.094f, 48), l1q = burstLossDb (Vintage, 0.013f, 48), l20 = burstLossDb (Vintage, 0.094f, 960), m1 = burstLossDb (Modern, 0.5f, 48);
      std::printf ("      burst loss EFF-DIR: 1 ms %.1f dB (loud) / %.1f dB (quiet), 20 ms %.1f dB, Modern 1 ms %.1f dB\n", l1, l1q, l20, m1);
      CHECK (l1 < -7.0 && l1 > -12.5 && l1q > l1 + 2.0 && l1q < -2.0 && std::fabs (l20) < 1.0, "Vintage: soft transient attack (1 ms bursts lose 8-11 dB when loud, less when quiet, 20 ms bursts pass)");
      CHECK (std::fabs (m1) < 1.0, "Modern: transients pass unchanged");
      auto residualDb = [&] (int mode, float amp) {
          Engine e; e.prepare (fs); Params p = base(); p.mode = mode; p.a.delayMs = 10; p.a.direct = 0; p.a.effect = 1; p.tapL = TapAEffect; e.setParams (p);
          const int N = 96000; std::vector<double> y (N); double s = 0;
          for (int i = 0; i < N; ++i) { float x = (float) (amp * std::sin (6.283185307179586 * 1000.0 * i / 48000.0)), l, r; e.process (x, x, l, r); y[i] = l; }
          double sc = 0, ss = 0, sy = 0; for (int i = 48000; i < N; ++i) { sc += y[i] * std::cos (6.283185307179586 * 1000.0 * i / 48000.0); ss += y[i] * std::sin (6.283185307179586 * 1000.0 * i / 48000.0); }
          const double n = N - 48000, a = 2.0 * sc / n, b = 2.0 * ss / n; double res = 0;
          for (int i = 48000; i < N; ++i) { const double d = y[i] - a * std::cos (6.283185307179586 * 1000.0 * i / 48000.0) - b * std::sin (6.283185307179586 * 1000.0 * i / 48000.0); res += d * d; sy += y[i] * y[i]; }
          (void) s; return 10.0 * std::log10 (res / sy); };
      const double rv = residualDb (Vintage, 0.057f), rm = residualDb (Modern, 0.3f);
      std::printf ("      residual (noise + distortion) re the tone: Vintage %.1f dB, Modern %.1f dB\n", rv, rm);
      CHECK (rv > -52.0 && rv < -40.0, "Vintage: signal-proportional noise about -45 dB below the signal (measured on the unit)");
      CHECK (rm < -100.0, "Modern: transparent (no noise, no compander artefacts)");
      Engine e; e.prepare (fs); Params p = base(); p.mode = Vintage; p.a.effect = 1; p.tapL = TapAEffect; e.setParams (p);
      double idle = 0; for (int i = 0; i < 48000; ++i) { float l, r; e.process (0.f, 0.f, l, r); idle += l * l; }
      std::printf ("      idle noise %.1f dBFS\n", 10.0 * std::log10 (idle / 48000 + 1e-30));
      CHECK (std::sqrt (idle / 48000) > 1.4e-6 && std::sqrt (idle / 48000) < 2.3e-6, "Vintage: idle noise about -115 dBFS (-97 dB re the clip peak at -17.9 dBFS, measured on the unit)");
      Engine e2; e2.prepare (fs); p.mode = Modern; e2.setParams (p); idle = 0; for (int i = 0; i < 48000; ++i) { float l, r; e2.process (0.f, 0.f, l, r); idle += l * l; }
      CHECK (idle == 0.0, "Modern: digital silence stays silent"); }
    { // ---------- modulation from the circuit model ----------
      // LFO rate: the circuit model (R29 37.4 k, a = 3.47). Vintage soft ceiling at 8 Hz.
      CHECK (std::fabs (modRateFromDial (4.f) - 0.99f) < 0.05f && std::fabs (modRateFromDial (8.f) - 4.75f) < 0.1f && std::fabs (modRateFromDial (9.4f, false) - 7.96f) < 0.1f,
             "Frequency taper (circuit model): 1.0 Hz at dial 4, 4.8 Hz at 8, 8.0 Hz at 9.4");
      bool mono = true, bounded = true; for (float v = 0.f; v < 9.99f; v += 0.05f) { if (modRateFromDial (v + 0.05f) < modRateFromDial (v) || modRateFromDial (v + 0.05f, false) < modRateFromDial (v, false)) mono = false; if (modRateFromDial (v) > 8.0001f) bounded = false; }
      CHECK (mono && bounded, "Frequency taper: monotonic in both modes, Vintage never above 8 Hz");
      CHECK (std::fabs (modRateFromDial (9.f, true) - modRateFromDial (9.f, false)) < 0.2f && std::fabs (modRateFromDial (3.f, true) - modRateFromDial (3.f, false)) < 1e-4f, "Frequency taper: Vintage and Modern agree below the knee");
      CHECK (std::fabs (modDialFromRate (modRateFromDial (6.f)) - 6.f) < 0.01f, "Frequency taper: the preset helper inverts it");
      // delay window against INTENSITY and FACTOR (Vintage = control-voltage crossfade, Modern = symmetric): measured with a sweep of the swing
      auto window = [&] (int mode, float factorDial, float inten) {   // returns {min, max} delay in ms over one LFO period, 128 ms range
          Engine e; e.prepare (fs); Params p = base(); p.mode = mode; const float ms = msFromRange (3, factorDial);
          p.a.delayMs = ms; p.a.clockFactor = clockFactorFor (ms, 3); p.a.modAmount = inten * 0.1f; p.a.modRateHz = 0.5f; p.a.direct = 0; p.a.effect = 1; p.tapL = TapAEffect; e.setParams (p);
          const int N = 48000 * 8; std::vector<float> out (N); int per = 7200;
          for (int i = 0; i < N; ++i) { float in = (i % per == 0) ? 0.05f : 0.f, l, r; e.process (in, in, l, r); out[i] = l; }
          double mn = 1e9, mx = 0; for (int s0 = per * 14; s0 < N - per; s0 += per) { const int d = peak (out, s0 + 20, std::min (N, s0 + per)) - s0; if (d > 0) { mn = std::min (mn, (double) d); mx = std::max (mx, (double) d); } }
          return std::pair<double, double> { mn / 48.0, mx / 48.0 }; };
      const auto w5x1 = window (Vintage, 1.f, 5.f), w5q = window (Vintage, 0.f, 5.f), w10 = window (Vintage, 0.5f, 10.f);
      std::printf ("      Vintage windows: int5 x1 %.0f..%.0f ms (data 73..127), int5 x0.25 %.0f..%.0f (34..72), int10 x0.5 %.0f..%.0f (34..125)\n", w5x1.first, w5x1.second, w5q.first, w5q.second, w10.first, w10.second);
      CHECK (std::fabs (w5x1.first - 73) < 12 && std::fabs (w5x1.second - 127) < 14 && std::fabs (w5q.first - 34) < 8 && std::fabs (w5q.second - 72) < 12, "Vintage window: INTENSITY 5 at x1 and x0.25 follows the measured delay windows");
      CHECK (w10.first < 45 && w10.second > 110 && w10.second < 140, "Vintage window: INTENSITY 10 sweeps nearly the whole 4:1 range whatever FACTOR is");
      const auto mw = window (Modern, 0.5f, 5.f);
      std::printf ("      Modern int5 at 64 ms: %.0f..%.0f ms\n", mw.first, mw.second);
      CHECK (std::fabs (std::sqrt (mw.first * mw.second) - 64.0) < 5.0, "Modern window: symmetric in log-time around the set delay (geometric mean = knob)");
      { const auto v = window (Vintage, 0.f, 0.f); CHECK (std::fabs (v.first - 32) < 1.0 && std::fabs (v.second - 32) < 1.0, "Intensity 0: no modulation"); }
      // depth against LFO rate: Vintage rolls off with the 6.6 Hz pole (C10 across R21), Modern does not
      { Params p = base(); p.mode = Vintage; p.a.modAmount = 0.3f; const double v1 = swingMs (p, 0.5), v6 = swingMs (p, 6.63), v8 = swingMs (p, 8.0);
        p.mode = Modern; const double m1 = swingMs (p, 0.5), m8 = swingMs (p, 8.0);
        std::printf ("      swing p2p: Vintage %.1f / %.1f / %.1f ms at 0.5 / 6.6 / 8 Hz, Modern %.1f / %.1f\n", v1, v6, v8, m1, m8);
        CHECK (v6 / v1 > 0.60 && v6 / v1 < 0.80 && v8 < v6, "Vintage: depth falls with LFO rate (about -3 dB at 6.6 Hz, triangle shape considered)");
        CHECK (std::fabs (m8 / m1 - 1.0) < 0.05, "Modern: depth independent of the LFO rate"); }
      CHECK (std::fabs (feedbackFromDial (4.f) - 0.40f) < 0.03f && std::fabs (feedbackFromDial (6.f) - 0.78f) < 0.03f && std::fabs (feedbackFromDial (-6.f) + 0.78f) < 0.03f && std::fabs (feedbackFromDial (10.f) - 1.1f) < 1e-4f,
             "Vintage feedback taper: 0.40 at +4, 0.78 at +/-6, 110 % at 10 (measured S-curve)");
      mono = true; for (float v = 0.f; v < 9.99f; v += 0.1f) if (feedbackFromDial (v + 0.1f) < feedbackFromDial (v)) mono = false;
      CHECK (mono, "Vintage feedback taper rises monotonically");
      CHECK (std::fabs (feedbackFromDial (5.f, false) - 0.55f) < 1e-4f && std::fabs (feedbackFromDial (-10.f, false) + 1.1f) < 1e-4f, "Modern feedback taper: linear, 110 % per 10");
      { Engine e; e.prepare (fs); Params q = base(); q.mode = Vintage; q.a.feedback = feedbackFromDial (6.f); e.setParams (q);
        std::vector<float> L (48000);
        for (int i = 0; i < 48000; ++i) { float x = i < 2400 ? (float) (0.3 * std::sin (6.283185307179586 * 1000.0 * i / 48000.0)) : 0.f, l, r; e.process (x, x, l, r); L[i] = l; }
        auto rms = [&] (int from) { double s2 = 0; for (int i = from + 600; i < from + 1800; ++i) s2 += (double) L[i] * L[i]; return std::sqrt (s2 / 1200); };
        const double g1 = rms (6144 + 0) / rms (0 + 0 > 0 ? 0 : 1) , g2 = rms (12288) / rms (6144);
        (void) g1;
        std::printf ("      Vintage feedback +6: repeat ratio %.2f\n", g2);
        CHECK (std::fabs (g2 - 0.78) < 0.1, "Vintage feedback +6: each repeat of a tone burst is about 0.78 of the one before"); }
      CHECK (std::fabs (clockFactorFor (128.f, 3) - 1.f) < 1e-6f && std::fabs (clockFactorFor (32.f, 3) - 0.25f) < 1e-6f && std::fabs (clockFactorFor (400.f, 3) - 1.f) < 1e-6f, "Clock factor = delay / range, limited to 0.25 .. 1");
    }
    { // ---------- output taps ----------
      Params p = base(); p.a.direct = 1.f; p.a.effect = 1.f; p.tapL = TapAMixMinus; p.tapR = TapAMixPlus;
      Engine e; e.prepare (fs); e.setParams (p);
      std::vector<float> L (N), R (N);
      for (int i = 0; i < N; ++i) { float in = i == 0 ? 0.5f : 0.f; e.process (in, in, L[i], R[i]); }
      const int k = peak (R, 5000, 7500);
      CHECK (std::fabs (L[0] - 0.5f) < 0.02f && std::fabs (R[0] - 0.5f) < 0.02f, "Taps: A +Mix and A -Mix both carry the direct signal with the same sign");
      CHECK (R[k] > 0.15f && L[peak (L, 5000, 7500)] < -0.15f, "Taps: A -Mix carries the echo inverted, A +Mix upright (both from unit A)");
      p = base(); p.a.direct = 0.f; p.tapL = p.tapR = TapOff; p.tapC = TapADirect;   // centre tap: fixed-level DIR jack, ignores the Direct knob
      Engine e2; e2.prepare (fs); e2.setParams (p);
      float l0 = 0, r0 = 0; e2.process (0.5f, 0.5f, l0, r0);
      CHECK (std::fabs (l0 - 0.3536f) < 0.02f && std::fabs (r0 - 0.3536f) < 0.02f, "Taps: centre tap puts A Direct on both sides at -3 dB, independent of the Direct knob");
      p = base(); p.tapL = p.tapR = TapOff; Engine e3; e3.prepare (fs); e3.setParams (p);
      bool silent = true; for (int i = 0; i < 12000; ++i) { float l, r; e3.process (i == 0 ? 0.5f : 0.f, 0.f, l, r); if (l != 0.f || r != 0.f) silent = false; }
      CHECK (silent, "Taps: Off is silent"); }
    { // ---------- Open feedback loop (manual p.12) ----------
      Params p = base(); route (p, OpenFeedback); p.a.delayMs = 128; p.b.delayMs = 32; p.a.feedback = 0.5f; p.b.direct = 0.f; p.b.effect = 1.f;
      Engine e; e.prepare (fs); e.setParams (p);
      std::vector<float> L (N), R (N);
      for (int i = 0; i < N; ++i) { float in = i == 0 ? 0.5f : 0.f; e.process (in, in, L[i], R[i]); }
      const float f1 = pk (R, 6144);
      CHECK (f1 > 0.3f && L[peak (L, 5000, 7500)] < -0.3f, "Open FB: default taps are A -Mix (left, inverted) and A +Mix (right)");
      CHECK (pk (R, 12288) < 0.1f * f1, "Open FB: A's own feedback loop is cancelled (no repeat after one A delay)");
      CHECK (std::fabs (pk (R, 13824) / f1 - 0.5f) < 0.15f, "Open FB: repeat after A + B (128 + 32 ms) at A's feedback level");
      // loop protection (worst case: 110 % feedback, B at full level)
      p = base(); route (p, OpenFeedback); p.a.delayMs = 100; p.b.delayMs = 130; p.a.feedback = 1.1f; p.b.direct = 1.f; p.b.effect = 1.f;
      Engine e2; e2.prepare (fs); e2.setParams (p);
      float t = 0; bool ok = true;
      for (int i = 0; i < 48000 * 60; ++i)
      { float l, r; e2.process (i < 4800 ? 0.4f : 0.f, i < 4800 ? 0.4f : 0.f, l, r); if (! std::isfinite (l)) ok = false; if (i > 48000 * 50) t = std::max ({ t, std::fabs (l), std::fabs (r) }); }
      std::printf ("      worst-case tail after 50 s: open %.2g\n", t);
      CHECK (ok && t < 1e-3f, "Open FB at 110%: loop gain is capped, the tail dies away");
      // long loop: B at 1024 ms after A at 1024 ms repeats after about 2 s
      p = base(); route (p, OpenFeedback); p.a.delayMs = 1000; p.b.delayMs = 1000; p.a.feedback = 0.6f; p.b.direct = 0.f; p.b.effect = 1.f; p.tapL = p.tapR = TapBMixPlus;
      Engine e3; e3.prepare (fs); e3.setParams (p);
      std::vector<float> B (48000 * 6);
      for (int i = 0; i < (int) B.size(); ++i) { float l, r; e3.process (i == 0 ? 0.5f : 0.f, i == 0 ? 0.5f : 0.f, l, r); B[i] = l; }
      CHECK (std::abs (peak (B, 90000, 102000) - 96000) <= 10, "Open FB long loop: first B echo at A + B = 2 s");
    }
    { // ---------- factory presets ----------
      struct Spec { const char* id; float lo, hi, def; };
      std::vector<Spec> spec;
      const Spec unitSpec[] = { { "level", 0, 10, 7 }, { "range", 0, 5, 3 }, { "factor", 0, 1, 0.5f }, { "sync", 0, 1, 0 }, { "feedback", -10, 10, 3 },
          { "filter", -10, 10, 0 }, { "modint", 0, 10, 0 }, { "modfreq", 0, 10, 3 }, { "direct", 0, 10, 10 }, { "effect", 0, 10, 5 } };
      static std::vector<std::string> names;   // keeps the c_str() pointers alive
      names.reserve (64);
      for (const char* u : { "a_", "b_" }) for (auto& sp : unitSpec) { names.push_back (std::string (u) + sp.id); spec.push_back ({ nullptr, sp.lo, sp.hi, sp.def }); }
      std::map<std::string, Spec> table;
      { size_t k = 0; for (const char* u : { "a_", "b_" }) for (auto& sp : unitSpec) { table[std::string (u) + sp.id] = sp; ++k; } }
      const Spec globalSpec[] = { { "routing", 0, 3, 0 }, { "tapl", 0, 8, 1 }, { "tapr", 0, 8, 3 }, { "tapc", 0, 8, 0 }, { "modmode", 0, 2, 0 }, { "mode", 0, 1, 0 }, { "ratio", 0, 2, 0 },
          { "duckamt", 0, 100, 0 }, { "duckthr", -60, 0, -30 }, { "duckrel", 20, 2000, 300 } };
      for (auto& sp : globalSpec) table[sp.id] = sp;

      // 1) the parameter list in this test must match the plugin source exactly (guards against typos / drift)
      std::string path = std::string (__FILE__);  path = path.substr (0, path.find_last_of ("/\\")) + "/../Source/PluginProcessor.cpp";
      std::ifstream f (path); std::stringstream ss; ss << f.rdbuf(); const std::string src = ss.str();
      std::set<std::string> inSource;
      const std::regex rxUnit (R"re(pid \("([a-z0-9]+)"\))re"), rxGlobal (R"re(ParameterID \{ "([a-z0-9]+)", 1 \})re");
      for (std::sregex_iterator it (src.begin(), src.end(), rxUnit), end; it != end; ++it) { inSource.insert ("a_" + (*it)[1].str()); inSource.insert ("b_" + (*it)[1].str()); }
      for (std::sregex_iterator it (src.begin(), src.end(), rxGlobal), end; it != end; ++it) inSource.insert ((*it)[1].str());
      std::set<std::string> inTable; for (auto& kv : table) inTable.insert (kv.first);
      bool same = ! inSource.empty() && inSource == inTable;
      if (! same) { for (auto& x : inSource) if (! inTable.count (x)) std::printf ("      in plugin source only: %s\n", x.c_str()); for (auto& x : inTable) if (! inSource.count (x)) std::printf ("      in test table only: %s\n", x.c_str()); }
      CHECK (same, "Parameter IDs in the test table match PluginProcessor.cpp exactly");

      const auto& presets = factoryPresets();
      std::printf ("      %d factory presets\n", (int) presets.size());
      CHECK (presets.size() >= 20 && presets[0].name == "2-Phase Stereo Chorus", "Factory presets: 20+ presets, the manual's ORIGINAL settings first");
      { int nOrig = 0; bool firstBlock = true, noMode = true, startup = presets[(size_t) startupPresetIndex()].name == "Initial";
        for (auto& pr : presets) { const bool o = isOriginalPreset (pr.name); if (o) { ++nOrig; if (! firstBlock) firstBlock = false; } else firstBlock = false; if (o && ! firstBlock && false) {} for (auto& v : pr.values) if (v.id == "mode") noMode = false; }
        bool contiguous = true; for (int i = 0; i < nOrig; ++i) if (! isOriginalPreset (presets[(size_t) i].name)) contiguous = false;
        CHECK (nOrig == 9 && contiguous, "Factory presets: nine ORIGINAL (manual) presets, listed first");
        CHECK (noMode, "Factory presets: none carries the Vintage / Modern choice");
        CHECK (startup, "Factory presets: the plugin starts on \"Initial\"");
        bool ld = false; for (auto& pr : presets) if (pr.name == "Long Delay") for (auto& v : pr.values) if (v.id == "routing" && (int) v.value == OpenFeedback) ld = true;
        CHECK (ld, "Long Delay uses Open FB (A effect -> B, B effect -> A feedback input)");
        bool gone = true; for (auto& pr : presets) if (pr.name == "Golden Circle" || pr.name == "Blank" || pr.name == "Faux Hall" || pr.name == "Jet Flanger") gone = false;
        CHECK (gone, "Removed presets are gone (incl. Jet Flanger)");
        for (auto& pr : presets)
        {   float lv[2] = {0, 0}; int tl = -1, tr = -1;
            for (auto& v : pr.values) { if (v.id == "a_level") lv[0] = v.value; if (v.id == "b_level") lv[1] = v.value; if (v.id == "tapl") tl = (int) v.value; if (v.id == "tapr") tr = (int) v.value; }
            if (pr.name == "Initial") CHECK (lv[0] == 7.f && lv[1] == 7.f, "Initial: input levels are 7 (unity)");
            if (pr.name == "Long Delay") CHECK (tl == TapADirect && tr == TapBMixPlus, "Long Delay: L = A Direct, R = B +Mix");
        } }
      std::set<std::string> uniq; bool idsOk = true, rangeOk = true;
      for (auto& pr : presets)
      {
          uniq.insert (pr.name);
          for (auto& v : pr.values)
          {
              auto it = table.find (v.id);
              if (it == table.end()) { idsOk = false; std::printf ("      unknown id '%s' in preset '%s'\n", v.id.c_str(), pr.name.c_str()); continue; }
              if (v.value < it->second.lo - 1e-4f || v.value > it->second.hi + 1e-4f) { rangeOk = false; std::printf ("      out of range: %s = %g in '%s'\n", v.id.c_str(), v.value, pr.name.c_str()); }
          }
      }
      CHECK (uniq.size() == presets.size(), "Factory presets: names are unique");
      CHECK (idsOk, "Factory presets: every parameter ID exists");
      CHECK (rangeOk, "Factory presets: every value is inside its parameter's range");

      // 2) smoke-run every preset through the engine with a noise burst: finite, bounded, sensible loudness
      int testMode = Vintage;   // the smoke run below visits both characters
      auto toParams = [&] (const FactoryPreset& pr) {
          std::map<std::string, float> val; for (auto& kv : table) val[kv.first] = kv.second.def;
          for (auto& v : pr.values) val[v.id] = v.value;
          const double bpm = 120.0;
          const int mode = testMode;
          auto unit = [&] (UnitParams& u, const std::string& pre) {
              u.inputGain = levelGain (val[pre + "level"]);
              u.delayMs = resolveDelayMs ((int) val[pre + "range"], val[pre + "factor"], val[pre + "sync"] > 0.5f, bpm);
              u.clockFactor = clockFactorFor (u.delayMs, (int) val[pre + "range"]);
              u.feedback = feedbackFromDial (val[pre + "feedback"], mode == Vintage);
              u.filter = val[pre + "filter"] * 0.1f;
              u.modAmount = modAmountFromDial (val[pre + "modint"]); u.modRateHz = modRateFromDial (val[pre + "modfreq"], true);
              u.direct = val[pre + "direct"] * 0.1f; u.effect = val[pre + "effect"] * 0.1f; };
          Params p;
          unit (p.a, "a_"); unit (p.b, "b_");
          const int ratio = (int) val["ratio"];
          if (ratio > 0) p.b.delayMs = ratioDelayMs (p.a.delayMs, ratio);
          route (p, (int) val["routing"]);
          for (auto& v : pr.values) { if (v.id == "tapl") p.tapL = (int) v.value; if (v.id == "tapr") p.tapR = (int) v.value; if (v.id == "tapc") p.tapC = (int) v.value; }
          p.modMode = (int) val["modmode"]; p.mode = mode;
          p.clockHz = 0.f;
          p.duckAmount = val["duckamt"] * 0.01f; p.duckThreshDb = val["duckthr"]; p.duckReleaseMs = val["duckrel"];
          return p; };
      bool finite = true, bounded = true, loudOk = true;
      unsigned rng = 12345;
      for (testMode = Vintage; testMode <= Modern; ++testMode)
      for (auto& pr : presets)
      {
          Engine e; e.prepare (fs); e.setParams (toParams (pr));
          double inE = 0, outE = 0; float mx = 0;
          for (int i = 0; i < 48000 * 8; ++i)
          {
              rng = rng * 1664525u + 1013904223u;
              float x = i < 24000 ? ((float) (rng >> 8) / 16777216.f - 0.5f) * 0.6f : 0.f;   // 0.5 s of noise, then silence
              float l, r; e.process (x, x, l, r);
              if (! std::isfinite (l) || ! std::isfinite (r)) finite = false;
              mx = std::max ({ mx, std::fabs (l), std::fabs (r) });
              if (i < 24000) { inE += x * x; outE += 0.5 * (l * l + r * r); }
          }
          const double gainDb = 10 * std::log10 (outE / inE);
          std::printf ("      %-8s %-30s peak %.2f  level vs input %+5.1f dB\n", testMode == Vintage ? "Vintage" : "Modern", pr.name.c_str(), mx, gainDb);
          if (mx > 1.0001f) bounded = false;
          if (gainDb > 6.0 || gainDb < -9.0) { loudOk = false; std::printf ("      ^ loudness out of range\n"); }
      }
      testMode = Vintage;
      // 3) the subtle "space" presets must not sound like heavy comb filters: measure the magnitude-response ripple (dry + wet)
      for (const char* nm : { "Ambient Verb" })
      {
          for (auto& pr : presets) if (pr.name == nm)
          {
              Engine e; e.prepare (fs); e.setParams (toParams (pr));
              const int NN = 1 << 16; std::vector<double> ir (NN);
              for (int i = 0; i < NN; ++i) { float l, r; e.process (i == 0 ? 0.1f : 0.f, i == 0 ? 0.1f : 0.f, l, r); ir[i] = l / 0.1; }
              std::vector<double> db; // DFT at log-spaced frequencies, 200 Hz .. 8 kHz
              for (double hz = 200; hz < 8000; hz *= 1.03) { double re = 0, im = 0; for (int i = 0; i < NN; ++i) { re += ir[i] * std::cos (6.2831853 * hz * i / 48000.0); im -= ir[i] * std::sin (6.2831853 * hz * i / 48000.0); } db.push_back (20 * std::log10 (std::sqrt (re * re + im * im) + 1e-9)); }
              std::sort (db.begin(), db.end());
              std::printf ("      %-14s magnitude ripple (5th..95th percentile): %.1f dB\n", nm, db[db.size() * 95 / 100] - db[db.size() * 5 / 100]);
          }
      }
      CHECK (finite, "Presets: every preset renders finite audio");
      CHECK (bounded, "Presets: output never exceeds 0 dBFS");
      CHECK (loudOk, "Presets: loudness stays within +6 / -9 dB of the input");
    }
    { // ---------- LFO shape ----------
      // Modern runs a sine LFO, Vintage keeps the triangle (same peak, same phase): the meter value is the LFO itself
      for (int m = 0; m < 2; ++m)
      { Engine e; e.prepare (fs); Params p = base(); p.mode = m; p.a.modRateHz = 1.f; p.a.modAmount = 0.5f; p.a.direct = 0; p.a.effect = 1; e.setParams (p);
        double worst = 0, mx = -2, mn = 2; const int N = 48000 * 2;
        for (int i = 0; i < N; ++i)
        { float l, r; e.process (0.f, 0.f, l, r); const double ph = 0.25 + (double) (i + 1) / 48000.0; const double ph1 = ph - std::floor (ph);
          const double want = m == Modern ? std::cos (6.283185307 * ph1) : 4.0 * std::fabs (ph1 - 0.5) - 1.0;
          if (i > 100) worst = std::max (worst, std::fabs ((double) e.meters().lfo[0] - want));
          mx = std::max (mx, (double) e.meters().lfo[0]); mn = std::min (mn, (double) e.meters().lfo[0]); }
        std::printf ("      %s LFO: max deviation from the ideal %s %.4f, peaks %.3f / %.3f\n", m == Modern ? "Modern" : "Vintage", m == Modern ? "sine" : "triangle", worst, mx, mn);
        CHECK (worst < 0.01 && mx > 0.99 && mn < -0.99, m == Modern ? "Modern LFO is a sine of unit peak" : "Vintage LFO is still the unit's triangle"); }
    }
    { // ---------- Modern interpolation, crossfade, level, distortion, feedback, ducker ----------
      // Modern fractional delay: flat to 16 kHz at every fractional position, no spurs from a sweeping delay (no zipper noise)
      { double worst = 0;
        for (float frac : { 0.f, 0.25f, 0.5f, 0.77f })
            for (float hz : { 1000.f, 10000.f, 16000.f })
            {
                Engine e; e.prepare (fs); Params p = base(); p.a.delayMs = (100.f * 48.f + frac) / 48.f; p.a.direct = 0; p.a.effect = 1; p.tapL = TapAEffect; e.setParams (p);
                double s = 0, si = 0; for (int i = 0; i < 48000; ++i) { const float x = 0.2f * std::sin (6.2831853f * hz * i / 48000.f); float l, r; e.process (x, x, l, r); if (i > 24000) { s += l * l; si += x * x; } }
                worst = std::max (worst, std::fabs (10 * std::log10 (s / si)));
            }
        std::printf ("      Modern fractional delay: worst gain error up to 16 kHz %.3f dB\n", worst);
        CHECK (worst < 0.15, "Modern interpolation: flat (within 0.15 dB) up to 16 kHz at any fractional delay"); }
      { Engine e; e.prepare (fs); Params p = base(); p.a.delayMs = 40.f; p.a.direct = 0; p.a.effect = 1; p.tapL = TapAEffect; p.a.modAmount = 0.5f; p.a.modRateHz = 0.4f; e.setParams (p);
        const int N = 48000 * 5; std::vector<double> y (N); const double f0 = 3000.0;
        for (int i = 0; i < N; ++i) { const float x = 0.3f * std::sin (6.283185307179586 * f0 * i / 48000.0); float l, r; e.process (x, x, l, r); y[i] = l; }
        // spectrum purity: energy outside +/-250 Hz of the (Doppler-shifted) tone, 3 kHz carrier, compared with the tone's energy
        double inb = 0, outb = 0; const int NN = 1 << 15; const int st = 48000 * 2;
        for (int k = 0; k < NN / 2; ++k) { const double hz = k * 48000.0 / NN; double re = 0, im = 0; for (int i = 0; i < NN; ++i) { const double w = 0.5 - 0.5 * std::cos (6.283185307 * i / NN), c = y[st + i] * w; re += c * std::cos (6.283185307 * k * i / NN); im += c * std::sin (6.283185307 * k * i / NN); } const double m = re * re + im * im; if (std::fabs (hz - f0) < 250) inb += m; else if (hz > 100) outb += m; }
        std::printf ("      Modern swept delay: spurious energy %.1f dB below the tone\n", 10 * std::log10 (outb / inb));
        CHECK (10 * std::log10 (outb / inb) < -75.0, "Modern interpolation: a swept delay is clean (spurs below -75 dB, no zipper noise)"); }
      // large delay-time step: Modern crossfades (no click), Vintage glides
      { auto stepClick = [&] (int mode) {
            Engine e; e.prepare (fs); Params p = base(); p.mode = mode; p.a.delayMs = 100.f; p.a.direct = 0; p.a.effect = 1; p.tapL = TapAEffect; e.setParams (p);
            double mx = 0, prev = 0; const double amp = mode == Vintage ? 0.05 : 0.3;
            for (int i = 0; i < 48000; ++i) { if (i == 24000) { p.a.delayMs = 300.f; p.a.clockFactor = 1.f; e.setParams (p); }
                const float x = (float) (amp * std::sin (6.283185307179586 * 500.0 * i / 48000.0)); float l, r; e.process (x, x, l, r);
                if (i > 24000 && i < 40000) mx = std::max (mx, std::fabs ((double) l - prev)); prev = l; }
            return mx / amp; };
        const double mm = stepClick (Modern), vv = stepClick (Vintage);
        std::printf ("      step 100 -> 300 ms: max sample-to-sample change Modern %.3f, Vintage %.3f (relative to the tone)\n", mm, vv);
        CHECK (mm < 0.12, "Modern: a large delay-time step crossfades smoothly (no click)");
        Engine e; e.prepare (fs); Params p = base(); p.a.delayMs = 100.f; p.a.direct = 0; p.a.effect = 1; p.tapL = TapAEffect; e.setParams (p);
        std::vector<float> y (48000); for (int i = 0; i < 48000; ++i) { if (i == 1000) { p.a.delayMs = 300.f; e.setParams (p); } float x = i == 3000 ? 0.5f : 0.f, l, r; e.process (x, x, l, r); y[i] = l; }
        CHECK (pk (y, 3000 + 14400, 40) > 0.4f && pk (y, 3000 + 4800, 40) < 0.02f, "Modern: after the crossfade the new delay time is exact (300 ms)"); }
      // Vintage level: clip onset -17.9 dBFS, ceiling -14.5 dBFS, H2 distortion
      { auto thdAndPeak = [&] (float amp, double& thd, double& peakOut) {
            Engine e; e.prepare (fs); Params p = base(); p.mode = Vintage; p.a.delayMs = 5.f; p.a.direct = 0; p.a.effect = 1; p.tapL = TapAEffect; e.setParams (p);
            const int N = 48000; std::vector<double> y (N); peakOut = 0;
            for (int i = 0; i < N; ++i) { const float x = amp * std::sin (6.283185307179586 * 1000.f * i / 48000.f); float l, r; e.process (x, x, l, r); y[i] = l; if (i > 24000) peakOut = std::max (peakOut, std::fabs ((double) l)); }
            double h[6] = {}; for (int k = 1; k <= 5; ++k) { double re = 0, im = 0; for (int i = 24000; i < N; ++i) { re += y[i] * std::cos (6.283185307179586 * 1000.0 * k * i / 48000.0); im += y[i] * std::sin (6.283185307179586 * 1000.0 * k * i / 48000.0); } h[k] = std::sqrt (re * re + im * im); }
            thd = std::sqrt (h[2] * h[2] + h[3] * h[3] + h[4] * h[4] + h[5] * h[5]) / h[1]; };
        double t1, p1, t2, p2, t3, p3, t4, p4;
        thdAndPeak (0.0237f, t1, p1); thdAndPeak (0.094f, t2, p2); thdAndPeak (0.1274f, t3, p3); thdAndPeak (0.9f, t4, p4);
        std::printf ("      Vintage THD: %.2f %% at -32.5 dBFS, %.2f %% at -20.5, %.2f %% at the clip onset (-17.9); peak out at 0.9 in %.3f (%.1f dBFS)\n", 100 * t1, 100 * t2, 100 * t3, p4, 20 * std::log10 (p4));
        CHECK (t1 > 0.0010 && t1 < 0.0032 && t2 > 0.0045 && t2 < 0.0075 && t2 > 2.0 * t1, "Vintage distortion: 0.14 % second harmonic at -32.5 dBFS (plus the quantiser's floor) rising to about 0.6 % at -20.5 dBFS");
        CHECK (t3 > 0.005 && t3 < 0.02, "Vintage: 1 % distortion about at the clip onset (-17.9 dBFS)");
        CHECK (p4 > 0.17 && p4 < 0.20, "Vintage: the memory ceiling is -14.5 dBFS (soft knee above -17.9 dBFS)");
        CHECK (std::fabs (20 * std::log10 (p1 / 0.0237) ) < 0.8, "Vintage: below the knee the level is unity"); }
      // headroom meter reads digital full scale: the input peak is the peak of what enters the unit
      { Engine e; e.prepare (fs); Params p = base(); p.mode = Vintage; p.a.effect = 1; e.setParams (p);
        for (int i = 0; i < 4800; ++i) { float l, r; e.process (0.0268f * std::sin (i * 0.1f), 0.f, l, r); }
        CHECK (std::fabs (20 * std::log10 (e.meters().inPeak[0]) + 31.4) < 1.5, "Meter: reads digital full scale (0.0268 peak = -31.4 dBFS)"); }
      // loop transient loss (Vintage): the first repeat of a click at feedback +8 loses about 5 dB more than a plain gain would
      { Engine e; e.prepare (fs); Params p = base(); p.mode = Vintage; p.a.delayMs = 128.f; p.a.clockFactor = 1.f; p.a.feedback = 0.97f; p.tapL = TapAEffect; e.setParams (p);
        std::vector<float> y (48000); for (int i = 0; i < 48000; ++i) { float x = i == 2000 ? 0.1f : 0.f, l, r; e.process (x, x, l, r); y[i] = l; }
        auto en = [&] (int k) { double s = 0; for (int i = 2000 + k * 6144 - 150; i < 2000 + k * 6144 + 1300; ++i) s += y[i] * y[i]; return 10 * std::log10 (s + 1e-30); };
        const double d1 = en (1) - en (2);
        std::printf ("      click energy: repeat 1 -> 2 falls %.1f dB at feedback 0.97\n", d1);
        CHECK (d1 > 3.5 && d1 < 8.0, "Vintage: click repeats lose their peaks in the loop (4-8 dB per pass)"); }
      // Serial: A's echoes are ducked once, not twice
      { auto lvl = [&] (float amount) { Engine e; e.prepare (fs); Params p = base(); route (p, Serial); p.a.delayMs = 50; p.b.delayMs = 50; p.a.effect = 1; p.b.effect = 1; p.duckAmount = amount; p.duckThreshDb = -60; p.duckReleaseMs = 2000; e.setParams (p);
          float mx = 0; for (int i = 0; i < 24000; ++i) { float in = i < 2400 ? 0.3f * std::sin (i * 0.3f) : 0.f, l, r; e.process (in, in, l, r); if (i > 5200) mx = std::max (mx, std::fabs (l)); } return mx; };
        const double r = lvl (0.5f) / lvl (0.f);
        std::printf ("      Serial, ducker 50 %%: echo level relative to no ducking %.2f\n", r);
        CHECK (r > 0.40 && r < 0.62, "Serial: A's echoes pass the ducker once (50 % amount gives about half level, not a quarter)"); }
      // Level / lamps: digital-full-scale thresholds (Vintage clip onset -17.9 dBFS)
      CHECK (kMinDelayMs <= 0.5f, "Shortest delay stays 0.5 ms");
    }
    {   // v1.0: the lookup quantiser of the Vintage memory gives exactly the results of quantise (x, 12)
        // (every float is checked by test/compare_engine.cpp's companion run; here a spread of 4.4 million bit patterns)
        const auto& q = quantiser12();
        long bad = 0;
        for (uint64_t b = 0; b <= 0xffffffffull; b += 977)
        {
            const uint32_t bb = (uint32_t) b; float x; std::memcpy (&x, &bb, 4);
            if (std::isnan (x)) continue;
            const float r = quantise (x, 12), o = q (x);
            if (std::memcmp (&r, &o, 4) != 0) ++bad;
        }
        CHECK (q.exact && bad == 0, "Vintage memory: lookup quantiser identical to quantise (x, 12)");
    }
    std::printf (fails ? "\n%d FAILED\n" : "\nALL PASSED\n", fails);
    return fails ? 1 : 0;
}

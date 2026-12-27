// DialMapping.h - what the dials mean: range selector x factor, tempo-sync notes, B-to-A ratios, level, feedback and modulation, and
// tap-tempo averaging. No JUCE, so it can be tested with any compiler.
#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include "DelayEngine.h"

namespace delay
{
// ---- Delay time, as on the original (manual p.6-7): the RANGE selector picks 2, 8, 32, 128, 512 or 1024 ms and the
// FACTOR dial scales it exponentially from x0.25 to x1 (x0.5 exactly in the middle). Delay = range x factor.
// The plugin stores the dial position x (0..1); factor = 0.25 * 4^x.
constexpr int kNumRanges = 6;
inline constexpr float kRangeMs[kNumRanges] = { 2.f, 8.f, 32.f, 128.f, 512.f, 1024.f };
constexpr int kDefaultRange = 3;

inline float factorFromDial (float x) { return 0.25f * std::pow (4.f, std::clamp (x, 0.f, 1.f)); }
inline float dialFromFactor (float f) { return std::clamp (std::log (std::max (f, 0.25f) * 4.f) / std::log (4.f), 0.f, 1.f); }
inline float msFromRange (int range, float dial)
{
    return std::max (kMinDelayMs, kRangeMs[std::clamp (range, 0, kNumRanges - 1)] * factorFromDial (dial));
}
// Range + dial that give `ms`. The current range is kept if the time fits inside it (range/4 .. range), otherwise the
// smallest range that reaches it is used. Times outside 0.5 .. 1024 ms are clamped.
inline void rangeFromMs (float ms, int preferRange, int& range, float& dial)
{
    ms = std::clamp (ms, kMinDelayMs, kMaxDelayMs);
    int r = std::clamp (preferRange, 0, kNumRanges - 1);
    if (ms > kRangeMs[r] * 1.0001f || ms < kRangeMs[r] * 0.25f * 0.9999f)
    {
        r = kNumRanges - 1;
        for (int i = 0; i < kNumRanges; ++i) if (kRangeMs[i] * 1.0001f >= ms) { r = i; break; }
    }
    range = r;
    dial = dialFromFactor (ms / kRangeMs[r]);
}

// ---- Tempo sync. The range selector picks the band; with Sync on the FACTOR dial snaps to the nearest note value whose
// delay lies inside that band (range/4 .. range) at the host tempo. If no note fits, the delay stays free.
constexpr int kNumNotes = 14;
inline constexpr float kNoteBeats[kNumNotes] = { 0.125f, 1.f / 6.f, 0.25f, 1.f / 3.f, 0.375f, 0.5f, 2.f / 3.f,
                                                 0.75f, 1.f, 4.f / 3.f, 1.5f, 2.f, 3.f, 4.f };
inline constexpr const char* kNoteNames[kNumNotes] = { "1/32", "1/16T", "1/16", "1/8T", "1/16.", "1/8", "1/4T",
                                                       "1/8.", "1/4", "1/2T", "1/4.", "1/2", "1/2.", "1/1" };
inline float msFromNote (int note, double bpm)
{
    bpm = std::clamp (bpm, 20.0, 400.0);
    return (float) ((double) kNoteBeats[std::clamp (note, 0, kNumNotes - 1)] * 60000.0 / bpm);
}
// Index of the snapped note, or -1 if no note fits the band.
inline int snapNote (int range, float dial, double bpm)
{
    const float hi = kRangeMs[std::clamp (range, 0, kNumRanges - 1)], lo = 0.25f * hi, free = msFromRange (range, dial);
    int best = -1; float bestD = 1e9f;
    for (int i = 0; i < kNumNotes; ++i)
    {
        const float ms = msFromNote (i, bpm);
        if (ms < lo * 0.999f || ms > hi * 1.001f) continue;
        const float d = std::fabs (std::log (ms / free));
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}
// Parse "1/8", "1/8.", "1/8T" (case-insensitive, "d" also means dotted); returns -1 if it is not a note name.
inline int noteFromName (const std::string& text)
{
    std::string t; for (char c : text) if (c != ' ') t += (char) std::tolower ((unsigned char) c);
    if (! t.empty() && t.back() == 'd') t.back() = '.';
    for (int i = 0; i < kNumNotes; ++i)
    {
        std::string n = kNoteNames[i]; for (auto& c : n) c = (char) std::tolower ((unsigned char) c);
        if (n == t) return i;
    }
    return -1;
}
// The delay a unit actually uses. `noteOut` (optional) receives the note index while synced to a note, else -1.
inline float resolveDelayMs (int range, float dial, bool sync, double bpm, int* noteOut = nullptr)
{
    int n = sync ? snapNote (range, dial, bpm) : -1;
    if (noteOut) *noteOut = n;
    return n >= 0 ? msFromNote (n, bpm) : msFromRange (range, dial);
}

// ---- B follows A: the dotted-eighth and golden-ratio buttons (choice 0 = off, B is independent).
constexpr int kNumRatioChoices = 3;
inline constexpr float kRatioValue[kNumRatioChoices] = { 0.f, 1.5f, 1.618034f };
inline constexpr const char* kRatioNames[kNumRatioChoices] = { "Off", "x1.5", "x1.618" };
inline float ratioFor (int choice) { return kRatioValue[std::clamp (choice, 0, kNumRatioChoices - 1)]; }
inline float ratioDelayMs (float aMs, int choice) { return std::clamp (aMs * ratioFor (choice), kMinDelayMs, kMaxSyncDelayMs); }

// ---- Level knobs (0..10). 0 = off, 7 = unity, then 4 dB per step (1 = -24 dB, 10 = +12 dB).
inline float levelGain (float v) { return v <= 0.05f ? 0.f : std::pow (10.f, (v - 7.f) * 4.f / 20.f); }
// ---- Feedback -10..+10 (negative = inverted phase). Vintage: the unit's measured S-shaped taper (about 0.1 / 0.4 / 0.8 / 0.97 / 1.1 at
// 2 / 4 / 6 / 8 / 10). Modern: linear, -110 % ... +110 %.
inline float feedbackFromDial (float v, bool vintage = true)
{
    v = std::clamp (v, -10.f, 10.f);
    return vintage ? (v < 0.f ? -feedbackVintage (-v) : feedbackVintage (v)) : v * 0.11f;
}
// ---- Modulation. INTENSITY 0..10 -> 0..1 (the window width follows the circuit model in the engine); FREQUENCY 0..10 -> Hz from the unit's
// LFO circuit model (Vintage has a soft ceiling at 8 Hz, Modern runs on to about 10.1 Hz at the CW end).
inline float modAmountFromDial (float v) { return std::clamp (v, 0.f, 10.f) * 0.1f; }
inline float modRateFromDial (float v, bool vintage = true) { return rateFromFrequency (v, vintage); }
// Presets are written in Hz of the Vintage curve; this finds the dial position (the curve is monotonic).
inline float modDialFromRate (float hz)
{
    float lo = 0.f, hi = 10.f;
    for (int i = 0; i < 40; ++i) { const float m = 0.5f * (lo + hi); if (rateFromFrequency (m, true) < hz) lo = m; else hi = m; }
    return 0.5f * (lo + hi);
}
// ---- Delay / range, the memory clock factor the Vintage bandwidth follows
inline float clockFactorFor (float delayMs, int range) { return std::clamp (delayMs / kRangeMs[std::clamp (range, 0, kNumRanges - 1)], 0.25f, 1.f); }

// Tap tempo: averages the last (up to) 4 intervals; a pause of over 2 s starts a new measurement.
class TapTempo
{
public:
    // Returns the averaged interval in ms, or -1 if fewer than two taps have been made.
    float tap (double nowMs)
    {
        if (count > 0 && nowMs - last < 60.0) return nIv > 0 ? average() : -1.f;   // ignore double triggers
        if (count > 0 && nowMs - last > 2000.0) { count = 0; nIv = 0; pos = 0; }
        if (count > 0) { iv[pos] = nowMs - last; pos = (pos + 1) % 4; nIv = std::min (nIv + 1, 4); }
        last = nowMs; ++count;
        return nIv > 0 ? average() : -1.f;
    }
    void reset() { count = 0; nIv = 0; pos = 0; }

private:
    float average() const { double s = 0; for (int i = 0; i < nIv; ++i) s += iv[i]; return (float) (s / nIv); }
    double last = 0, iv[4] = { 0, 0, 0, 0 };
    int count = 0, nIv = 0, pos = 0;
};
} // namespace delay

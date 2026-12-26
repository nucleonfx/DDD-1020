// Presets.h - factory presets (data only, no JUCE). ORIGINAL = the nine setting examples of the KORG SDD-1200 owner's manual, with the dial
// values read from its diagrams; CUSTOM = the rest. Values are plain parameter values keyed by parameter ID; anything not listed
// keeps its default. IDs of the two units start with a_ and b_. Delay times of the CUSTOM presets are given in milliseconds.
#pragma once
#include <initializer_list>
#include <string>
#include <vector>
#include "DialMapping.h"

namespace delay
{
struct PresetValue { std::string id; float value; };
struct FactoryPreset { std::string name; std::vector<PresetValue> values; };
// the nine settings of the SDD-1200 manual (the ORIGINAL section of the preset menu)
inline bool isOriginalPreset (const std::string& name)
{
    static const char* const names[] = { "2-Phase Stereo Chorus", "Rotating Speaker Slow", "Rotating Speaker Fast", "Chorus Delay", "Long Delay",
                                         "Stereo Delay", "3-Point Auto-Pan", "Feedback Chorus", "Ensemble Effect" };
    for (auto* n : names) if (name == n) return true;
    return false;
}

namespace detail
{
struct PB
{
    std::string name; std::vector<PresetValue> v;
    explicit PB (const char* n) : name (n) {}
    PB& a  (const char* k, float x) { v.push_back ({ std::string ("a_") + k, x }); return *this; }
    PB& b  (const char* k, float x) { v.push_back ({ std::string ("b_") + k, x }); return *this; }
    PB& ab (const char* k, float x) { return a (k, x).b (k, x); }
    PB& taps (int l, int r, int c = 0) { return g ("tapl", (float) l).g ("tapr", (float) r).g ("tapc", (float) c); }
    PB& g  (const char* k, float x) { v.push_back ({ k, x }); return *this; }
    // delay time in ms -> range selector + factor dial (and, with sync = true, the Sync key)
    PB& time (const char* unit, float ms, bool sync = false)
    {
        int r = 0; float d = 0.f; rangeFromMs (ms, 3, r, d);
        const std::string u = std::string (unit) + "_";
        v.push_back ({ u + "range", (float) r }); v.push_back ({ u + "factor", d });
        if (sync) v.push_back ({ u + "sync", 1.f });
        return *this;
    }
    PB& ta  (float ms, bool sync = false) { return time ("a", ms, sync); }
    PB& tb  (float ms, bool sync = false) { return time ("b", ms, sync); }
    PB& tab (float ms, bool sync = false) { return ta (ms, sync).tb (ms, sync); }
    operator FactoryPreset() const { return { name, v }; }
};
// choice indices used below
enum { Parallel_ = 0, Serial_, Cross_, Open_ };
enum { TOff_ = 0, AMixP_, AMixM_, BMixP_, BMixM_, ADir_, BDir_, AEff_, BEff_ };
enum { Separate_ = 0, InPhase_, OutPhase_ };
enum { RatioOff_ = 0, RatioDotted_ = 1, RatioGolden_ = 2 };
}

inline const std::vector<FactoryPreset>& factoryPresets()
{
    using namespace detail;
    static const std::vector<FactoryPreset> list = [] {
        std::vector<FactoryPreset> p;
        // a preset given as plain parameter values, as saved by the plugin
        auto raw = [&p] (const char* name, std::initializer_list<PresetValue> v) { p.push_back ({ name, std::vector<PresetValue> (v) }); };

        // ---- ORIGINAL: owner's manual p.11-12, in the manual's order ----
        raw ("2-Phase Stereo Chorus", { {"routing", 0.0f}, {"tapl", 1.0f}, {"tapr", 3.0f}, {"tapc", 0.0f}, {"modmode", 2.0f}, {"ratio", 0.0f}, {"duckamt", 0.0f}, {"duckthr", -30.0f}, {"duckrel", 300.0f}, {"a_level", 7.0f}, {"a_range", 3.0f}, {"a_factor", 0.5f}, {"a_sync", 0.0f}, {"a_feedback", 0.0f}, {"a_filter", 0.0f}, {"a_modint", 2.00999999f}, {"a_modfreq", 2.02999997f}, {"a_direct", 10.0f}, {"a_effect", 10.0f}, {"b_level", 7.0f}, {"b_range", 3.0f}, {"b_factor", 0.5f}, {"b_sync", 0.0f}, {"b_feedback", 0.0f}, {"b_filter", 0.0f}, {"b_modint", 1.99000001f}, {"b_modfreq", 3.0f}, {"b_direct", 10.0f}, {"b_effect", 10.0f} });
        raw ("Rotating Speaker Slow", { {"routing", 0.0f}, {"tapl", 1.0f}, {"tapr", 3.0f}, {"tapc", 0.0f}, {"modmode", 2.0f}, {"ratio", 0.0f}, {"duckamt", 0.0f}, {"duckthr", -30.0f}, {"duckrel", 300.0f}, {"a_level", 7.0f}, {"a_range", 2.0f}, {"a_factor", 0.5f}, {"a_sync", 0.0f}, {"a_feedback", 0.0f}, {"a_filter", 0.0f}, {"a_modint", 1.9799999f}, {"a_modfreq", 5.00999975f}, {"a_direct", 5.0f}, {"a_effect", 10.0f}, {"b_level", 7.0f}, {"b_range", 2.0f}, {"b_factor", 0.5f}, {"b_sync", 0.0f}, {"b_feedback", 0.0f}, {"b_filter", 0.0f}, {"b_modint", 2.00999999f}, {"b_modfreq", 3.0f}, {"b_direct", 5.0f}, {"b_effect", 10.0f} });
        raw ("Rotating Speaker Fast", { {"routing", 0.0f}, {"tapl", 1.0f}, {"tapr", 3.0f}, {"tapc", 0.0f}, {"modmode", 2.0f}, {"ratio", 0.0f}, {"duckamt", 0.0f}, {"duckthr", -30.0f}, {"duckrel", 300.0f}, {"a_level", 7.0f}, {"a_range", 2.0f}, {"a_factor", 0.5f}, {"a_sync", 0.0f}, {"a_feedback", 0.0f}, {"a_filter", 0.0f}, {"a_modint", 1.9799999f}, {"a_modfreq", 7.00999975f}, {"a_direct", 5.0f}, {"a_effect", 10.0f}, {"b_level", 7.0f}, {"b_range", 2.0f}, {"b_factor", 0.5f}, {"b_sync", 0.0f}, {"b_feedback", 0.0f}, {"b_filter", 0.0f}, {"b_modint", 2.00999999f}, {"b_modfreq", 3.0f}, {"b_direct", 5.0f}, {"b_effect", 10.0f} });
        raw ("Chorus Delay", { {"routing", 1.0f}, {"tapl", 3.0f}, {"tapr", 4.0f}, {"tapc", 0.0f}, {"modmode", 0.0f}, {"ratio", 0.0f}, {"duckamt", 0.0f}, {"duckthr", -30.0f}, {"duckrel", 300.0f}, {"a_level", 7.0f}, {"a_range", 4.0f}, {"a_factor", 0.924000025f}, {"a_sync", 0.0f}, {"a_feedback", 4.0f}, {"a_filter", 0.0f}, {"a_modint", 0.0f}, {"a_modfreq", 0.0f}, {"a_direct", 10.0f}, {"a_effect", 10.0f}, {"b_level", 7.0f}, {"b_range", 3.0f}, {"b_factor", 0.496500015f}, {"b_sync", 0.0f}, {"b_feedback", 0.0f}, {"b_filter", 0.0f}, {"b_modint", 1.04999995f}, {"b_modfreq", 2.00999999f}, {"b_direct", 5.0f}, {"b_effect", 10.0f} });
        raw ("Long Delay", { {"routing", 3.0f}, {"tapl", 5.0f}, {"tapr", 3.0f}, {"tapc", 0.0f}, {"modmode", 0.0f}, {"ratio", 0.0f}, {"duckamt", 0.0f}, {"duckthr", -30.0f}, {"duckrel", 300.0f}, {"a_level", 7.0f}, {"a_range", 5.0f}, {"a_factor", 0.998500049f}, {"a_sync", 0.0f}, {"a_feedback", 1.46999931f}, {"a_filter", 3.0f}, {"a_modint", 0.0f}, {"a_modfreq", 3.0f}, {"a_direct", 0.0f}, {"a_effect", 7.0f}, {"b_level", 7.0f}, {"b_range", 5.0f}, {"b_factor", 1.0f}, {"b_sync", 0.0f}, {"b_feedback", 0.0f}, {"b_filter", 0.0f}, {"b_modint", 0.0f}, {"b_modfreq", 3.0f}, {"b_direct", 0.0f}, {"b_effect", 10.0f} });
        raw ("Stereo Delay", { {"routing", 2.0f}, {"tapl", 1.0f}, {"tapr", 3.0f}, {"tapc", 5.0f}, {"modmode", 0.0f}, {"ratio", 0.0f}, {"duckamt", 0.0f}, {"duckthr", -30.0f}, {"duckrel", 300.0f}, {"a_level", 7.0f}, {"a_range", 4.0f}, {"a_factor", 0.114500009f}, {"a_sync", 0.0f}, {"a_feedback", 5.92999935f}, {"a_filter", 0.0f}, {"a_modint", 0.0f}, {"a_modfreq", 0.0f}, {"a_direct", 0.0f}, {"a_effect", 10.0f}, {"b_level", 7.0f}, {"b_range", 4.0f}, {"b_factor", 0.114500009f}, {"b_sync", 0.0f}, {"b_feedback", 5.96999931f}, {"b_filter", 0.0f}, {"b_modint", 0.0f}, {"b_modfreq", 0.0f}, {"b_direct", 0.0f}, {"b_effect", 10.0f} });
        raw ("3-Point Auto-Pan", { {"routing", 2.0f}, {"tapl", 1.0f}, {"tapr", 3.0f}, {"tapc", 0.0f}, {"modmode", 0.0f}, {"ratio", 0.0f}, {"duckamt", 0.0f}, {"duckthr", -30.0f}, {"duckrel", 300.0f}, {"a_level", 7.0f}, {"a_range", 4.0f}, {"a_factor", 1.0f}, {"a_sync", 0.0f}, {"a_feedback", 6.02000046f}, {"a_filter", 0.0f}, {"a_modint", 0.0f}, {"a_modfreq", 3.0f}, {"a_direct", 7.0999999f}, {"a_effect", 10.0f}, {"b_level", 7.0f}, {"b_range", 4.0f}, {"b_factor", 0.5f}, {"b_sync", 0.0f}, {"b_feedback", 6.02000046f}, {"b_filter", 0.0f}, {"b_modint", 0.0f}, {"b_modfreq", 3.0f}, {"b_direct", 7.0f}, {"b_effect", 10.0f} });
        raw ("Feedback Chorus", { {"routing", 3.0f}, {"tapl", 2.0f}, {"tapr", 1.0f}, {"tapc", 0.0f}, {"modmode", 1.0f}, {"ratio", 0.0f}, {"duckamt", 0.0f}, {"duckthr", -30.0f}, {"duckrel", 300.0f}, {"a_level", 7.0f}, {"a_range", 4.0f}, {"a_factor", 0.5f}, {"a_sync", 0.0f}, {"a_feedback", 5.5f}, {"a_filter", -4.5f}, {"a_modint", 0.0f}, {"a_modfreq", 2.0f}, {"a_direct", 7.19999981f}, {"a_effect", 10.0f}, {"b_level", 7.0f}, {"b_range", 3.0f}, {"b_factor", 0.292500019f}, {"b_sync", 0.0f}, {"b_feedback", 0.0f}, {"b_filter", 0.0f}, {"b_modint", 1.0f}, {"b_modfreq", 2.0f}, {"b_direct", 8.14999962f}, {"b_effect", 10.0f} });
        raw ("Ensemble Effect", { {"routing", 3.0f}, {"tapl", 2.0f}, {"tapr", 1.0f}, {"tapc", 0.0f}, {"modmode", 0.0f}, {"ratio", 0.0f}, {"duckamt", 0.0f}, {"duckthr", -30.0f}, {"duckrel", 300.0f}, {"a_level", 7.0f}, {"a_range", 3.0f}, {"a_factor", 0.5f}, {"a_sync", 0.0f}, {"a_feedback", 3.5f}, {"a_filter", 0.0f}, {"a_modint", 3.00999999f}, {"a_modfreq", 1.02999997f}, {"a_direct", 8.01000023f}, {"a_effect", 10.0f}, {"b_level", 7.0f}, {"b_range", 2.0f}, {"b_factor", 1.0f}, {"b_sync", 0.0f}, {"b_feedback", 3.89999962f}, {"b_filter", 0.0f}, {"b_modint", 1.0f}, {"b_modfreq", 5.0f}, {"b_direct", 10.0f}, {"b_effect", 10.0f} });

        // ---- CUSTOM ----
        // the patch the plugin starts on
        raw ("Initial", { {"routing", 2.0f}, {"tapl", 1.0f}, {"tapr", 3.0f}, {"tapc", 0.0f}, {"modmode", 2.0f}, {"ratio", 0.0f}, {"duckamt", 10.0f}, {"duckthr", -30.0f}, {"duckrel", 300.0f}, {"a_level", 7.0f}, {"a_range", 4.0f}, {"a_factor", 0.631500006f}, {"a_sync", 0.0f}, {"a_feedback", 4.52999973f}, {"a_filter", 0.699999809f}, {"a_modint", 2.79999995f}, {"a_modfreq", 0.099999994f}, {"a_direct", 10.0f}, {"a_effect", 6.0f}, {"b_level", 7.0f}, {"b_range", 4.0f}, {"b_factor", 0.631500006f}, {"b_sync", 0.0f}, {"b_feedback", 4.52999973f}, {"b_filter", 0.699999809f}, {"b_modint", 2.79999995f}, {"b_modfreq", 0.349999994f}, {"b_direct", 10.0f}, {"b_effect", 6.0f} });

        // Direct sound in the centre (A Direct), the first echo from A on the left, the next from B on the right, ducked while you play.
        p.push_back (PB ("Ducked Stereo Delay").g ("routing", Cross_).taps (AMixP_, BMixP_, ADir_)
            .ta (194).tb (191).a ("feedback", 5.5f).b ("feedback", 5.7f)
            .ab ("direct", 0).ab ("effect", 5.f)
            .g ("duckamt", 40));
        // B follows A with the golden-ratio key
        p.push_back (PB ("Golden Ratio").g ("routing", Parallel_)
            .ta (300).g ("ratio", RatioGolden_).ab ("feedback", 3.6f).ab ("filter", 3).ab ("direct", 10).ab ("effect", 6)
            .g ("duckamt", 25));
        // both units synced to a dotted eighth inside the 512 ms band
        p.push_back (PB ("Ping-Pong").g ("routing", Cross_)
            .tab (375, true).a ("feedback", 5.f).b ("feedback", 5.5f)
            .ab ("filter", 2).ab ("direct", 10).ab ("effect", 8));
        // A dotted-eighth echo, B at x1.5 of that (the dotted-eighth key), ducked while you play
        p.push_back (PB ("Ducked Dotted Echo").g ("routing", Parallel_)
            .ta (375, true).g ("ratio", RatioDotted_).ab ("feedback", 3.6f).ab ("filter", 2).ab ("direct", 10).ab ("effect", 8)
            .g ("duckamt", 60).g ("duckthr", -36).g ("duckrel", 100));
        p.push_back (PB ("Slapback").g ("routing", Parallel_)
            .ta (95).tb (108).ab ("feedback", 0).ab ("filter", 2).ab ("direct", 10).ab ("effect", 7));
        p.push_back (PB ("Dark Tape Echo").g ("routing", Parallel_)
            .ta (380).tb (285).a ("feedback", 3.8f).b ("feedback", 3.6f).ab ("filter", 6)
            .a ("modint", 0.1f).a ("modfreq", 2.19f).b ("modint", 0.1f).b ("modfreq", 1.88f).ab ("direct", 10).ab ("effect", 6));
        p.push_back (PB ("Classic Flanger").g ("routing", Parallel_).g ("modmode", OutPhase_)
            .tab (2.4f).ab ("feedback", 5.f).ab ("modint", 7.f).a ("modfreq", 1.31f)
            .ab ("direct", 8).ab ("effect", 8));
        // Not a true phaser (the units are delays, not all-pass filters), but the nearest thing: two short combs in series (A 3.2 ms, B 5.1 ms)
        // whose notches are not harmonically related and sweep against each other (out-phase LFOs), with a little negative feedback.
        // Left is +Mix and right is -Mix of B, so the notches of one side are the peaks of the other.
        p.push_back (PB ("Phase Swirl").g ("routing", Serial_).g ("modmode", OutPhase_)
            .ta (3.2f).tb (5.1f).ab ("feedback", -3.f).ab ("modint", 4.f).a ("modfreq", 1.97f)
            .ab ("direct", 8).ab ("effect", 8));
        p.push_back (PB ("Lush Chorus").g ("routing", Parallel_).g ("modmode", OutPhase_)
            .ta (17).tb (21.25f).ab ("feedback", 0).ab ("filter", 2).ab ("modint", 5.f).a ("modfreq", 2.4f)
            .ab ("direct", 8).ab ("effect", 7));
        // wet only, about +/-8 cents at 5 Hz
        p.push_back (PB ("Vibrato").g ("routing", Parallel_).g ("modmode", InPhase_)
            .tab (5).ab ("feedback", 0).ab ("modint", 0.6f).a ("modfreq", 8.14f).ab ("direct", 0).ab ("effect", 10));
        p.push_back (PB ("ADT Doubler").g ("routing", Parallel_)
            .ta (23).tb (32).ab ("feedback", 0).a ("modint", 0.2f).a ("modfreq", 3.25f).b ("modint", 0.3f).b ("modfreq", 2.77f)
            .ab ("direct", 10).ab ("effect", 7));

        // ---- spaces and movement ----
        // Dark repeats at about 450 ms, then 450 + 728 = ~1.2 s, travelling between the two sides.
        p.push_back (PB ("Circular Echo").g ("routing", Cross_)
            .ta (450).g ("ratio", RatioGolden_).a ("feedback", 3.5f).b ("feedback", 3.6f).ab ("filter", 6)
            .a ("modint", 0.2f).a ("modfreq", 1.73f).b ("modint", 0.2f).b ("modfreq", 1.48f).ab ("direct", 10).ab ("effect", 6));
        // A wash rather than a reverb (two delay lines cannot make a dense tail): long regeneration, dark repeats, B at x1.5 of A so the echoes
        // do not line up, moving a little (more on A), ducked a little while you play.
        p.push_back (PB ("Ambient Verb").g ("routing", Cross_)
            .ta (113).g ("ratio", RatioDotted_).a ("feedback", 6.6f).b ("feedback", 6.4f).ab ("filter", 8)
            .a ("modint", 0.6f).a ("modfreq", 1.19f).b ("modint", 0.2f).b ("modfreq", 1.01f).ab ("direct", 10).ab ("effect", 5)
            .g ("duckamt", 10));
        return p;
    }();
    return list;
}
// The preset the plugin starts on.
inline int startupPresetIndex()
{
    const auto& l = factoryPresets();
    for (size_t i = 0; i < l.size(); ++i) if (l[i].name == "Initial") return (int) i;
    return 0;
}
} // namespace delay

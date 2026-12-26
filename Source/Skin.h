// Skin.h - the look of the front panel: colours, and the pictures in Assets/ (all baked at 2x).
//
// The panel picture carries everything that does not move (frame, plates, print, value boxes, slider tracks). The editor draws the
// other pictures and the live parts (value text, lamp levels, slider labels, routing diagram) on top.
#pragma once
#include <juce_graphics/juce_graphics.h>
#include <BinaryData.h>
#include <map>

namespace ui
{
struct Skin
{
    const juce::Colour panel { 0xff1d1c1b }, frame { 0xff1d1c1b }, accent { 0xffffb02e };
    const juce::Colour ink { 0xffece8dc }, headInk { 0xffdfe5ee };                       // print on the plates / on the frame
    const juce::Colour dim     = ink.interpolatedWith (panel, 0.45f);
    const juce::Colour edge    = panel.interpolatedWith (ink, 0.175f);
    const juce::Colour boxFill = panel.interpolatedWith (juce::Colours::black, 0.5f);
    const juce::Colour headDim = headInk.interpolatedWith (frame, 0.45f);
    const juce::Colour onAccent { 0xff14181f };                                         // text on an accent-coloured ground
    const juce::Colour routeSoft = accent.interpolatedWith (ink, 0.5f);                  // secondary lines of the routing diagram
    const float radius = 4.f;
    const juce::String font = "Segoe UI";
};
inline const Skin& skin() { static const Skin s; return s; }

struct Images
{
    struct Key { juce::Image off, on; int w = 0, h = 0; };              // w, h: the key itself, in design units, without the margin

    static constexpr int kKeyMargin = 10, kLampMargin = 26;            // transparent space around the sprites, in design units
    static constexpr int kDialFrames = 101, kDialPixels = 108;         // the dial's positions side by side in one strip

    juce::Image panel = load ("panel_jpg"), dial = load ("dial_png"), meter = load ("meter_png"),
                lampOff = load ("lamp_off_png"), lampOn = load ("lamp_on_png"),
                thumbPanel = load ("thumb_panel_png"), thumbHeader = load ("thumb_header_png");
    std::map<juce::String, Key> keys;

    Images()
    {
        struct Size { const char* id; int w, h; };
        static constexpr Size sizes[] = { { "tap", 40, 20 }, { "sync", 40, 20 }, { "swap", 60, 26 }, { "copy", 60, 26 }, { "dotted", 60, 26 },
                                          { "golden", 60, 26 }, { "prev", 24, 28 }, { "next", 24, 28 }, { "save", 40, 28 }, { "load", 40, 28 } };
        for (const auto& k : sizes)
        {
            const auto name = "key_" + juce::String (k.id);
            keys[k.id] = { load (name + "_off_png"), load (name + "_on_png"), k.w, k.h };
        }
    }

private:
    static juce::Image load (const juce::String& resource)
    {
        int size = 0;
        const auto* data = BinaryData::getNamedResource (resource.toRawUTF8(), size);
        jassert (data != nullptr);
        return data != nullptr ? juce::ImageFileFormat::loadFrom (data, (size_t) size) : juce::Image();
    }
};
// Shared by all open windows of the plugin. The editor's Content holds a pointer too, so the pictures stay loaded while it exists.
inline const Images& images() { return *juce::SharedResourcePointer<Images>(); }
} // namespace ui

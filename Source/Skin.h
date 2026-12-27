// Skin.h - the look of the front panel: colours and pictures (all pictures are baked at 2x).
//
// There are two skins, Vintage and Modern; the editor shows the one that goes with the CHARACTER switch. The panel picture carries
// everything that does not move (frame, plates, print, value boxes, slider tracks). The editor draws the other pictures and the live
// parts (value text, lamp levels, slider labels, routing diagram) on top.
//
// The built-in skins are in Assets/: looks.json has the settings, and the pictures start with vintage_ or modern_. A skin.json made
// with tools/DDD-1020_Skin_Designer.html replaces both when it is in the Skins folder:
//   Windows: %APPDATA%\DDD1020\Skins\skin.json         macOS: ~/Library/Application Support/DDD1020/Skins/skin.json
// It has the same settings, and the same pictures as data URIs. Without a usable file the built-in skins are shown.
#pragma once
#include <juce_graphics/juce_graphics.h>
#include <BinaryData.h>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace ui
{
struct Images
{
    struct Key { juce::Image off, on; int w = 0, h = 0; };              // w, h: the key itself, in design units, without the margin

    static constexpr int kKeyMargin = 10, kLampMargin = 26;            // transparent space around the sprites, in design units

    juce::Image panel, lampOff, lampOn, thumbPanel, thumbHeader;
    juce::Image dial, meter;                                            // strips: the dial's positions, and the meter's five states, side by side
    std::map<juce::String, Key> keys;

    // `get` returns the picture with the given name (an invalid image if there is none)
    explicit Images (const std::function<juce::Image (const juce::String&)>& get)
        : panel (get ("panel")), lampOff (get ("lamp_off")), lampOn (get ("lamp_on")), thumbPanel (get ("thumb_panel")), thumbHeader (get ("thumb_header")),
          dial (get ("dial")), meter (get ("meter"))
    {
        if (! thumbHeader.isValid()) thumbHeader = thumbPanel;
        for (const auto& k : keySizes())
            keys[k.id] = { get ("key_" + juce::String (k.id) + "_off"), get ("key_" + juce::String (k.id) + "_on"), k.w, k.h };
    }

    bool complete() const
    {
        for (const auto& k : keys)
            if (! k.second.off.isValid() || ! k.second.on.isValid()) return false;
        return panel.isValid() && lampOff.isValid() && lampOn.isValid() && thumbPanel.isValid()
            && dial.isValid() && dial.getWidth() % dial.getHeight() == 0 && dialFrames() > 1
            && meter.isValid() && meter.getWidth() >= 5 && meter.getWidth() % 5 == 0;
    }
    int dialFrames() const { return dial.getWidth() / juce::jmax (1, dial.getHeight()); }

    struct KeySize { const char* id; int w, h; };
    static const std::vector<KeySize>& keySizes()
    {
        static const std::vector<KeySize> sizes { { "tap", 40, 20 }, { "sync", 40, 20 }, { "swap", 60, 26 }, { "copy", 60, 26 }, { "dotted", 60, 26 },
                                                  { "golden", 60, 26 }, { "prev", 24, 28 }, { "next", 24, 28 }, { "save", 40, 28 }, { "load", 40, 28 } };
        return sizes;
    }
};

struct Skin
{
    juce::Colour frame { 0xff1d1c1b }, panel { 0xff1d1c1b }, accent { 0xffffb02e };
    juce::Colour ink { 0xffece8dc }, headInk { 0xffdfe5ee };             // print on the plates / on the frame
    juce::Colour dim, edge, boxFill, boxText, headDim, onAccent;         // onAccent: text on an accent-coloured ground
    juce::Colour route, routeSoft;                                       // main and secondary lines of the routing diagram
    bool dark = true, headDark = true;                                   // dark plates / dark frame
    bool dialNumbers = true;                                             // the editor prints the numbers around the dials (they light up)
    bool routingTop = true;                                              // the Routing plate is above the Dynamic Delay plate
    float radius = 4.f;
    juce::String font = "Segoe UI";
    std::shared_ptr<const Images> images;
};

struct SkinSet
{
    Skin vintage, modern;
    juce::String source = "default", note;
};

namespace detail
{
inline float luminance (juce::Colour c)
{
    auto f = [] (float v) { return v <= 0.03928f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f); };
    return 0.2126f * f (c.getFloatRed()) + 0.7152f * f (c.getFloatGreen()) + 0.0722f * f (c.getFloatBlue());
}

inline juce::Colour colourOf (const juce::var& v, juce::Colour fallback)
{
    const auto s = v.toString().trim();
    return s.startsWithChar ('#') && s.length() >= 7 ? juce::Colour::fromString ("ff" + s.substring (1, 7)) : fallback;
}

inline float numberOf (const juce::var& settings, const char* name, float fallback)
{
    return settings.hasProperty (name) ? (float) (double) settings[name] : fallback;
}

// The colours and shapes of one skin, from its settings
inline Skin parseLook (const juce::var& o)
{
    using juce::Colour;
    namespace Colours = juce::Colours;
    const Colour darkText (0xff14181f), lightText (0xfff7f9fc);
    Skin s;
    s.frame    = colourOf (o["frame"]["color"], s.frame);
    s.panel    = colourOf (o["panel"]["color"], s.panel);
    s.accent   = colourOf (o["accent"], s.accent);
    s.dark     = luminance (s.panel) < 0.3f;
    s.headDark = luminance (s.frame) < 0.3f;
    s.ink      = colourOf (o["text"], s.dark ? Colour (0xffece8dc) : Colour (0xff1d1d20));
    s.headInk  = colourOf (o["text"], s.headDark ? Colour (0xffdfe5ee) : Colour (0xff2a2f38));
    s.radius   = numberOf (o, "cornerRadius", 4.f);
    s.dim      = s.ink.interpolatedWith (s.panel, 0.45f);
    s.edge     = s.panel.interpolatedWith (s.ink, 0.05f + 0.25f * numberOf (o, "outline_pct", 50.f) * 0.01f);
    s.boxFill  = s.dark ? s.panel.interpolatedWith (Colours::black, 0.5f) : Colours::white;
    s.boxText  = s.dark ? s.ink : darkText;
    s.headDim  = s.headInk.interpolatedWith (s.frame, 0.45f);
    s.onAccent = luminance (s.accent) > 0.4f ? darkText : lightText;
    const auto routeColour = o["routing_diagram_colour"].toString();
    const bool black = routeColour.containsIgnoreCase ("black"), white = routeColour.containsIgnoreCase ("white");
    s.route     = black ? Colour (0xff111214) : white ? Colour (0xfff4f4f4) : s.accent;
    s.routeSoft = black || white ? s.route.interpolatedWith (s.panel, 0.35f) : s.accent.interpolatedWith (s.ink, 0.5f);
    const auto font = o["font"].toString();
    s.font = font.containsIgnoreCase ("inter") ? "Inter" : font.containsIgnoreCase ("grotesk") ? "Space Grotesk" : "Segoe UI";
    s.dialNumbers = o["knob_scale"].toString() == "numbers";
    s.routingTop  = ! o["routing_panel_position"].toString().containsIgnoreCase ("bottom");
    return s;
}

inline juce::Image builtInPicture (const juce::String& name)
{
    for (const char* ending : { "_png", "_jpg" })
    {
        int size = 0;
        if (const auto* data = BinaryData::getNamedResource ((name + ending).toRawUTF8(), size))
            return juce::ImageFileFormat::loadFrom (data, (size_t) size);
    }
    return {};
}

inline juce::Image pictureFromDataUri (const juce::var& v)
{
    juce::MemoryOutputStream out;
    if (! juce::Base64::convertFromBase64 (out, v.toString().fromFirstOccurrenceOf (",", false, false))) return {};
    return juce::ImageFileFormat::loadFrom (out.getData(), out.getDataSize());
}

inline Skin parseCustom (const juce::var& o)
{
    auto s = parseLook (o);
    const auto pictures = o["images"];
    s.images = std::make_shared<const Images> ([&] (const juce::String& name) { return pictureFromDataUri (pictures[juce::Identifier (name)]); });
    return s;
}
} // namespace detail

// Loaded once and shared by all open windows of the plugin (see juce::SharedResourcePointer)
struct BuiltInSkins
{
    Skin vintage, modern;

    BuiltInSkins()
    {
        const auto looks = juce::JSON::parse (juce::String::fromUTF8 (BinaryData::looks_json, BinaryData::looks_jsonSize));
        auto make = [&] (const juce::String& id)
        {
            auto s = detail::parseLook (looks[juce::Identifier (id)]);
            s.images = std::make_shared<const Images> ([&] (const juce::String& name) { return detail::builtInPicture (id + "_" + name); });
            jassert (s.images->complete());
            return s;
        };
        vintage = make ("vintage");
        modern  = make ("modern");
    }
};

// The plugin's folder for the user's own files: %APPDATA%\DDD1020 (Windows), ~/Library/Application Support/DDD1020 (macOS)
inline juce::File dataFolder()
{
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    base = base.getChildFile ("Application Support");     // JUCE gives ~/Library here
   #endif
    return base.getChildFile ("DDD1020");
}
inline juce::File skinsFolder() { return dataFolder().getChildFile ("Skins"); }

inline SkinSet loadSkins (const BuiltInSkins& builtIn)
{
    SkinSet set;
    set.vintage = builtIn.vintage;
    set.modern  = builtIn.modern;

    const auto file = skinsFolder().getChildFile ("skin.json");
    if (! file.existsAsFile()) return set;

    const auto v = juce::JSON::parse (file.loadFileAsString());
    if (! v.isObject())                 { set.note = "skin.json could not be read";  return set; }
    if ((int) v["format"] < 3)          { set.note = "skin.json is from an older Skin Designer: make it again with version 5";  return set; }
    if (! v["vintage"]["images"].isObject() || ! v["modern"]["images"].isObject())
                                        { set.note = "skin.json has no pictures: use Download in the Skin Designer";  return set; }
    auto vintage = detail::parseCustom (v["vintage"]), modern = detail::parseCustom (v["modern"]);
    if (! vintage.images->complete() || ! modern.images->complete())
                                        { set.note = "skin.json has damaged pictures";  return set; }
    set.vintage = vintage;
    set.modern  = modern;
    set.source  = file.getFullPathName();
    return set;
}
} // namespace ui

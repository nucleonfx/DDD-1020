// PluginEditor.h - front panel of the DDD-1020 (one view, 1192 x 472 design units, resizable). Header-only.
//
// Skin.h holds the colours and pictures. This file puts the live parts on top: value text, dial positions, lamp levels, slider
// labels and the routing diagram. All positions are in design units. Every window has its own skin (it hangs on the window's
// PanelLookAndFeel), so a Vintage and a Modern window can be open side by side.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <algorithm>
#include <utility>
#include "PluginProcessor.h"
#include "Skin.h"

namespace ui
{
inline juce::Font uiFont (const Skin& skin, float px, bool bold = false, float tracking = 0.f)
{
   #if JUCE_WINDOWS
    const juce::String face = skin.font;
   #else
    const juce::String face = skin.font == "Segoe UI" ? juce::Font::getDefaultSansSerifFontName() : skin.font;   // Segoe UI is a Windows font
   #endif
    return juce::Font (juce::FontOptions (face, px * 1.0f, bold ? juce::Font::bold : juce::Font::plain).withKerningFactor (tracking));
}

inline void drawSprite (juce::Graphics& g, const juce::Image& im, float x, float y, float w, float h)
{
    if (! im.isValid()) return;
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (im, juce::Rectangle<float> (x, y, w, h));
}
inline void drawSprite (juce::Graphics& g, const juce::Image& im, float x, float y)   // sprites are baked at 2x
{
    drawSprite (g, im, x, y, (float) im.getWidth() * 0.5f, (float) im.getHeight() * 0.5f);
}

//==============================================================================
class PanelLookAndFeel : public juce::LookAndFeel_V4
{
public:
    Skin skin;

    void setSkin (const Skin& newSkin)
    {
        skin = newSkin;
        const auto& s = skin;
        setColour (juce::Slider::textBoxTextColourId,       s.boxText);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxOutlineColourId,    juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxHighlightColourId,  s.accent.withAlpha (0.4f));
        setColour (juce::CaretComponent::caretColourId,     s.accent);
        setColour (juce::PopupMenu::backgroundColourId,     s.panel.interpolatedWith (juce::Colours::black, 0.35f));
        setColour (juce::PopupMenu::textColourId,           s.ink);
        setColour (juce::PopupMenu::headerTextColourId,     s.accent);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, s.accent);
        setColour (juce::PopupMenu::highlightedTextColourId, s.onAccent);
    }

    juce::Slider::SliderLayout getSliderLayout (juce::Slider& s) override
    {
        juce::Slider::SliderLayout l;
        l.sliderBounds  = juce::Rectangle<int> (0, 0, s.getWidth(), 80);
        l.textBoxBounds = juce::Rectangle<int> ((s.getWidth() - 60) / 2, 68, 60, 22);
        return l;
    }

    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = juce::LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (uiFont (skin, 12.f));
        l->setJustificationType (juce::Justification::centred);
        l->setBorderSize ({ 0, 0, 0, 0 });
        return l;
    }

    // dial: one frame of the skin's filmstrip, plus the printed numbers, which light up as far as the dial is turned
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        if (skin.images == nullptr) return;
        const auto& strip = skin.images->dial;
        const auto c = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).getCentre();
        const int px = strip.getHeight(), last = skin.images->dialFrames() - 1, frame = juce::jlimit (0, last, juce::roundToInt (pos * (float) last));
        const float size = (float) px * 0.5f;
        drawSprite (g, strip.getClippedImage ({ frame * px, 0, px, px }), c.x - size * 0.5f, c.y - size * 0.5f, size, size);

        if (! skin.dialNumbers) return;
        const auto scale = slider.getProperties()["scale"].toString();
        if (scale.isEmpty()) return;
        const float ro = 26.3f, fs = std::max (7.f, ro * 0.27f);
        g.setFont (uiFont (skin, fs, false));
        const auto lit = skin.dark ? juce::Colour (0xfff1ecdc) : juce::Colour (0xff17181b);
        for (auto& item : juce::StringArray::fromTokens (scale, "|", ""))
        {
            const int colon = item.indexOfChar (':');
            if (colon < 0) continue;
            const float t = item.substring (0, colon).getFloatValue() * 0.1f, ang = startAngle + t * (endAngle - startAngle) - juce::MathConstants<float>::twoPi;
            const juce::Point<float> p (c.x + std::sin (ang) * ro * 0.97f, c.y - std::cos (ang) * ro * 0.97f);
            g.setColour (lit.withAlpha (t <= pos + 0.001f ? 1.f : 0.55f));
            g.drawText (item.substring (colon + 1), juce::Rectangle<float> (p.x - 14.f, p.y - fs * 0.6f + fs * 0.04f, 28.f, fs * 1.2f), juce::Justification::centred, false);
        }
    }

    // the preset name box is part of the background: only the text is drawn
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override {}
    juce::Font getComboBoxFont (juce::ComboBox&) override { return uiFont (skin, 13.f); }
    void positionComboBoxText (juce::ComboBox& b, juce::Label& l) override { l.setBounds (4, 0, b.getWidth() - 8, b.getHeight()); l.setFont (uiFont (skin, 13.f)); }
    juce::Font getPopupMenuFont() override { return uiFont (skin, 13.f); }
};

// The skin of the window a component is in (plain colours while the component is not in a window yet)
inline const Skin& skinOf (const juce::Component& c)
{
    static const Skin none;
    const auto* lf = dynamic_cast<const PanelLookAndFeel*> (&c.getLookAndFeel());
    return lf != nullptr ? lf->skin : none;
}

//==============================================================================
// A key: its up / down pictures come from the skin. The component is the key plus the margin of the sprite; only the key itself
// takes clicks.
class KeyButton : public juce::Button
{
public:
    KeyButton (const juce::String& keyId, bool isMomentary) : juce::Button (keyId), id (keyId), momentary (isMomentary) {}

    void place (int x, int y)
    {
        for (const auto& k : Images::keySizes())
            if (id == k.id) { kw = k.w; kh = k.h; }
        setBounds (x - margin, y - margin, kw + 2 * margin, kh + 2 * margin);
    }
    void paintButton (juce::Graphics& g, bool, bool down) override
    {
        const auto& pictures = skinOf (*this).images;
        if (pictures == nullptr) return;
        const auto& key = pictures->keys.at (id);
        const bool on = getToggleState() || (momentary && down);
        drawSprite (g, on ? key.on : key.off, 0.f, 0.f);
    }
    bool hitTest (int x, int y) override { return juce::Rectangle<int> (margin, margin, kw, kh).contains (x, y); }
    void setKeyEnabled (bool e) { setEnabled (e); setAlpha (e ? 1.f : 0.4f); }

private:
    juce::String id;
    bool momentary;
    static constexpr int margin = Images::kKeyMargin;
    int kw = 40, kh = 20;
};

//==============================================================================
// A dial with its value box below. The caption is part of the panel picture. `scale` = "0:0|1:1|..." (printed numbers).
class KnobCell : public juce::Slider
{
public:
    KnobCell (juce::AudioProcessorValueTreeState& s, const juce::String& paramId, const juce::String& scale)
    {
        setSliderStyle (juce::Slider::RotaryVerticalDrag);
        setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 22);
        setRotaryParameters (juce::MathConstants<float>::pi * (2.f - 150.f / 180.f), juce::MathConstants<float>::pi * (2.f + 150.f / 180.f), true);
        getProperties().set ("scale", scale);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, paramId, *this);
        if (auto* p = s.getParameter (paramId))
            setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    }
    void place (int cx, int cy) { setBounds (cx - 33, cy - 40, 66, 90); }
    void setDimmed (bool dim) { setEnabled (! dim); setAlpha (dim ? 0.4f : 1.f); }

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

//==============================================================================
class Lamp : public juce::Component
{
public:
    Lamp() { setInterceptsMouseClicks (false, false); }
    void place (int cx, int cy) { const int m = Images::kLampMargin; setBounds (cx - m, cy - m, 2 * m, 2 * m); }
    void setLevel (float l) { if (std::fabs (l - level) > 0.02f) { level = l; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        const auto& pictures = skinOf (*this).images;
        if (pictures == nullptr) return;
        drawSprite (g, pictures->lampOff, 0.f, 0.f);
        if (level > 0.02f) { g.setOpacity (juce::jlimit (0.f, 1.f, level)); drawSprite (g, pictures->lampOn, 0.f, 0.f); }
    }
private:
    float level = 0.f;
};

// Four segments, thresholds in dBFS: green 1 at -34.4, green 2 at -31.4, red 1 at -28.4, red 2 at -25.4 dBFS.
class HeadroomMeter : public juce::Component
{
public:
    HeadroomMeter() { setInterceptsMouseClicks (false, false); }
    void setPeak (float p)
    {
        static const float thresh[4] = { 0.0191f, 0.0269f, 0.0380f, 0.0537f };   // bottom to top
        int k = 0;
        for (float t : thresh) if (p >= t) ++k;
        if (k != n) { n = k; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        const auto& pictures = skinOf (*this).images;
        if (pictures == nullptr) return;
        const auto& strip = pictures->meter;                                     // the five states side by side
        const int w = strip.getWidth() / 5;
        drawSprite (g, strip.getClippedImage ({ n * w, 0, w, strip.getHeight() }), 0.f, 0.f);
    }
private:
    int n = 0;
};

//==============================================================================
// A slider with detents (routing, character, mod mode): the track is in the background; thumb and labels are drawn here.
class SpriteSlider : public juce::Component
{
public:
    SpriteSlider (juce::AudioProcessorValueTreeState& s, const juce::String& paramId, std::vector<float> xPositions, float yCentre,
                  juce::StringArray labelTexts, bool labelsBelow, bool onFrame)
        : xs (std::move (xPositions)), yc (yCentre), labels (std::move (labelTexts)), below (labelsBelow), header (onFrame)
    {
        if (auto* p = s.getParameter (paramId))
        {
            att = std::make_unique<juce::ParameterAttachment> (*p, [this] (float v) { cur = (int) std::lround (v); repaint(); });
            att->sendInitialUpdate();
        }
        setYCentre (yc);
    }

    void setYCentre (float y)
    {
        yc = y;
        setBounds (juce::roundToInt (xs.front() - 48.f), juce::roundToInt (yc - 30.f), juce::roundToInt (xs.back() - xs.front() + 96.f), 66);
        ox = (float) getX(); oy = (float) getY();
        repaint();
    }

    std::function<void (int)> onUserChange;

    void paint (juce::Graphics& g) override
    {
        const auto& col = skinOf (*this);
        if (col.images == nullptr) return;
        for (size_t i = 0; i < xs.size(); ++i)
        {
            const bool sel = (int) i == cur;
            g.setColour (header ? (sel ? col.headInk : col.headDim) : (sel ? col.ink : col.dim));
            g.setFont (uiFont (col, 9.f, sel, 0.08f));
            g.drawSingleLineText (labels[(int) i], juce::roundToInt (xs[i] - ox), juce::roundToInt ((below ? yc + 22.f : yc - 17.f) - oy), juce::Justification::horizontallyCentred);
        }
        const auto& th = header ? col.images->thumbHeader : col.images->thumbPanel;
        if (th.isValid() && cur >= 0 && cur < (int) xs.size())
            drawSprite (g, th, xs[(size_t) cur] - ox - 32.f, yc - oy - 26.f);
    }
    void mouseDown (const juce::MouseEvent& e) override { choose (e); }
    void mouseDrag (const juce::MouseEvent& e) override { choose (e); }

private:
    void choose (const juce::MouseEvent& e)
    {
        const float x = (float) e.x + ox;
        int best = 0;
        for (size_t i = 1; i < xs.size(); ++i)
            if (std::fabs (xs[i] - x) < std::fabs (xs[(size_t) best] - x)) best = (int) i;
        if (best != cur && att != nullptr)
        {
            att->setValueAsCompleteGesture ((float) best);
            if (onUserChange) onUserChange (best);
        }
    }
    std::vector<float> xs;
    float yc, ox = 0.f, oy = 0.f;
    juce::StringArray labels;
    bool below, header;
    int cur = 0;
    std::unique_ptr<juce::ParameterAttachment> att;
};

//==============================================================================
// Routing diagram, drawn live: the blocks and signal paths of the chosen routing and, on the right, what
// the left / centre / right outputs listen to. A click on an output's name opens the list of taps.
class RoutingDiagram : public juce::Component
{
public:
    static constexpr int kW = 330, kH = 112;

    explicit RoutingDiagram (juce::AudioProcessorValueTreeState& s)
    {
        const char* ids[4] = { "routing", "tapl", "tapc", "tapr" };
        for (int i = 0; i < 4; ++i)
            if (auto* p = s.getParameter (ids[i]))
            {
                atts[i] = std::make_unique<juce::ParameterAttachment> (*p, [this, i] (float v) { val[i] = (int) std::lround (v); rebuild(); });
                atts[i]->sendInitialUpdate();
            }
    }

    void rebuild() { items = geometry (juce::jlimit (0, 3, val[0]), val + 1); repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto& sk = skinOf (*this);
        auto colOf = [&] (int k) { return k == 0 ? sk.route : k == 1 ? sk.routeSoft : k == 2 ? sk.ink : sk.dim; };
        for (auto& it : items)
        {
            if (it.kind == Line)
            {
                juce::Path p;
                for (size_t i = 0; i < it.pts.size(); ++i) { if (i == 0) p.startNewSubPath (it.pts[i]); else p.lineTo (it.pts[i]); }
                g.setColour (colOf (it.col));
                if (it.dashed)
                {
                    juce::Path d; const float dl[2] = { 3.f, 2.f };
                    juce::PathStrokeType (it.w).createDashedStroke (d, p, dl, 2);
                    g.fillPath (d);
                }
                else g.strokePath (p, juce::PathStrokeType (it.w, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
            }
            else if (it.kind == Head)
            {
                juce::Path t;
                t.addTriangle (it.x - 7.f * (float) it.dir, it.y - 3.5f, it.x, it.y, it.x - 7.f * (float) it.dir, it.y + 3.5f);
                if (it.hollow) { g.setColour (sk.panel); g.fillPath (t); g.setColour (sk.dim); g.strokePath (t, juce::PathStrokeType (1.f)); }
                else { g.setColour (colOf (it.col)); g.fillPath (t); }
            }
            else if (it.kind == Block)
            {
                const auto r = juce::Rectangle<float> (it.x, it.y - 12.f, 44.f, 24.f);
                g.setColour (sk.dark ? sk.panel.interpolatedWith (juce::Colours::black, 0.35f) : juce::Colours::white);
                g.fillRoundedRectangle (r, juce::jmin (4.f, sk.radius));
                g.setColour (sk.edge.interpolatedWith (sk.ink, 0.25f));
                g.drawRoundedRectangle (r.reduced (0.5f), juce::jmin (4.f, sk.radius), 1.f);
                g.setColour (sk.dark ? sk.ink : juce::Colour (0xff14181f));
                g.setFont (uiFont (sk, 13.f, true));
                g.drawSingleLineText (it.s, juce::roundToInt (it.x + 22.f), juce::roundToInt (it.y + 4.5f), juce::Justification::horizontallyCentred);
            }
            else
            {
                g.setColour (colOf (it.col));
                g.setFont (uiFont (sk, it.px, it.bold, 0.f));
                g.drawSingleLineText (it.s, juce::roundToInt (it.x), juce::roundToInt (it.y), it.align == 1 ? juce::Justification::right : juce::Justification::left);
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (auto& it : items)
        {
            if (it.kind != Text || it.tap < 0) continue;
            const float w = juce::GlyphArrangement::getStringWidth (uiFont (skinOf (*this), it.px, it.bold), it.s);
            const float x0 = it.align == 1 ? it.x - w : it.x;
            if (juce::Rectangle<float> (x0 - 3.f, it.y - 12.f, w + 6.f, 16.f).contains (e.position))
            {
                openMenu (it.tap);
                return;
            }
        }
    }

private:
    enum Kind { Line, Head, Block, Text };
    struct Item
    {
        Kind kind = Line;
        std::vector<juce::Point<float>> pts;
        int col = 0, dir = 1, align = 0, tap = -1;
        float w = 1.6f, x = 0.f, y = 0.f, px = 9.5f;
        bool dashed = false, hollow = false, bold = false;
        juce::String s;
    };

    static const juce::StringArray& tapNames()
    {
        static const juce::StringArray n { "Off", "A +Mix", juce::String::fromUTF8 ("A \xE2\x88\x92Mix"), "B +Mix", juce::String::fromUTF8 ("B \xE2\x88\x92Mix"),
                                           "A Direct", "B Direct", "A Effect", "B Effect" };
        return n;
    }

    void openMenu (int which)
    {
        juce::PopupMenu m;
        m.addSectionHeader (which == 0 ? "OUT LEFT" : which == 1 ? "OUT CENTRE" : "OUT RIGHT");
        for (int t = 0; t < tapNames().size(); ++t) m.addItem (t + 1, tapNames()[t], true, val[1 + which] == t);
        juce::Component::SafePointer<RoutingDiagram> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe, which] (int r)
        {
            if (safe != nullptr && r > 0 && safe->atts[1 + which] != nullptr) safe->atts[1 + which]->setValueAsCompleteGesture ((float) (r - 1));
        });
    }

    // geometry of the Skin Designer (routeGeom): m = routing, tp = taps left / centre / right
    static std::vector<Item> geometry (int m, const int* tp)
    {
        std::vector<Item> P;
        const float ya = 26.f, yb = 82.f, ym = 54.f, bx = 143.f, N = 50.25f, TX = 279.75f;
        struct Src { float r, y; } A { 187.f, ya }, B { 187.f, yb };
        auto L = [&] (std::vector<juce::Point<float>> pts, int col = 0, float w = 1.6f, bool dashed = false)
        { Item i; i.kind = Line; i.pts = std::move (pts); i.col = col; i.w = w; i.dashed = dashed; P.push_back (i); };
        auto CV = [&] (const float a[8])
        {
            std::vector<juce::Point<float>> pts;
            for (int i = 0; i <= 16; ++i)
            {
                const float t = (float) i / 16.f, u = 1.f - t;
                pts.push_back ({ u * u * u * a[0] + 3 * u * u * t * a[2] + 3 * u * t * t * a[4] + t * t * t * a[6],
                                 u * u * u * a[1] + 3 * u * u * t * a[3] + 3 * u * t * t * a[5] + t * t * t * a[7] });
            }
            L (pts);
        };
        auto H = [&] (float x, float y, int dir, int col = 0, bool hollow = false)
        { Item i; i.kind = Head; i.x = x; i.y = y; i.dir = dir; i.col = col; i.hollow = hollow; P.push_back (i); };
        auto Bk = [&] (float x, float y, const char* t) { Item i; i.kind = Block; i.x = x; i.y = y; i.s = t; P.push_back (i); };
        auto T = [&] (float x, float y, const juce::String& s, float px, bool bold, int align, int col, int tap)
        { Item i; i.kind = Text; i.x = x; i.y = y; i.s = s; i.px = px; i.bold = bold; i.align = align; i.col = col; i.tap = tap; P.push_back (i); };
        float laneBase = 10.f;
        if (m == 0)
        {
            Bk (bx, ya, "A"); Bk (bx, yb, "B"); L ({ { N, ya }, { bx, ya } }); L ({ { N, yb }, { bx, yb } });
            T (N - 12.f, ya - 5.f, "IN L", 9.5f, false, 0, 3, -1); T (N - 12.f, yb - 5.f, "IN R", 9.5f, false, 0, 3, -1);
        }
        if (m == 1)
        {
            A = { 120.f, ym }; B = { 202.f, ym };
            Bk (76.f, ym, "A"); Bk (158.f, ym, "B"); L ({ { N, ym }, { 76.f, ym } }); L ({ { 120.f, ym }, { 151.f, ym } }); H (158.f, ym, 1);
            T (N - 12.f, ym - 5.f, "IN", 9.5f, false, 0, 3, -1);
        }
        if (m == 2)
        {
            Bk (bx, ya, "A"); Bk (bx, yb, "B"); L ({ { N, ya }, { bx, ya } }); T (N - 12.f, ya - 5.f, "IN", 9.5f, false, 0, 3, -1);
            L ({ { 187.f, ya + 7 }, { 199.f, ya + 7 }, { 199.f, ya + 14 }, { 131.f, yb - 14 }, { 131.f, yb - 7 }, { 143.f, yb - 7 } });
            L ({ { 187.f, yb - 7 }, { 199.f, yb - 7 }, { 199.f, yb - 14 }, { 131.f, ya + 14 }, { 131.f, ya + 7 }, { 143.f, ya + 7 } });
        }
        if (m == 3)
        {
            laneBase = 24.f;
            Bk (bx, ya, "A"); Bk (bx, yb, "B"); L ({ { N, ya }, { bx, ya } }); T (N - 12.f, ya - 5.f, "IN", 9.5f, false, 0, 3, -1);
            const float c1[8] = { 187.f, ya + 7, 212.f, ya + 7, 212.f, yb - 7, 194.f, yb - 7 };
            const float c2[8] = { 143.f, yb - 7, 118.f, yb - 7, 118.f, ya + 7, 136.f, ya + 7 };
            CV (c1); H (187.f, yb - 7, -1); CV (c2); H (143.f, ya + 7, 1);
        }
        const float rows[3] = { ya, ym, yb };
        const char* LB[3] = { "L", "C", "R" };
        std::vector<int> grpA, grpB;
        for (int i = 0; i < 3; ++i)
        {
            const auto& nm = tapNames()[juce::jlimit (0, 8, tp[i])];
            if (nm.startsWithChar ('A')) grpA.push_back (i);
            else if (nm.startsWithChar ('B')) grpB.push_back (i);
        }
        for (int i = 0; i < 3; ++i)
        {
            const auto name = tapNames()[juce::jlimit (0, 8, tp[i])];
            const bool isA = name.startsWithChar ('A'), isB = name.startsWithChar ('B'), src = isA || isB, mixk = name.contains ("Mix");
            const float py = rows[i];
            if (src)
            {
                const Src s = isA ? A : B;
                const auto& g = isA ? grpA : grpB;
                const int n = (int) g.size(), gi = (int) (std::find (g.begin(), g.end(), i) - g.begin());
                float sy = s.y;
                const float lane = s.r + laneBase + (isB ? 6.f : 0.f) + (m == 2 || m == 3 ? (float) i * 6.f : 0.f);
                if (m < 2 && n > 1) sy = s.y + (n == 2 ? (gi == 0 ? -7.f : 7.f) : (gi == 0 ? -7.f : gi == 1 ? 0.f : 7.f));
                std::vector<juce::Point<float>> pts { { s.r, sy } };
                if (sy != py) { pts.push_back ({ lane, sy }); pts.push_back ({ lane, py }); }
                pts.push_back ({ TX - 7.f, py });
                L (pts, mixk ? 0 : 1, 1.5f, name.contains ("Direct"));
            }
            H (TX, py, 1, mixk ? 0 : 1, ! src);
            T (TX - 9.f, py - 4.f, name, 9.5f, false, 1, src ? 2 : 3, i);
            T (TX + 9.f, py + 4.f, LB[i], 11.f, true, 0, src ? 2 : 3, -1);
        }
        return P;
    }

    int val[4] = { 0, 1, 0, 3 };
    std::unique_ptr<juce::ParameterAttachment> atts[4];
    std::vector<Item> items;
};

//==============================================================================
// Preset bar: < name > Save Load
class PresetBar : public juce::Component
{
public:
    explicit PresetBar (DDD1020AudioProcessor& p) : proc (p), prev ("prev", true), next ("next", true), save ("save", true), load ("load", true)
    {
        for (juce::Component* c : std::initializer_list<juce::Component*> { &prev, &next, &save, &load, &combo })
            addAndMakeVisible (c);
        combo.setJustificationType (juce::Justification::centred);
        combo.setColour (juce::ComboBox::arrowColourId, juce::Colours::transparentBlack);
        combo.setColour (juce::ComboBox::backgroundColourId, juce::Colours::transparentBlack);
        combo.setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
        combo.onChange = [this] { loadId (combo.getSelectedId()); };
        prev.onClick = [this] { step (-1); };
        next.onClick = [this] { step (1); };
        save.onClick = [this] { askSave(); };
        load.onClick = [this] { askLoad(); };
        rebuild();
        showCurrent();
    }

    // the keys and the name box: 854..1166 x 27..55 of the window (this component's origin is its top-left)
    void resized() override
    {
        prev.place (0, 0);
        combo.setBounds (26, 0, 172, 28);
        next.place (200, 0);
        save.place (230, 0);
        load.place (272, 0);
    }
    void lookAndFeelChanged() override
    {
        const auto& s = skinOf (*this);
        combo.setColour (juce::ComboBox::textColourId, s.headDark ? s.headInk : juce::Colour (0xff14181f));
    }

private:
    struct SaveCallback : public juce::ModalComponentManager::Callback
    {
        explicit SaveCallback (std::function<void (int)> f) : fn (std::move (f)) {}
        void modalStateFinished (int result) override { if (fn) fn (result); }
        std::function<void (int)> fn;
    };

    void rebuild()
    {
        combo.clear (juce::dontSendNotification);
        ids.clear();
        int section = -1;                                   // 0 = ORIGINAL (the manual's settings), 1 = CUSTOM
        for (int i = 0; i < DDD1020AudioProcessor::getNumFactoryPresets(); ++i)
        {
            const auto name = DDD1020AudioProcessor::getFactoryPresetName (i);
            const int sec = delay::isOriginalPreset (name.toStdString()) ? 0 : 1;
            if (sec != section)
            {
                if (section >= 0) combo.addSeparator();
                combo.addSectionHeading (sec == 0 ? "ORIGINAL" : "CUSTOM");
                section = sec;
            }
            combo.addItem (name, i + 1);
            ids.push_back (i + 1);
        }
        userFiles = proc.listUserPresets();
        if (userFiles.size() > 0)
        {
            combo.addSeparator();
            combo.addSectionHeading ("USER");
            for (int j = 0; j < userFiles.size(); ++j)
            {
                combo.addItem (userFiles[j].getFileNameWithoutExtension(), 1001 + j);
                ids.push_back (1001 + j);
            }
        }
    }

    void showCurrent()
    {
        const auto name = proc.getPresetName();
        for (int i = 0; i < combo.getNumItems(); ++i)
            if (combo.getItemText (i) == name)
            {
                combo.setSelectedItemIndex (i, juce::dontSendNotification);
                return;
            }
        combo.setSelectedId (0, juce::dontSendNotification);
        combo.setText (name, juce::dontSendNotification);
    }

    void loadId (int id)
    {
        if (id >= 1001)
        {
            const int j = id - 1001;
            if (j < userFiles.size()) proc.loadUserPreset (userFiles[j]);
        }
        else if (id >= 1)
            proc.applyFactoryPreset (id - 1);
    }

    void step (int delta)
    {
        if (ids.empty()) return;
        int pos = -1;
        for (size_t i = 0; i < ids.size(); ++i)
            if (ids[i] == combo.getSelectedId()) pos = (int) i;
        const int n = (int) ids.size();
        pos = pos < 0 ? (delta > 0 ? 0 : n - 1) : (pos + delta + n) % n;
        combo.setSelectedId (ids[(size_t) pos], juce::dontSendNotification);
        loadId (ids[(size_t) pos]);
    }

    void askSave()
    {
        auto* w = new juce::AlertWindow ("Save preset", "Name for the preset (an existing name is overwritten):",
                                         juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", proc.getPresetName() == "Init" ? juce::String() : proc.getPresetName(), "Name:");
        w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<PresetBar> safe (this);
        w->enterModalState (true, new SaveCallback ([safe, w] (int result)
        {
            if (result == 1 && safe != nullptr && safe->proc.saveUserPreset (w->getTextEditorContents ("name")))
            {
                safe->rebuild();
                safe->showCurrent();
            }
        }), true);
    }

    void askLoad()
    {
        auto dir = proc.getUserPresetDir();
        dir.createDirectory();
        chooser = std::make_unique<juce::FileChooser> ("Load a preset", dir, "*.sddpreset");
        juce::Component::SafePointer<PresetBar> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (safe != nullptr && f.existsAsFile() && safe->proc.loadUserPreset (f))
            {
                safe->rebuild();
                safe->showCurrent();
            }
        });
    }

    DDD1020AudioProcessor& proc;
    KeyButton prev, next, save, load;
    juce::ComboBox combo;
    std::vector<int> ids;
    juce::Array<juce::File> userFiles;
    std::unique_ptr<juce::FileChooser> chooser;
};

//==============================================================================
// The small "i" next to the DUAL DIGITAL DELAY print: opens the info overlay.
class InfoButton : public juce::Button
{
public:
    InfoButton() : juce::Button ("info") { setTooltip ("About, controls and skins"); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto& s = skinOf (*this);
        const auto c = (over || down) ? s.accent : s.headDim.interpolatedWith (s.headInk, 0.35f);
        const auto r = getLocalBounds().toFloat().reduced (1.5f);
        g.setColour (c);
        g.drawEllipse (r, 1.3f);
        g.setFont (uiFont (s, r.getHeight() * 0.78f, true));
        g.drawText ("i", r.translated (0.f, 0.3f), juce::Justification::centred, false);
    }
};

// A flat text key for the overlay
class TextKey : public juce::Button
{
public:
    explicit TextKey (const juce::String& t) : juce::Button (t) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        const auto& s = skinOf (*this);
        g.setColour (s.boxFill.withAlpha (down ? 1.f : 0.85f));
        g.fillRoundedRectangle (r, juce::jmin (4.f, s.radius));
        g.setColour (over ? s.accent : s.edge.interpolatedWith (s.ink, 0.3f));
        g.drawRoundedRectangle (r, juce::jmin (4.f, s.radius), 1.f);
        g.setColour (over ? s.accent : s.ink);
        g.setFont (uiFont (s, 11.f, true, 0.04f));
        g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred, false);
    }
};

// Info overlay: name, version, credit, a short overview of the controls, acknowledgements, licence and the skins keys. Click outside
// the card, the cross or press Esc to close it.
class InfoOverlay : public juce::Component
{
public:
    static constexpr int kCardW = 780, kCardH = 436;

    InfoOverlay()
    {
        setWantsKeyboardFocus (true);
        repoLink.setTooltip ("Opens your web browser");
        for (juce::Component* c : std::initializer_list<juce::Component*> { &repoLink, &reload, &folder })
            addAndMakeVisible (c);
        reload.onClick = [this] { if (onReloadSkins) onReloadSkins(); };
        folder.onClick = [this] { if (onShowSkinsFolder) onShowSkinsFolder(); };
    }

    std::function<void()> onReloadSkins, onShowSkinsFolder;

    void setSkinStatus (const SkinSet& skins)
    {
        status = "Skin file: " + skins.source;
        if (skins.note.isNotEmpty()) status << "  (" << skins.note << ")";
        repaint();
    }

    void show() { setVisible (true); toFront (true); grabKeyboardFocus(); }
    void hide() { setVisible (false); }

    void lookAndFeelChanged() override
    {
        const auto& s = skinOf (*this);
        repoLink.setFont (uiFont (s, 11.5f, true), false, juce::Justification::centredLeft);
        repoLink.setColour (juce::HyperlinkButton::textColourId, s.accent);
    }

    void resized() override
    {
        const auto c = card();
        repoLink.setBounds (c.getX() + 28, c.getY() + 356, 400, 20);
        reload.setBounds (c.getX() + 84, c.getY() + 394, 118, 24);
        folder.setBounds (c.getX() + 210, c.getY() + 394, 150, 24);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& s = skinOf (*this);
        g.fillAll (juce::Colours::black.withAlpha (0.6f));
        const auto c = card().toFloat();
        const auto fill = s.dark ? s.panel.interpolatedWith (juce::Colours::black, 0.3f) : s.panel.interpolatedWith (juce::Colours::white, 0.6f);
        g.setColour (fill);
        g.fillRoundedRectangle (c, s.radius + 2.f);
        g.setColour (s.edge.interpolatedWith (s.ink, 0.25f));
        g.drawRoundedRectangle (c.reduced (0.5f), s.radius + 2.f, 1.2f);

        const float x0 = c.getX() + 28.f, w = c.getWidth() - 56.f;
        float y = c.getY() + 22.f;

        // name, version, credit
        g.setColour (s.accent);
        g.setFont (uiFont (s, 28.f, true));
        g.drawText ("DDD-1020", juce::Rectangle<float> (x0, y, 200.f, 32.f), juce::Justification::left, false);
        g.setColour (s.dim);
        g.setFont (uiFont (s, 11.f, true, 0.3f));
        {   // right after the name, as in the header (gap of about a third of the name's height)
            const float nameW = juce::GlyphArrangement::getStringWidth (uiFont (s, 28.f, true), "DDD-1020");
            g.drawText ("DUAL DIGITAL DELAY", juce::Rectangle<float> (x0 + nameW + 10.f, y + 12.f, 260.f, 16.f), juce::Justification::left, false);
        }
        g.setFont (uiFont (s, 11.f));
        g.drawText ("Version " JucePlugin_VersionString, juce::Rectangle<float> (x0, y + 2.f, w - 24.f, 16.f), juce::Justification::right, false);
        g.drawText ("2026", juce::Rectangle<float> (x0, y + 17.f, w - 24.f, 16.f), juce::Justification::right, false);
        y += 36.f;
        g.setColour (s.ink);
        g.setFont (uiFont (s, 13.f));
        g.drawText ("Modelled by Rutger @ Nucleon FX", juce::Rectangle<float> (x0, y, w, 18.f), juce::Justification::left, false);
        y += 28.f;
        rule (g, x0, y, w);

        // controls
        y += 10.f;
        heading (g, "CONTROLS", x0, y);
        y += 18.f;
        const float colW = (w - 24.f) * 0.5f;
        float yl = y, yr = y;
        for (int i = 0; i < kNumItems; ++i)
        {
            const bool left = i < (kNumItems + 1) / 2;
            float& yy = left ? yl : yr;
            yy += item (g, kItems[i][0], kItems[i][1], left ? x0 : x0 + colW + 24.f, yy, colW) + 5.f;
        }

        // acknowledgements and licence
        y = c.getY() + 266.f;
        rule (g, x0, y, w);
        y += 10.f;
        heading (g, "ACKNOWLEDGEMENTS AND LICENCE", x0, y);
        juce::AttributedString a;
        a.append ("Inspired by the KORG SDD-1200 Sampling Digital Delay, without any affiliation with or endorsement by KORG Inc. This is not a "
                  "component-for-component simulation of the original, and new features such as Dynamic Delay have been added. "
                  "KORG and SDD-1200 are trademarks of KORG Inc. VST is a registered trademark of Steinberg Media Technologies GmbH.\n"
                  "Copyright (C) 2026 Rutger Ockhorst (Nucleon FX). Free software under the GNU AGPLv3, without any warranty. Made with JUCE.", uiFont (s, 10.5f), s.dim);
        a.setWordWrap (juce::AttributedString::byWord);
        juce::TextLayout tl;
        tl.createLayout (a, w);
        tl.draw (g, { x0, y + 18.f, w, tl.getHeight() });

        // skins
        y = c.getY() + 384.f;
        rule (g, x0, y, w);
        heading (g, "SKINS", x0, y + 15.f);
        g.setColour (s.dim);
        g.setFont (uiFont (s, 10.5f));
        g.drawFittedText (status, juce::Rectangle<int> ((int) c.getX() + 374, (int) c.getY() + 392, (int) c.getWidth() - 402, 28), juce::Justification::centredLeft, 2);

        // close cross
        const auto x = closeArea().toFloat().reduced (5.f);
        g.setColour (overClose ? s.accent : s.dim);
        g.drawLine (x.getX(), x.getY(), x.getRight(), x.getBottom(), 1.6f);
        g.drawLine (x.getRight(), x.getY(), x.getX(), x.getBottom(), 1.6f);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const bool o = closeArea().contains (e.getPosition());
        if (o != overClose) { overClose = o; repaint (closeArea()); }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (closeArea().contains (e.getPosition()) || ! card().contains (e.getPosition())) hide();
    }
    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::escapeKey) { hide(); return true; }
        return false;
    }

private:
    static constexpr int kNumItems = 10;
    static constexpr const char* kItems[kNumItems][2] = {
        { "Delay time", "TIME (MS) range \xc3\x97 FACTOR. TAP sets the delay from your taps, SYNC snaps FACTOR to note values." },
        { "Regeneration", "FEEDBACK amount: in phase (CW) or out of phase (CCW). FILTER on the repeats: high cut (CW) or low cut (CCW)." },
        { "Modulation", "INTENSITY and FREQUENCY of the LFO." },
        { "Output", "DIRECT and EFFECT level of each delay." },
        { "Dynamic Delay", "Turns the echoes down while you play and fades them back in when the input drops below the threshold." },
        { "Routing", "Parallel, Serial, Cross FB or Open FB. Click the L, C or R output in the diagram to choose what it plays." },
        { "Mod Mode", "LFOs A and B run separately, in phase or out of phase." },
        { "Character", "VINTAGE: characteristic noise, limited bandwidth and a triangle LFO. MODERN: flat frequency response and a sine LFO." },
        { "Keys", "A\xe2\x86\x94" "B swaps the delays, A\xe2\x86\x92" "B copies A to B, dotted-eighth sets B to 1.5 \xc3\x97 A, golden ratio to 1.618 \xc3\x97 A." },
        { "Window & Skins", "Drag the corner to resize. Custom skins go in the skins folder." } };

    juce::Rectangle<int> card() const { return juce::Rectangle<int> (kCardW, kCardH).withCentre (getLocalBounds().getCentre()); }
    juce::Rectangle<int> closeArea() const { const auto c = card(); return { c.getRight() - 34, c.getY() + 10, 24, 24 }; }

    void rule (juce::Graphics& g, float x, float y, float w) const
    {
        const auto& s = skinOf (*this);
        g.setColour (s.edge.interpolatedWith (s.ink, 0.1f));
        g.fillRect (x, y, w, 1.f);
    }
    void heading (juce::Graphics& g, const char* t, float x, float y) const
    {
        const auto& s = skinOf (*this);
        g.setColour (s.accent);
        g.setFont (uiFont (s, 10.5f, true, 0.12f));
        g.drawText (t, juce::Rectangle<float> (x, y, 400.f, 14.f), juce::Justification::left, false);
    }
    // a bold term followed by its text, wrapped to the column; returns the height used
    float item (juce::Graphics& g, const char* term, const char* text, float x, float y, float w) const
    {
        const auto& s = skinOf (*this);
        juce::AttributedString a;
        a.append (juce::String::fromUTF8 (term) + "  ", uiFont (s, 11.5f, true), s.ink);
        a.append (juce::String::fromUTF8 (text), uiFont (s, 11.5f), s.ink.interpolatedWith (s.panel, 0.2f));
        a.setWordWrap (juce::AttributedString::byWord);
        a.setLineSpacing (1.f);
        juce::TextLayout tl;
        tl.createLayout (a, w);
        tl.draw (g, { x, y, w, tl.getHeight() });
        return tl.getHeight();
    }

    juce::HyperlinkButton repoLink { "Source code and licence: github.com/nucleonfx/DDD-1020", juce::URL ("https://github.com/nucleonfx/DDD-1020") };
    TextKey reload { "RELOAD SKINS" }, folder { "OPEN SKINS FOLDER" };
    juce::String status;
    bool overClose = false;
};

//==============================================================================
class Content : public juce::Component
{
public:
    static constexpr int kW = 1192, kH = 472;
    static constexpr float kSwitchY = 41.f;                    // centre line of the header: MOD MODE, CHARACTER and the preset bar

    explicit Content (DDD1020AudioProcessor& p)
        : proc (p),
          tapA ("tap", true), syncA ("sync", false), tapB ("tap", true), syncB ("sync", false),
          swapKey ("swap", true), copyKey ("copy", true), dottedKey ("dotted", false), goldenKey ("golden", false),
          routeDiagram (p.apvts),
          routeSlider (p.apvts, "routing", { 50.25f + 846.f, 126.75f + 846.f, 203.25f + 846.f, 279.75f + 846.f }, 214.f, { "PARALLEL", "SERIAL", "CROSS FB", "OPEN FB" }, true, false),
          modeSlider (p.apvts, "mode", { 719.f, 785.f }, kSwitchY, { "VINTAGE", "MODERN" }, false, true),
          mmSlider (p.apvts, "modmode", { 505.f, 575.f, 645.f }, kSwitchY, { "SEPARATE", "IN PHASE", "OUT PHASE" }, false, true),
          presetBar (p)
    {
        setLookAndFeel (&lnf);
        auto& s = p.apvts;
        static const juce::String ten = "0:0|1:1|2:2|3:3|4:4|5:5|6:6|7:7|8:8|9:9|10:10";
        const juce::String scaleRange = "0:2|2:8|4:32|6:128|8:512|10:1024";
        const juce::String scaleFactor = juce::String::fromUTF8 ("0:\xC3\x97" "0.25|5:\xC3\x97" "0.5|10:\xC3\x97" "1");
        const juce::String scaleFb = juce::String::fromUTF8 ("0:\xE2\x88\x92" "10|2.5:\xE2\x88\x92" "5|5:0|7.5:5|10:10");
        for (int u = 0; u < 2; ++u)
        {
            const juce::String pre = u == 0 ? "a_" : "b_";
            auto& c = unit[u];
            auto mk = [&] (const char* key, const juce::String& scale) { auto k = std::make_unique<KnobCell> (s, pre + key, scale); addAndMakeVisible (*k); return k; };
            c.level = mk ("level", ten);          c.range = mk ("range", scaleRange);  c.factor = mk ("factor", scaleFactor);
            c.feedback = mk ("feedback", scaleFb); c.filter = mk ("filter", "0:LOW|5:0|10:HIGH");
            c.modInt = mk ("modint", ten);        c.modFreq = mk ("modfreq", ten);
            c.direct = mk ("direct", ten);        c.effect = mk ("effect", ten);
            const int ui = u;
            auto& rs = *c.range;
            rs.textFromValueFunction = [this, ui] (double) { return proc.getDelayText (ui); };
            rs.valueFromTextFunction = [this, ui, pre] (const juce::String& t)
            {
                proc.setDelayFromText (ui, t);
                return (double) proc.apvts.getRawParameterValue (pre + "range")->load();
            };
            rs.updateText();
            c.factor->valueFromTextFunction = [] (const juce::String& t)
            {
                const float f = t.retainCharacters ("0123456789.").getFloatValue();
                return (double) delay::dialFromFactor (f > 0.f ? f : 0.25f);
            };
            c.filter->valueFromTextFunction = [] (const juce::String& t)
            {
                if (t.containsIgnoreCase ("off")) return 0.0;
                double v = t.retainCharacters ("0123456789.").getDoubleValue();
                if (t.containsIgnoreCase ("low") || t.trim().startsWith ("-") || t.contains (juce::String::fromUTF8 ("\xE2\x88\x92"))) v = -v;
                return juce::jlimit (-10.0, 10.0, v);
            };
            addAndMakeVisible (c.meter);
            addAndMakeVisible (c.lamp);
        }
        for (auto* k : { &tapA, &syncA, &tapB, &syncB, &swapKey, &copyKey, &dottedKey, &goldenKey })
            addAndMakeVisible (*k);
        tapA.onClick = [this] { proc.tapTempo (0); };
        tapB.onClick = [this] { proc.tapTempo (1); };
        syncA.setClickingTogglesState (true);
        syncB.setClickingTogglesState (true);
        syncAttA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, "a_sync", syncA);
        syncAttB = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, "b_sync", syncB);
        swapKey.onClick = [this] { proc.swapUnits(); };
        copyKey.onClick = [this] { proc.copyAToB(); };
        ratioAtt = std::make_unique<juce::ParameterAttachment> (*s.getParameter ("ratio"), [this] (float v)
        {
            ratioVal = (int) std::lround (v);
            dottedKey.setToggleState (ratioVal == 1, juce::dontSendNotification);
            goldenKey.setToggleState (ratioVal == 2, juce::dontSendNotification);
            refreshEnabled();
        });
        dottedKey.onClick = [this] { ratioAtt->setValueAsCompleteGesture (ratioVal == 1 ? 0.f : 1.f); };
        goldenKey.onClick = [this] { ratioAtt->setValueAsCompleteGesture (ratioVal == 2 ? 0.f : 2.f); };

        for (int u = 0; u < 2; ++u)
        {
            auto* pr = s.getParameter (u == 0 ? "a_sync" : "b_sync");
            syncView[u] = std::make_unique<juce::ParameterAttachment> (*pr, [this, u] (float v) { syncOn[u] = v > 0.5f; refreshEnabled(); });
            syncView[u]->sendInitialUpdate();
        }
        modeView = std::make_unique<juce::ParameterAttachment> (*s.getParameter ("modmode"), [this] (float v) { modMode = (int) std::lround (v); refreshEnabled(); });
        modeView->sendInitialUpdate();
        ratioAtt->sendInitialUpdate();

        routeSlider.onUserChange = [&p] (int r)         // choosing a routing also patches its usual outputs
        {
            int l = 0, rr = 0, c = 0;
            delay::defaultTaps (r, l, rr, c);
            const std::pair<const char*, int> list[] = { { "tapl", l }, { "tapr", rr }, { "tapc", c } };
            for (auto& kv : list)
                if (auto* prm = p.apvts.getParameter (kv.first))
                {
                    prm->beginChangeGesture();
                    prm->setValueNotifyingHost (prm->convertTo0to1 ((float) kv.second));
                    prm->endChangeGesture();
                }
        };

        // dynamics
        const char* dids[3] = { "duckamt", "duckthr", "duckrel" };
        const juce::String dscale[3] = { "0:0|5:50|10:100", juce::String::fromUTF8 ("0:\xE2\x88\x92" "60|5:\xE2\x88\x92" "30|10:0"), "0:20|5:250|10:2k" };
        for (int i = 0; i < 3; ++i) { dyn[i] = std::make_unique<KnobCell> (s, dids[i], dscale[i]); addAndMakeVisible (*dyn[i]); }
        addAndMakeVisible (dynLamp);
        for (juce::Component* c : std::initializer_list<juce::Component*> { &routeDiagram, &routeSlider, &modeSlider, &mmSlider, &presetBar })
            addAndMakeVisible (c);

        // info: the "i" after the DUAL DIGITAL DELAY print opens the overlay (which also has the skins keys)
        addAndMakeVisible (infoButton);
        infoButton.onClick = [this] { info.show(); };
        info.onReloadSkins = [this] { reloadSkins(); };
        info.onShowSkinsFolder = [] { auto d = skinsFolder(); d.createDirectory(); d.revealToUser(); };
        info.setSkinStatus (skins);
        addChildComponent (info);

        // last, so that everything above gets the skin
        modeAtt = std::make_unique<juce::ParameterAttachment> (*s.getParameter ("mode"), [this] (float v) { useSkin (v > 0.5f); });
        modeAtt->sendInitialUpdate();
    }

    ~Content() override { modeAtt.reset(); setLookAndFeel (nullptr); }

    void updateMeters (const DDD1020AudioProcessor::MeterValues& m)
    {
        unit[0].meter.setPeak (m.inA.load());  unit[1].meter.setPeak (m.inB.load());
        unit[0].lamp.setLevel (0.5f * (m.lfoA.load() + 1.f));  unit[1].lamp.setLevel (0.5f * (m.lfoB.load() + 1.f));
        dynLamp.setLevel (m.duck.load());
        for (auto& u : unit) u.range->updateText();       // the box follows range, factor, Sync, tempo and the ratio keys
    }

    void reloadSkins() { skins = loadSkins (*builtIn); useSkin (modern); info.setSkinStatus (skins); }

    void paint (juce::Graphics& g) override
    {
        if (lnf.skin.images != nullptr) drawSprite (g, lnf.skin.images->panel, 0.f, 0.f, (float) kW, (float) kH);
    }

    void resized() override
    {
        const bool top = lnf.skin.routingTop;
        const int y0s[2] = { 64, 266 };
        static const int cx[9] = { 85, 178, 244, 379, 445, 539, 605, 719, 785 };
        for (int u = 0; u < 2; ++u)
        {
            auto& c = unit[u];
            const int cy = y0s[u] + 107;
            KnobCell* ks[9] = { c.level.get(), c.range.get(), c.factor.get(), c.feedback.get(), c.filter.get(), c.modInt.get(), c.modFreq.get(), c.direct.get(), c.effect.get() };
            for (int i = 0; i < 9; ++i) ks[i]->place (cx[i], cy);
            c.meter.setBounds (30, y0s[u] + 67, 14, 66);
            c.lamp.place (650, cy);
            (u == 0 ? tapA : tapB).place (16 + 116 + 147, y0s[u] + 85);
            (u == 0 ? syncA : syncB).place (16 + 116 + 147, y0s[u] + 109);
        }
        const int yr = top ? 64 : 266, yd = top ? 266 : 64;
        routeDiagram.setBounds (846, yr + 26, RoutingDiagram::kW, RoutingDiagram::kH);
        routeSlider.setYCentre ((float) (yr + 150));
        for (int i = 0; i < 3; ++i) dyn[i]->place (846 + 47 + 66 * i, yd + 107);
        dynLamp.place (846 + 226, yd + 107);
        const int yc[4] = { 59, 90, 124, 155 };
        KeyButton* ek[4] = { &swapKey, &copyKey, &dottedKey, &goldenKey };
        for (int i = 0; i < 4; ++i) ek[i]->place (1127 - 30, yd + yc[i] - 13);
        presetBar.setBounds (854, 27, 312, 28);
        infoButton.setBounds (445, 33, 16, 16);                // after the DUAL DIGITAL DELAY print (x 234 .. 433, y 36.5 .. 45.5)
        info.setBounds (getLocalBounds());
    }

private:
    struct UnitCtl
    {
        std::unique_ptr<KnobCell> level, range, factor, feedback, filter, modInt, modFreq, direct, effect;
        HeadroomMeter meter;
        Lamp lamp;
    };

    void useSkin (bool wantModern)
    {
        modern = wantModern;
        lnf.setSkin (modern ? skins.modern : skins.vintage);
        sendLookAndFeelChange();
        resized();
        repaint();
    }

    // B's time controls follow A while a ratio key is pushed; with Sync on the TAP key does nothing; B's frequency dial does
    // nothing in the In / Out Phase modes (both LFOs are A's).
    void refreshEnabled()
    {
        const bool locked = ratioVal > 0;
        unit[1].range->setDimmed (locked);
        unit[1].factor->setDimmed (locked);
        syncB.setKeyEnabled (! locked);
        tapB.setKeyEnabled (! locked && ! syncOn[1]);
        tapA.setKeyEnabled (! syncOn[0]);
        unit[1].modFreq->setDimmed (modMode > 0);
    }

    DDD1020AudioProcessor& proc;
    juce::SharedResourcePointer<BuiltInSkins> builtIn;
    SkinSet skins { loadSkins (*builtIn) };
    PanelLookAndFeel lnf;
    bool modern = false;
    UnitCtl unit[2];
    KeyButton tapA, syncA, tapB, syncB, swapKey, copyKey, dottedKey, goldenKey;
    RoutingDiagram routeDiagram;
    SpriteSlider routeSlider, modeSlider, mmSlider;
    PresetBar presetBar;
    std::unique_ptr<KnobCell> dyn[3];
    Lamp dynLamp;
    InfoButton infoButton;
    InfoOverlay info;
    bool syncOn[2] = { false, false };
    int ratioVal = 0, modMode = 0;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> syncAttA, syncAttB;
    std::unique_ptr<juce::ParameterAttachment> ratioAtt, syncView[2], modeView, modeAtt;
};
} // namespace ui

//==============================================================================
class DDD1020AudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr float kScale = 1.5f;      // default size about 1788 x 708; the window can be dragged between 1.0x and 2.0x

    explicit DDD1020AudioProcessorEditor (DDD1020AudioProcessor& p)
        : juce::AudioProcessorEditor (p), proc (p), content (p)
    {
        addAndMakeVisible (content);
        content.setBounds (0, 0, ui::Content::kW, ui::Content::kH);
        constexpr float w = (float) ui::Content::kW, h = (float) ui::Content::kH;
        setResizable (true, true);
        setResizeLimits (juce::roundToInt (w * 1.0f), juce::roundToInt (h * 1.0f), juce::roundToInt (w * 2.0f), juce::roundToInt (h * 2.0f));
        getConstrainer()->setFixedAspectRatio ((double) w / (double) h);
        setSize (juce::roundToInt (w * kScale), juce::roundToInt (h * kScale));
        startTimerHz (30);
    }

    ~DDD1020AudioProcessorEditor() override { stopTimer(); }

    void resized() override
    {
        content.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) ui::Content::kW));
    }

private:
    void timerCallback() override { content.updateMeters (proc.meterValues); }

    DDD1020AudioProcessor& proc;
    ui::Content content;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DDD1020AudioProcessorEditor)
};

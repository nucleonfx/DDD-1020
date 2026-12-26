#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
using FloatParam  = juce::AudioParameterFloat;
using ChoiceParam = juce::AudioParameterChoice;
using BoolParam   = juce::AudioParameterBool;
using Attr        = juce::AudioParameterFloatAttributes;

// the settings of one delay unit (IDs without their a_ / b_ prefix)
constexpr const char* kUnitParameters[] = { "level", "range", "factor", "sync", "feedback", "filter", "modint", "modfreq", "direct", "effect" };

float logSkew (float lo, float hi, float centre)
{
    return std::log (0.5f) / std::log ((centre - lo) / (hi - lo));
}

// The unit is part of the displayed text (so the dial's value box reads e.g. "128 ms").
std::function<juce::String (float, int)> withUnit (const juce::String& unit, int decimals)
{
    return [unit, decimals] (float v, int) { return unit.isEmpty() ? juce::String (v, decimals) : juce::String (v, decimals) + " " + unit; };
}

void addUnit (juce::AudioProcessorValueTreeState::ParameterLayout& layout, const juce::String& id, const juce::String& name)
{
    auto pid = [&] (const char* suffix) { return juce::ParameterID { id + "_" + suffix, 1 }; };
    auto dial = [] (int d) { return Attr().withStringFromValueFunction ([d] (float v, int) { return juce::String (v, d); }); };

    layout.add (std::make_unique<FloatParam> (pid ("level"), name + " Input Level",
                juce::NormalisableRange<float> (0.f, 10.f, 0.01f), 7.f, dial (1)));
    {
        juce::StringArray names;
        for (float r : delay::kRangeMs) names.add (juce::String ((int) r));
        layout.add (std::make_unique<ChoiceParam> (pid ("range"), name + " Delay Range (ms)", names, delay::kDefaultRange));
    }
    layout.add (std::make_unique<FloatParam> (pid ("factor"), name + " Delay Factor",
                juce::NormalisableRange<float> (0.f, 1.f, 0.0005f), 0.5f,
                Attr().withStringFromValueFunction ([] (float v, int) { return "x" + juce::String (delay::factorFromDial (v), 2); })));
    layout.add (std::make_unique<BoolParam>  (pid ("sync"), name + " Tempo Sync", false));
    layout.add (std::make_unique<FloatParam> (pid ("feedback"), name + " Feedback",
                juce::NormalisableRange<float> (-10.f, 10.f, 0.01f), 3.f, dial (1)));
    layout.add (std::make_unique<FloatParam> (pid ("filter"), name + " Filter (low cut - high cut)",
                juce::NormalisableRange<float> (-10.f, 10.f, 0.01f), 0.f,
                Attr().withStringFromValueFunction ([] (float v, int)
                {
                    if (std::fabs (v) < 0.05f) return juce::String ("Off");
                    return juce::String (v < 0.f ? "Low cut " : "High cut ") + juce::String (std::fabs (v), 1);
                })));
    layout.add (std::make_unique<FloatParam> (pid ("modint"), name + " Mod Intensity",
                juce::NormalisableRange<float> (0.f, 10.f, 0.01f), 0.f, dial (1)));
    layout.add (std::make_unique<FloatParam> (pid ("modfreq"), name + " Mod Frequency",
                juce::NormalisableRange<float> (0.f, 10.f, 0.01f), 3.f, dial (1)));
    layout.add (std::make_unique<FloatParam> (pid ("direct"), name + " Direct Level",
                juce::NormalisableRange<float> (0.f, 10.f, 0.01f), 10.f, dial (1)));
    layout.add (std::make_unique<FloatParam> (pid ("effect"), name + " Effect Level",
                juce::NormalisableRange<float> (0.f, 10.f, 0.01f), 5.f, dial (1)));
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout DDD1020AudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<ChoiceParam> (juce::ParameterID { "routing", 1 }, "Routing",
                juce::StringArray { "Parallel", "Serial (A > B)", "Cross FB", "Open FB" }, 0));
    {
        const juce::StringArray tapNames { "Off", "A +Mix", "A -Mix", "B +Mix", "B -Mix", "A Direct", "B Direct", "A Effect", "B Effect" };
        layout.add (std::make_unique<ChoiceParam> (juce::ParameterID { "tapl", 1 }, "Output Left",   tapNames, delay::TapAMixPlus));
        layout.add (std::make_unique<ChoiceParam> (juce::ParameterID { "tapr", 1 }, "Output Right",  tapNames, delay::TapBMixPlus));
        layout.add (std::make_unique<ChoiceParam> (juce::ParameterID { "tapc", 1 }, "Output Centre", tapNames, delay::TapOff));
    }
    layout.add (std::make_unique<ChoiceParam> (juce::ParameterID { "modmode", 1 }, "Mod Mode",
                juce::StringArray { "Separate", "In Phase (A's LFO)", "Out Phase (A's LFO)" }, 0));
    {
        juce::StringArray names;   // B follows A: Off, dotted eighth (x1.5), golden ratio (x1.618)
        for (auto* n : delay::kRatioNames) names.add (n);
        layout.add (std::make_unique<ChoiceParam> (juce::ParameterID { "ratio", 1 }, "B Time vs A", names, 0));
    }
    layout.add (std::make_unique<FloatParam> (juce::ParameterID { "duckamt", 1 }, "Dynamics Amount",
                juce::NormalisableRange<float> (0.f, 100.f, 0.1f), 0.f,
                Attr().withStringFromValueFunction (withUnit ("%", 0))));
    layout.add (std::make_unique<FloatParam> (juce::ParameterID { "duckthr", 1 }, "Dynamics Threshold",
                juce::NormalisableRange<float> (-60.f, 0.f, 0.1f), -30.f,
                Attr().withStringFromValueFunction (withUnit ("dB", 1))));
    layout.add (std::make_unique<FloatParam> (juce::ParameterID { "duckrel", 1 }, "Dynamics Release",
                juce::NormalisableRange<float> (20.f, 2000.f, 1.f, logSkew (20.f, 2000.f, 250.f)), 300.f,
                Attr().withStringFromValueFunction (withUnit ("ms", 0))));
    addUnit (layout, "a", "A");
    addUnit (layout, "b", "B");
    return layout;
}

DDD1020AudioProcessor::DDD1020AudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "SDD1200", createLayout())   // the tag of the saved state: changing it would break saved projects
{
    pa = fetchUnit ("a");
    pb = fetchUnit ("b");
    pRouting   = apvts.getRawParameterValue ("routing");
    pTapL      = apvts.getRawParameterValue ("tapl");
    pTapR      = apvts.getRawParameterValue ("tapr");
    pTapC      = apvts.getRawParameterValue ("tapc");
    pModMode   = apvts.getRawParameterValue ("modmode");
    pDuckAmt   = apvts.getRawParameterValue ("duckamt");
    pDuckThr   = apvts.getRawParameterValue ("duckthr");
    pDuckRel   = apvts.getRawParameterValue ("duckrel");
    pRatio     = apvts.getRawParameterValue ("ratio");
    applyFactoryPreset (delay::startupPresetIndex()); // a fresh instance starts on the "Initial" patch (a saved project overrides it)
}

DDD1020AudioProcessor::UnitPtrs DDD1020AudioProcessor::fetchUnit (const juce::String& id)
{
    auto g = [&] (const char* s) { return apvts.getRawParameterValue (id + "_" + s); };
    return { g ("level"), g ("range"), g ("factor"), g ("sync"), g ("feedback"), g ("filter"),
             g ("modint"), g ("modfreq"), g ("direct"), g ("effect") };
}

void DDD1020AudioProcessor::readUnit (const UnitPtrs& p, delay::UnitParams& u) const
{
    u.inputGain = delay::levelGain (p.level->load());
    u.feedback  = delay::feedbackFromDial (p.feedback->load());
    u.filter    = p.filter->load() * 0.1f;
    u.modAmount = delay::modAmountFromDial (p.modInt->load());
    u.modRateHz = delay::modRateFromDial (p.modFreq->load());
    u.direct    = p.direct->load() * 0.1f;
    u.effect    = p.effect->load() * 0.1f;
}

float DDD1020AudioProcessor::unitDelayMs (int unit, int* noteOut) const
{
    const auto& u = unit == 0 ? pa : pb;
    const int ratio = (int) std::lround (pRatio->load());
    if (unit == 1 && ratio > 0)                     // B follows A while a ratio button is active
    {
        if (noteOut) *noteOut = -1;
        return delay::ratioDelayMs (unitDelayMs (0), ratio);
    }
    return delay::resolveDelayMs (juce::jlimit (0, delay::kNumRanges - 1, (int) std::lround (u.range->load())), u.factor->load(),
                                u.sync->load() > 0.5f, lastBpm.load(), noteOut);
}

juce::String DDD1020AudioProcessor::getDelayText (int unit) const
{
    int note = -1;
    const float ms = unitDelayMs (unit, &note);
    if (note >= 0)
        return juce::String (delay::kNoteNames[note]);
    return ms < 10.f ? juce::String (ms, 1) + " ms" : ms < 1000.f ? juce::String (juce::roundToInt (ms)) + " ms"
                                                                   : juce::String (ms / 1000.f, 2) + " s";
}

bool DDD1020AudioProcessor::setDelayFromText (int unit, const juce::String& text)
{
    const juce::String prefix = unit == 0 ? "a" : "b";
    const auto t = text.trim();
    float ms = -1.f; bool note = false;
    const int n = delay::noteFromName (t.toStdString());
    if (n >= 0) { ms = delay::msFromNote (n, lastBpm.load()); note = true; }
    else if (t.containsAnyOf ("0123456789"))
    {
        ms = t.retainCharacters ("0123456789.,").replaceCharacter (',', '.').getFloatValue();
        if (t.endsWithIgnoreCase ("s") && ! t.endsWithIgnoreCase ("ms"))
            ms *= 1000.f;
    }
    if (ms <= 0.f)
        return false;
    int range = 0; float dial = 0.f;
    delay::rangeFromMs (ms, (int) std::lround (apvts.getRawParameterValue (prefix + "_range")->load()), range, dial);
    setParameterPlain (prefix + "_range", (float) range);
    setParameterPlain (prefix + "_factor", dial);
    setParameterPlain (prefix + "_sync", note ? 1.f : 0.f);
    return true;
}

void DDD1020AudioProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
}

bool DDD1020AudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void DDD1020AudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    for (int ch = numIn; ch < numOut; ++ch)
        buffer.clear (ch, 0, numSamples);

    // host tempo (falls back to the last known tempo, 120 BPM in a standalone/no-tempo host)
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm())
                lastBpm.store (*bpm);

    delay::Params p;
    readUnit (pa, p.a);
    readUnit (pb, p.b);

    // delay time = range x factor; with Sync on, the factor dial snaps to a note value inside the range's band.
    // B can be tied to A by the dotted-eighth / golden-ratio buttons.
    p.a.delayMs = unitDelayMs (0);
    p.b.delayMs = unitDelayMs (1);
    p.routing   = (int) std::lround (pRouting->load());
    p.modMode   = (int) std::lround (pModMode->load());
    p.tapL      = juce::jlimit (0, delay::kNumTaps - 1, (int) std::lround (pTapL->load()));
    p.tapR      = juce::jlimit (0, delay::kNumTaps - 1, (int) std::lround (pTapR->load()));
    p.tapC      = juce::jlimit (0, delay::kNumTaps - 1, (int) std::lround (pTapC->load()));
    // the bandwidth follows the memory clock, i.e. delay / range (a ratio-linked B uses its own range selector)
    p.a.clockFactor = delay::clockFactorFor (p.a.delayMs, juce::jlimit (0, delay::kNumRanges - 1, (int) std::lround (pa.range->load())));
    p.b.clockFactor = delay::clockFactorFor (p.b.delayMs, juce::jlimit (0, delay::kNumRanges - 1, (int) std::lround (pb.range->load())));
    p.duckAmount    = pDuckAmt->load() * 0.01f;
    p.duckThreshDb  = pDuckThr->load();
    p.duckReleaseMs = pDuckRel->load();
    engine.setParams (p);

    float* left  = buffer.getWritePointer (0);
    float* right = numOut > 1 ? buffer.getWritePointer (1) : nullptr;

    for (int i = 0; i < numSamples; ++i)
    {
        const float inL = left[i];
        const float inR = right != nullptr ? right[i] : inL;
        float oL = 0.f, oR = 0.f;
        engine.process (inL, inR, oL, oR);
        left[i] = oL;
        if (right != nullptr) right[i] = oR;
    }

    const auto& m = engine.meters();
    meterValues.inA.store (m.inPeak[0]);  meterValues.inB.store (m.inPeak[1]);
    meterValues.lfoA.store (m.lfo[0]);    meterValues.lfoB.store (m.lfo[1]);
    meterValues.duck.store (m.duck);
}

void DDD1020AudioProcessor::setParameterPlain (const juce::String& id, float plainValue)
{
    if (auto* prm = apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (plainValue));
        prm->endChangeGesture();
    }
}

void DDD1020AudioProcessor::swapUnits()
{
    for (auto* k : kUnitParameters)
    {
        auto* pa_ = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (juce::String ("a_") + k));
        auto* pb_ = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (juce::String ("b_") + k));
        if (pa_ == nullptr || pb_ == nullptr) continue;
        const float va = pa_->getValue(), vb = pb_->getValue();
        pa_->beginChangeGesture(); pb_->beginChangeGesture();
        pa_->setValueNotifyingHost (vb);
        pb_->setValueNotifyingHost (va);
        pa_->endChangeGesture(); pb_->endChangeGesture();
    }
    setParameterPlain ("ratio", 0.f);               // after a swap B must not stay locked to A
    for (auto& t : taps) t.reset();
}

void DDD1020AudioProcessor::copyAToB()
{
    for (auto* k : kUnitParameters)
    {
        auto* pa_ = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (juce::String ("a_") + k));
        auto* pb_ = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (juce::String ("b_") + k));
        if (pa_ == nullptr || pb_ == nullptr) continue;
        pb_->beginChangeGesture();
        pb_->setValueNotifyingHost (pa_->getValue());
        pb_->endChangeGesture();
    }
    setParameterPlain ("ratio", 0.f);
    taps[1].reset();
}

void DDD1020AudioProcessor::tapTempo (int unit)
{
    if (unit == 1 && pRatio->load() > 0.5f)
        unit = 0;                                   // B follows A while a ratio button is active
    const float ms = taps[unit].tap (juce::Time::getMillisecondCounterHiRes());
    if (ms < 0.f)
        return;
    const juce::String prefix = unit == 0 ? "a" : "b";
    int range = 0; float dial = 0.f;
    delay::rangeFromMs (ms, (int) std::lround (apvts.getRawParameterValue (prefix + "_range")->load()), range, dial);
    setParameterPlain (prefix + "_range", (float) range);
    setParameterPlain (prefix + "_factor", dial);
    setParameterPlain (prefix + "_sync", 0.f);
}

juce::AudioProcessorEditor* DDD1020AudioProcessor::createEditor()
{
    return new DDD1020AudioProcessorEditor (*this);
}

void DDD1020AudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void DDD1020AudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

//==============================================================================
// Presets. DDD-1020 and MDD-1020 share this file format (the "SDD1200Preset" tag, *.sddpreset), so presets can be exchanged between them.
void DDD1020AudioProcessor::resetParametersToDefault()
{
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
        {
            r->beginChangeGesture();
            r->setValueNotifyingHost (r->getDefaultValue());
            r->endChangeGesture();
        }
}

void DDD1020AudioProcessor::applyFactoryPreset (int index)
{
    const auto& list = delay::factoryPresets();
    if (index < 0 || index >= (int) list.size())
        return;
    resetParametersToDefault();
    {
        int routing = 0;                              // a routing's usual output taps unless the preset names its own
        for (const auto& v : list[(size_t) index].values)
            if (v.id == "routing") routing = (int) std::lround (v.value);
        int l = 0, r = 0, c = 0; delay::defaultTaps (routing, l, r, c);
        setParameterPlain ("tapl", (float) l); setParameterPlain ("tapr", (float) r); setParameterPlain ("tapc", (float) c);
    }
    for (const auto& v : list[(size_t) index].values)
        setParameterPlain (juce::String::fromUTF8 (v.id.c_str()), v.value);
    apvts.state.setProperty ("presetName", juce::String::fromUTF8 (list[(size_t) index].name.c_str()), nullptr);
    for (auto& t : taps) t.reset();
}

// Windows: %APPDATA%\DDD1020\Presets, macOS: ~/Library/Application Support/DDD1020/Presets
juce::File DDD1020AudioProcessor::getUserPresetDir() const
{
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    base = base.getChildFile ("Application Support");     // JUCE gives ~/Library here
   #endif
    return base.getChildFile ("DDD1020").getChildFile ("Presets");
}

juce::Array<juce::File> DDD1020AudioProcessor::listUserPresets() const
{
    auto files = getUserPresetDir().findChildFiles (juce::File::findFiles, false, "*.sddpreset");
    files.sort();
    return files;
}

bool DDD1020AudioProcessor::saveUserPreset (const juce::String& rawName)
{
    const auto name = rawName.trim();
    if (name.isEmpty())
        return false;
    auto dir = getUserPresetDir();
    if (! dir.createDirectory())
        return false;

    juce::XmlElement root ("SDD1200Preset");
    root.setAttribute ("name", name);
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
        {
            auto* e = root.createNewChildElement ("P");
            e->setAttribute ("id", r->getParameterID());
            e->setAttribute ("value", (double) r->convertFrom0to1 (r->getValue()));
        }

    const bool ok = dir.getChildFile (juce::File::createLegalFileName (name) + ".sddpreset").replaceWithText (root.toString());
    if (ok)
        apvts.state.setProperty ("presetName", name, nullptr);
    return ok;
}

bool DDD1020AudioProcessor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("SDD1200Preset"))
        return false;
    resetParametersToDefault();
    for (auto* e : xml->getChildIterator())
        if (e->hasTagName ("P"))                    // IDs this plugin does not have are ignored
            setParameterPlain (e->getStringAttribute ("id"), (float) e->getDoubleAttribute ("value"));
    apvts.state.setProperty ("presetName", xml->getStringAttribute ("name", file.getFileNameWithoutExtension()), nullptr);
    for (auto& t : taps) t.reset();
    return true;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DDD1020AudioProcessor();
}

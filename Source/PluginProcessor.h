#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "DelayEngine.h"
#include "DialMapping.h"
#include "Presets.h"

class DDD1020AudioProcessor : public juce::AudioProcessor
{
public:
    DDD1020AudioProcessor();
    ~DDD1020AudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "DDD-1020 Dual Delay"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Tap tempo for unit 0 (A) or 1 (B). Message thread only. Sets that unit's free-running delay time
    // and switches its Sync off. If B is tied to A by a ratio button, a tap on B is applied to A.
    void tapTempo (int unit);

    // Delay time of unit 0 (A) / 1 (B) in ms as the engine uses it (range x factor, tempo-synced note, or A x ratio for B).
    float unitDelayMs (int unit, int* noteOut = nullptr) const;
    juce::String getDelayText (int unit) const;                // "128 ms", "1.02 s" or a note name such as "1/8."
    bool setDelayFromText (int unit, const juce::String& text); // typed "250", "0.25 s", "1/8." ... sets range, factor and sync
    double getBpm() const { return lastBpm.load(); }

    // Values for the UI (headroom meters, LFO LEDs, ducker LED). Written by the audio thread.
    struct MeterValues
    {
        std::atomic<float> inA { 0.f }, inB { 0.f }, lfoA { 0.f }, lfoB { 0.f }, duck { 0.f };
    };
    MeterValues meterValues;

    // Swap every setting of Delay A and Delay B (levels, times, feedback, filter, modulation, ...).
    void swapUnits();
    // Copy every setting of Delay A to Delay B.
    void copyAToB();

    // ---- presets ----
    static int getNumFactoryPresets() { return (int) delay::factoryPresets().size(); }
    static juce::String getFactoryPresetName (int index) { return juce::String::fromUTF8 (delay::factoryPresets()[(size_t) index].name.c_str()); }
    void applyFactoryPreset (int index);                       // resets everything except the Vintage / Modern choice, then applies
    juce::File getUserPresetDir() const;
    juce::Array<juce::File> listUserPresets() const;           // sorted by name
    bool saveUserPreset (const juce::String& name);            // overwrites a preset of the same name
    bool loadUserPreset (const juce::File& file);
    juce::String getPresetName() const { return apvts.state.getProperty ("presetName", "Init").toString(); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

private:
    struct UnitPtrs
    {
        std::atomic<float> *level, *range, *factor, *sync, *feedback, *filter,
                           *modInt, *modFreq, *direct, *effect;
    };
    UnitPtrs fetchUnit (const juce::String& prefix);
    void readUnit (const UnitPtrs& p, delay::UnitParams& u, bool vintage) const;

    UnitPtrs pa {}, pb {};
    std::atomic<float> *pRouting = nullptr, *pTapL = nullptr, *pTapR = nullptr, *pTapC = nullptr, *pModMode = nullptr, *pMode = nullptr,
                       *pRatio = nullptr, *pDuckAmt = nullptr, *pDuckThr = nullptr, *pDuckRel = nullptr;
    delay::Engine engine;
    int   appliedMode = -1, modeFade = 0;        // Vintage/Modern change: 0 idle, 1 fading out, 2 fading in
    float modeGain = 1.f, fadeOutStep = 0.01f, fadeInStep = 0.002f;
    std::atomic<double> lastBpm { 120.0 };
    delay::TapTempo taps[2];
    void setParameterPlain (const juce::String& id, float plainValue);
    void resetParametersToDefault (bool keepMode);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DDD1020AudioProcessor)
};

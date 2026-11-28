#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "Tuner.h"

class CobraProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    CobraProcessor();
    ~CobraProcessor() override { cancelPendingUpdate(); }

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return params.getParameter ("bypass"); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                    { return true; }
    const juce::String getName() const override        { return "DIAMOND KING CORBA: AUTO TUNE"; }
    bool acceptsMidi() const override                  { return false; }
    bool producesMidi() const override                 { return false; }
    double getTailLengthSeconds() const override       { return 6.0; }
    int getNumPrograms() override                      { return 1; }
    int getCurrentProgram() override                   { return 0; }
    void setCurrentProgram (int) override              {}
    const juce::String getProgramName (int) override   { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::StringArray presetNames();
    void applyPreset (int index);                 // message thread; leaves key and scale alone
    bool matchesPreset (int index) const;

    juce::AudioProcessorValueTreeState params;
    std::atomic<float> level { 0.0f }, detectedMidi { -1.0f }, targetMidi { -1.0f };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout();
    void handleAsyncUpdate() override { setLatencySamples (pendingLatency.load()); }
    float value (const char* id) const { return params.getRawParameterValue (id)->load(); }

    std::array<cobra::Tuner, 3> tuners;           // one per voice range, so switching never allocates
    int range = 1;
    std::atomic<int> pendingLatency { 0 };
    double rate = 44100.0;

    std::vector<float> mono, tuned;
    juce::AudioBuffer<float> dryRing, echoRing, wetBuffer;
    int dryWrite = 0, echoWrite = 0;
    float shelfState = 0.0f, envelope = 0.0f, echoTone[2] {};
    juce::Reverb reverb;
    juce::SmoothedValue<float> mix, gain, air, punch, echo, active, echoDelay;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CobraProcessor)
};

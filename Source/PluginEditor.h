#pragma once
#include "PluginProcessor.h"

class CobraLook : public juce::LookAndFeel_V4
{
public:
    CobraLook();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
};

// Laid out on a fixed 900 x 600 canvas, then scaled to the window
class CobraPanel : public juce::Component, private juce::Timer
{
public:
    explicit CobraPanel (CobraProcessor&);
    ~CobraPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void advanceAnimation (float seconds, float inputLevel, float detected, float target);

private:
    void timerCallback() override;
    void drawPitch (juce::Graphics&, juce::Rectangle<float>);
    void drawCupAndSnake (juce::Graphics&);

    struct Knob
    {
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        juce::String name;
    };

    CobraProcessor& processor;
    CobraLook look;
    std::array<Knob, 11> knobs;
    std::array<juce::TextButton, 5> presets;
    std::array<juce::ComboBox, 3> boxes;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>, 3> boxAttachments;
    juce::TextButton bypass { "BYPASS" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;

    std::array<std::pair<float, float>, 200> history;
    float time = 0.0f, meter = 0.0f, average = 0.0f, bounce = 0.0f, energy = 0.0f;
    float detected = -1.0f, target = -1.0f;
};

class CobraEditor : public juce::AudioProcessorEditor
{
public:
    explicit CobraEditor (CobraProcessor&);
    void resized() override;

private:
    CobraPanel panel;
};

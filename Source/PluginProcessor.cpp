#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
const char* const presetIds[] = { "retune", "humanize", "amount", "transpose", "formant", "punch", "air", "echo", "reverb", "mix" };
const float presetValues[][10] = {
    //  retune human amount trans form  punch air echo reverb mix
    {     0,     0,   100,    0,    0,    45,  40,  18,   20,  100 },   // Melodic Hard
    {    18,    25,   100,    0,    0,    35,  35,  20,   28,  100 },   // Smooth Melody
    {    90,    60,    80,    0,    0,    20,  20,   0,   10,  100 },   // Natural Fix
    {     0,     0,   100,    0,   -4,    55,  25,  12,   18,  100 },   // Deep Cobra
    {     5,    10,   100,    0,    1,    40,  50,  42,   55,  100 },   // Space Lean
};
const double rangeLowest[] = { 70.0, 90.0, 130.0 };
}

juce::StringArray CobraProcessor::presetNames()
{
    return { "Melodic Hard", "Smooth Melody", "Natural Fix", "Deep Cobra", "Space Lean" };
}

CobraProcessor::CobraProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      params (*this, nullptr, "COBRA_TUNE", makeLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout CobraProcessor::makeLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto choice = [&] (const char* id, const char* name, juce::StringArray items, int initial)
    {
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, initial));
    };
    auto knob = [&] (const char* id, const char* name, float low, float high, float step, float initial, const char* unit)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (low, high, step), initial,
            juce::AudioParameterFloatAttributes().withLabel (unit)
                .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 10.0f) / 10.0f); })));
    };
    juce::StringArray scales;
    for (int i = 0; i < cobra::numScales; ++i) scales.add (cobra::scaleNames()[i]);
    choice ("key", "Key", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0);
    choice ("scale", "Scale", scales, 1);
    choice ("range", "Voice Range", { "Low Voice", "Normal Voice", "High / Low Latency" }, 1);
    knob ("retune", "Retune Speed", 0, 200, 1, 0, " ms");
    knob ("humanize", "Humanize", 0, 100, 1, 0, " %");
    knob ("amount", "Amount", 0, 100, 1, 100, " %");
    knob ("transpose", "Transpose", -12, 12, 1, 0, " st");
    knob ("formant", "Formant", -12, 12, 0.1f, 0, " st");
    knob ("punch", "Punch", 0, 100, 1, 45, " %");
    knob ("air", "Air", 0, 100, 1, 40, " %");
    knob ("echo", "Echo", 0, 100, 1, 18, " %");
    knob ("reverb", "Reverb", 0, 100, 1, 20, " %");
    knob ("mix", "Mix", 0, 100, 1, 100, " %");
    knob ("output", "Output", -24, 12, 0.1f, 0, " dB");
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bypass", 1 }, "Bypass", false));
    return layout;
}

void CobraProcessor::applyPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) std::size (presetValues))) return;
    for (int i = 0; i < (int) std::size (presetIds); ++i)
        if (auto* p = params.getParameter (presetIds[i]))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (presetValues[index][i]));
            p->endChangeGesture();
        }
}

bool CobraProcessor::matchesPreset (int index) const
{
    for (int i = 0; i < (int) std::size (presetIds); ++i)
        if (std::abs (value (presetIds[i]) - presetValues[index][i]) > 0.05f) return false;
    return true;
}

void CobraProcessor::prepareToPlay (double sampleRate, int maximumBlock)
{
    rate = sampleRate;
    for (size_t i = 0; i < tuners.size(); ++i) tuners[i].prepare (rate, rangeLowest[i]);
    range = (int) value ("range");

    const int size = juce::jmax (64, maximumBlock);
    mono.assign ((size_t) size, 0.0f);
    tuned.assign ((size_t) size, 0.0f);
    wetBuffer.setSize (2, size);
    dryRing.setSize (2, tuners[0].latencySamples() + 1);
    echoRing.setSize (2, (int) (rate * 2.0) + 1);
    reverb.setSampleRate (rate);

    for (auto* s : { &mix, &gain, &air, &punch, &echo, &active }) s->reset (rate, 0.03);
    echoDelay.reset (rate, 0.25);
    mix.setCurrentAndTargetValue (value ("mix") / 100.0f);
    gain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (value ("output")));
    air.setCurrentAndTargetValue (value ("air") / 100.0f);
    punch.setCurrentAndTargetValue (value ("punch") / 100.0f);
    echo.setCurrentAndTargetValue (value ("echo") / 100.0f);
    active.setCurrentAndTargetValue (value ("bypass") > 0.5f ? 0.0f : 1.0f);
    echoDelay.setCurrentAndTargetValue ((float) (rate * 0.375));

    pendingLatency = tuners[(size_t) range].latencySamples();
    setLatencySamples (pendingLatency.load());
    reset();
}

void CobraProcessor::reset()
{
    for (auto& t : tuners) t.reset();
    dryRing.clear();
    echoRing.clear();
    reverb.reset();
    dryWrite = echoWrite = 0;
    shelfState = envelope = echoTone[0] = echoTone[1] = 0.0f;
}

bool CobraProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const auto m = juce::AudioChannelSet::mono(), s = juce::AudioChannelSet::stereo();
    return (in == m && (out == m || out == s)) || (in == s && out == s);
}

void CobraProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int inputs = getTotalNumInputChannels(), outputs = juce::jmin (2, getTotalNumOutputChannels());
    const int total = buffer.getNumSamples();
    if (inputs == 0 || outputs == 0 || mono.empty()) { buffer.clear(); return; }

    const int wantedRange = juce::jlimit (0, 2, (int) value ("range"));
    if (wantedRange != range)
    {
        range = wantedRange;
        tuners[(size_t) range].reset();
        dryRing.clear();
        dryWrite = 0;
        pendingLatency = tuners[(size_t) range].latencySamples();
        triggerAsyncUpdate();
    }
    auto& tuner = tuners[(size_t) range];
    const int latency = tuner.latencySamples(), drySize = dryRing.getNumSamples();

    cobra::Settings s;
    s.key = (int) value ("key");
    s.scale = (int) value ("scale");
    s.retuneMs = value ("retune");
    s.humanize = value ("humanize") / 100.0f;
    s.amount = value ("amount") / 100.0f;
    s.transpose = value ("transpose");
    s.formant = value ("formant");

    mix.setTargetValue (value ("mix") / 100.0f);
    gain.setTargetValue (juce::Decibels::decibelsToGain (value ("output")));
    air.setTargetValue (value ("air") / 100.0f);
    punch.setTargetValue (value ("punch") / 100.0f);
    echo.setTargetValue (value ("echo") / 100.0f);
    active.setTargetValue (value ("bypass") > 0.5f ? 0.0f : 1.0f);

    double bpm = 120.0;                           // echo follows the project tempo (dotted eighth)
    if (auto* head = getPlayHead())
        if (auto position = head->getPosition())
            if (auto v = position->getBpm())
                if (*v > 20.0) bpm = *v;
    echoDelay.setTargetValue ((float) juce::jmin (rate * 1.9, rate * 60.0 / bpm * 0.75));

    const float reverbAmount = value ("reverb") / 100.0f;
    juce::Reverb::Parameters room;
    room.roomSize = 0.45f + 0.4f * reverbAmount;
    room.damping = 0.45f;
    room.wetLevel = 0.28f * reverbAmount;
    room.dryLevel = 0.5f;                         // juce::Reverb doubles this, giving unity
    room.width = 1.0f;
    reverb.setParameters (room);

    level = buffer.getMagnitude (0, 0, total);
    const float shelf = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 5000.0f / (float) rate);
    const float attack = 1.0f - std::exp (-1.0f / (0.004f * (float) rate)), release = 1.0f - std::exp (-1.0f / (0.12f * (float) rate));

    for (int start = 0; start < total; start += (int) mono.size())
    {
        const int count = juce::jmin ((int) mono.size(), total - start);
        for (int i = 0; i < count; ++i)
        {
            float sum = 0.0f;
            for (int c = 0; c < inputs; ++c) sum += buffer.getSample (c, start + i);
            mono[(size_t) i] = sum / (float) inputs;
        }
        tuner.process (mono.data(), tuned.data(), count, s);

        // air, punch (compression) and tempo echo
        const int echoSize = echoRing.getNumSamples();
        for (int i = 0; i < count; ++i)
        {
            float v = tuned[(size_t) i];
            shelfState += shelf * (v - shelfState);
            v += (v - shelfState) * air.getNextValue() * 1.5f;

            const float p = punch.getNextValue();
            const float size = std::abs (v);
            envelope += (size > envelope ? attack : release) * (size - envelope);
            const float threshold = 0.16f;
            float reduction = 1.0f;
            if (envelope > threshold) reduction = std::pow (envelope / threshold, -0.65f * p);
            v *= reduction * (1.0f + 0.6f * p);

            const float send = echo.getNextValue(), delay = echoDelay.getNextValue();
            float read = (float) echoWrite - delay;
            if (read < 0) read += (float) echoSize;
            const int a = (int) read % echoSize, b = (a + 1) % echoSize;
            const float f = read - std::floor (read);
            for (int c = 0; c < 2; ++c)
            {
                // ping-pong: each side feeds the other, getting darker every repeat
                const int other = 1 - c;
                const float tap = echoRing.getSample (other, a) * (1.0f - f) + echoRing.getSample (other, b) * f;
                echoTone[c] += 0.45f * (tap - echoTone[c]);
                echoRing.setSample (c, echoWrite, (c == 0 ? v : 0.0f) + echoTone[c] * 0.38f);
                wetBuffer.setSample (c, i, v + echoTone[c] * send * 0.9f);
            }
            echoWrite = (echoWrite + 1) % echoSize;
        }
        reverb.processStereo (wetBuffer.getWritePointer (0), wetBuffer.getWritePointer (1), count);

        // blend with the dry voice, delayed by the same amount so the two line up
        for (int i = 0; i < count; ++i)
        {
            float dry[2];
            const int read = (dryWrite - latency + drySize) % drySize;
            for (int c = 0; c < 2; ++c)
            {
                dryRing.setSample (c, dryWrite, buffer.getSample (juce::jmin (c, inputs - 1), start + i));
                dry[c] = dryRing.getSample (c, read);
            }
            dryWrite = (dryWrite + 1) % drySize;

            const float m = mix.getNextValue(), g = gain.getNextValue(), on = active.getNextValue();
            for (int c = 0; c < outputs; ++c)
            {
                const float wet = outputs == 1 ? 0.5f * (wetBuffer.getSample (0, i) + wetBuffer.getSample (1, i))
                                               : wetBuffer.getSample (c, i);
                float v = (dry[c] + (wet - dry[c]) * m) * g;
                // soft ceiling: untouched below 0.9, never above 1
                if (std::abs (v) > 0.9f) v = std::copysign (0.9f + 0.1f * std::tanh ((std::abs (v) - 0.9f) * 10.0f), v);
                buffer.setSample (c, start + i, dry[c] + (v - dry[c]) * on);
            }
        }
    }
    detectedMidi = tuner.detectedMidi();
    targetMidi = tuner.targetMidi();
}

void CobraProcessor::getStateInformation (juce::MemoryBlock& data)
{
    if (auto xml = params.copyState().createXml()) copyXmlToBinary (*xml, data);
}

void CobraProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (params.state.getType()))
            params.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* CobraProcessor::createEditor() { return new CobraEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CobraProcessor(); }

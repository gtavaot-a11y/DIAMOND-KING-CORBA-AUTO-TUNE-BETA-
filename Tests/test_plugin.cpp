// Runs the real processor like a host would and saves pictures of the UI.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cstdio>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    int failures = 0;
    auto check = [&failures] (bool ok, const char* what) { std::printf ("%s %s\n", ok ? "ok  " : "FAIL", what); failures += ! ok; };
    auto set = [] (CobraProcessor& p, const char* id, float v)
    {
        auto* q = p.params.getParameter (id);
        q->setValueNotifyingHost (q->convertTo0to1 (v));
    };
    juce::Random random (7);

    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int channels : { 1, 2 })
        {
            CobraProcessor p;
            p.setPlayConfigDetails (channels, 2, sr, 256);
            p.prepareToPlay (sr, 256);
            juce::MidiBuffer midi;
            bool fine = true;
            float peak = 0.0f;
            for (int n = 0; n < 600; ++n)
            {
                const int size = 1 + random.nextInt (1024);     // hosts vary block sizes, some exceed the stated maximum
                juce::AudioBuffer<float> b (2, size);
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < size; ++i) b.setSample (c, i, (random.nextFloat() - 0.5f) * (n % 100 < 50 ? 3.0f : 0.1f));
                if (n % 97 == 0) { set (p, "range", (float) random.nextInt (3)); set (p, "echo", (float) random.nextInt (101)); set (p, "reverb", 100); }
                p.processBlock (b, midi);
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < size; ++i) fine = fine && std::isfinite (b.getSample (c, i));
                peak = juce::jmax (peak, b.getMagnitude (0, size));
            }
            check (fine && peak <= 1.0001f, (juce::String ("stress ") + juce::String (sr) + " Hz, in " + juce::String (channels)).toRawUTF8());
        }

    // bypass gives back the input, delayed by exactly the reported latency
    {
        CobraProcessor p;
        set (p, "bypass", 1);
        p.setPlayConfigDetails (2, 2, 48000, 512);
        p.prepareToPlay (48000, 512);
        const int latency = p.getLatencySamples();
        std::vector<float> in, out;
        juce::MidiBuffer midi;
        for (int n = 0; n < 40; ++n)
        {
            juce::AudioBuffer<float> b (2, 512);
            for (int i = 0; i < 512; ++i) { const float v = random.nextFloat() - 0.5f; b.setSample (0, i, v); b.setSample (1, i, v); in.push_back (v); }
            p.processBlock (b, midi);
            for (int i = 0; i < 512; ++i) out.push_back (b.getSample (0, i));
        }
        bool same = latency > 0;
        for (size_t i = 0; i + (size_t) latency < out.size(); ++i) same = same && std::abs (out[i + (size_t) latency] - in[i]) < 1.0e-6f;
        check (same, "bypass and latency");
    }

    CobraProcessor p;
    p.setPlayConfigDetails (2, 2, 48000, 512);
    p.prepareToPlay (48000, 512);
    for (int i = 0; i < 5; ++i) { p.applyPreset (i); check (p.matchesPreset (i), "preset applies"); }
    p.applyPreset (0);
    set (p, "key", 9);
    juce::MemoryBlock state;
    p.getStateInformation (state);
    CobraProcessor restored;
    restored.setStateInformation (state.getData(), (int) state.getSize());
    check (restored.params.getRawParameterValue ("key")->load() == 9.0f && restored.matchesPreset (0), "state restore");
    p.reset();

    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    auto* panel = dynamic_cast<CobraPanel*> (editor->getChildComponent (0));
    check (panel != nullptr, "editor opens");

    // sing a wobbly melody through the plugin and animate the UI with the real results
    juce::MidiBuffer midi;
    double phase = 0.0;
    long long n = 0;
    const float melody[] = { 57.3f, 60.4f, 64.3f, 62.2f, 59.8f };
    for (int frame = 0; frame < 330 && panel != nullptr; ++frame)
    {
        juce::AudioBuffer<float> b (2, 1600);
        for (int i = 0; i < 1600; ++i, ++n)
        {
            const double t = (double) n / 48000.0;
            const int note = (int) (t / 1.3) % 5;
            const double midiNote = melody[note] + 0.35 * std::sin (6.283185307 * 5.0 * t);
            phase += 6.283185307 * 440.0 * std::pow (2.0, (midiNote - 69.0) / 12.0) / 48000.0;
            double v = 0;
            for (int h = 1; h <= 8; ++h) v += std::sin (h * phase) / h;
            const float out = (float) (0.2 * v * (0.35 + 0.65 * std::exp (-std::fmod (t, 0.65) * 3.0)));
            b.setSample (0, i, out); b.setSample (1, i, out);
        }
        const float loud = b.getMagnitude (0, 1600);
        p.processBlock (b, midi);
        panel->advanceAnimation (1.0f / 30.0f, loud, p.detectedMidi.load(), p.targetMidi.load());

        auto save = [] (const juce::Image& image, const juce::File& file)
        {
            file.deleteFile();
            juce::FileOutputStream stream (file);
            juce::PNGImageFormat().writeImageToStream (image, stream);
        };
        if (argc > 2 && frame >= 240)
            save (editor->createComponentSnapshot ({ 646, 346, 254, 254 }, true, 1.5f),
                  juce::File (argv[2]).getChildFile (juce::String (frame).paddedLeft ('0', 3) + ".png"));
        if (argc > 1 && frame == 241)
        {
            for (int i = 0; i < 5; ++i)
                for (auto* child : panel->getChildren())
                    if (auto* button = dynamic_cast<juce::TextButton*> (child))
                        if (button->getButtonText() == CobraProcessor::presetNames()[i])
                            button->setToggleState (p.matchesPreset (i), juce::dontSendNotification);
            save (editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f), juce::File (argv[1]));
        }
    }
    editor.reset();
    std::printf (failures == 0 ? "ALL PASSED\n" : "%d FAILURES\n", failures);
    return failures == 0 ? 0 : 1;
}

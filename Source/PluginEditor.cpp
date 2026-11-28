#include "PluginEditor.h"

namespace
{
const juce::Colour night (0xff0c0616), plum (0xff271046), card (0xcc12091f), emerald (0xff35e6a0),
                   purple (0xff9b4dff), lilac (0xffcfa8ff), mist (0xffa598bd), white (0xfff6f1ff), leaf (0xff0f7a52);
const float pi = juce::MathConstants<float>::pi;
const char* const noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

juce::Font font (float height, bool bold = false)
{
    return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
}

void text (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, float size, juce::Colour colour,
           bool bold = false, juce::Justification just = juce::Justification::centredLeft)
{
    g.setColour (colour);
    g.setFont (font (size, bold));
    g.drawText (s, r, just, false);
}

void panelBox (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (card);
    g.fillRoundedRectangle (r, 14.0f);
    g.setGradientFill ({ purple.withAlpha (0.85f), r.getX(), r.getY(), emerald.withAlpha (0.6f), r.getRight(), r.getBottom(), false });
    g.drawRoundedRectangle (r, 14.0f, 1.4f);
}

juce::Path diamond (float cx, float cy, float w, float h)
{
    juce::Path p;
    p.addQuadrilateral (cx, cy - h / 2, cx + w / 2, cy, cx, cy + h / 2, cx - w / 2, cy);
    return p;
}

juce::String noteName (float midi)
{
    if (midi < 0) return "--";
    const int n = juce::roundToInt (midi);
    return juce::String (noteNames[((n % 12) + 12) % 12]) + juce::String (n / 12 - 1);
}
}

CobraLook::CobraLook()
{
    setColour (juce::Slider::textBoxTextColourId, white);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::backgroundColourId, plum);
    setColour (juce::ComboBox::outlineColourId, emerald.withAlpha (0.6f));
    setColour (juce::ComboBox::textColourId, white);
    setColour (juce::ComboBox::arrowColourId, emerald);
    setColour (juce::PopupMenu::backgroundColourId, plum);
    setColour (juce::PopupMenu::textColourId, white);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, purple);
    setColour (juce::TextButton::textColourOffId, white);
    setColour (juce::TextButton::textColourOnId, white);
}

void CobraLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float position,
                                  float startAngle, float endAngle, juce::Slider&)
{
    const auto area = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (3.0f);
    const float radius = juce::jmin (area.getWidth(), area.getHeight()) / 2.0f;
    const auto c = area.getCentre();
    const float angle = startAngle + position * (endAngle - startAngle);

    juce::Path track, value;
    track.addCentredArc (c.x, c.y, radius - 2, radius - 2, 0, startAngle, endAngle, true);
    value.addCentredArc (c.x, c.y, radius - 2, radius - 2, 0, startAngle, angle, true);
    const juce::PathStrokeType stroke (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour (white.withAlpha (0.10f));
    g.strokePath (track, stroke);
    g.setGradientFill ({ purple, c.x - radius, c.y, emerald, c.x + radius, c.y, false });
    g.strokePath (value, stroke);

    const float body = radius - 8;
    g.setGradientFill ({ juce::Colour (0xff4a2378), c.x, c.y - body, juce::Colour (0xff170a2a), c.x, c.y + body, false });
    g.fillEllipse (c.x - body, c.y - body, body * 2, body * 2);
    g.setColour (lilac.withAlpha (0.35f));
    g.drawEllipse (c.x - body, c.y - body, body * 2, body * 2, 1.0f);
    g.setColour (emerald);
    g.drawLine ({ c.getPointOnCircumference (body * 0.35f, angle), c.getPointOnCircumference (body - 2, angle) }, 3.0f);
}

void CobraLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    if (b.getToggleState() || down)
        g.setGradientFill ({ purple, 0, 0, juce::Colour (0xff53209f), 0, r.getBottom(), false });
    else
        g.setColour (over ? plum.brighter (0.2f) : plum);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (b.getToggleState() ? emerald : lilac.withAlpha (0.45f));
    g.drawRoundedRectangle (r, 8.0f, 1.2f);
}

CobraPanel::CobraPanel (CobraProcessor& p) : processor (p)
{
    setLookAndFeel (&look);
    history.fill ({ -1.0f, -1.0f });

    const char* const ids[] = { "retune", "humanize", "amount", "transpose", "formant", "punch", "air", "echo", "reverb", "mix", "output" };
    const char* const names[] = { "RETUNE", "HUMANIZE", "AMOUNT", "TRANSPOSE", "FORMANT", "PUNCH", "AIR", "ECHO", "REVERB", "MIX", "OUTPUT" };
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        auto& k = knobs[i];
        k.name = names[i];
        addAndMakeVisible (k.slider);
        k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 16);
        k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.params, ids[i], k.slider);
        if (auto* parameter = processor.params.getParameter (ids[i]))
        {
            k.slider.setTextValueSuffix (parameter->getLabel());
            k.slider.setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
        }
        k.slider.updateText();
    }

    const auto presetList = CobraProcessor::presetNames();
    for (size_t i = 0; i < presets.size(); ++i)
    {
        presets[i].setButtonText (presetList[(int) i]);
        presets[i].onClick = [this, i] { processor.applyPreset ((int) i); };
        addAndMakeVisible (presets[i]);
    }

    const char* const boxIds[] = { "key", "scale", "range" };
    for (size_t i = 0; i < boxes.size(); ++i)
    {
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (processor.params.getParameter (boxIds[i])))
            boxes[i].addItemList (choice->choices, 1);
        addAndMakeVisible (boxes[i]);
        boxAttachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.params, boxIds[i], boxes[i]);
    }

    bypass.setClickingTogglesState (true);
    addAndMakeVisible (bypass);
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.params, "bypass", bypass);
    startTimerHz (30);
}

CobraPanel::~CobraPanel() { setLookAndFeel (nullptr); }

void CobraPanel::resized()
{
    boxes[0].setBounds (414, 44, 74, 30);
    boxes[1].setBounds (496, 44, 150, 30);
    boxes[2].setBounds (654, 44, 134, 30);
    bypass.setBounds (796, 44, 80, 30);
    for (int i = 0; i < 5; ++i) presets[(size_t) i].setBounds (24 + i * 123, 314, 115, 30);
    for (int i = 0; i < 11; ++i)
    {
        const bool second = i >= 5;
        const int column = second ? i - 5 : i, width = second ? 100 : 120;
        knobs[(size_t) i].slider.setBounds (27 + column * width, second ? 484 : 376, width, 86);
    }
}

void CobraPanel::timerCallback()
{
    advanceAnimation (1.0f / 30.0f, processor.level.exchange (0.0f), processor.detectedMidi.load(), processor.targetMidi.load());
    for (size_t i = 0; i < presets.size(); ++i)
        presets[i].setToggleState (processor.matchesPreset ((int) i), juce::dontSendNotification);
    repaint();
}

void CobraPanel::advanceAnimation (float seconds, float inputLevel, float newDetected, float newTarget)
{
    time += seconds;
    // when the host stops calling the plugin the last pitch would otherwise stay on screen
    detected = inputLevel > 0.002f ? newDetected : -1.0f;
    target = detected >= 0 ? newTarget : -1.0f;
    meter = juce::jmax (inputLevel, meter * 0.86f);
    const float hit = juce::jlimit (0.0f, 1.0f, (inputLevel - average * 1.15f) * 4.0f);
    average += (inputLevel - average) * 0.12f;
    bounce = juce::jmax (hit, bounce * 0.78f);
    energy += (juce::jmin (1.0f, meter * 2.5f) - energy) * 0.2f;
    std::rotate (history.begin(), history.begin() + 1, history.end());
    history.back() = { detected, target };
}

void CobraPanel::paint (juce::Graphics& g)
{
    g.setGradientFill ({ plum, 0, 0, night, 420, 600, false });
    g.fillAll();
    auto glow = [&g] (float x, float y, float radius, juce::Colour colour)
    {
        g.setGradientFill ({ colour, x, y, colour.withAlpha (0.0f), x + radius, y, true });
        g.fillEllipse (x - radius, y - radius, radius * 2, radius * 2);
    };
    glow (780, 470, 270, emerald.withAlpha (0.25f));
    glow (60, 10, 300, purple.withAlpha (0.30f));

    // logo
    const auto gem = diamond (51, 46, 44, 54);
    g.setGradientFill ({ lilac, 30, 20, purple.darker (0.5f), 72, 72, false });
    g.fillPath (gem);
    g.setColour (emerald);
    g.strokePath (gem, juce::PathStrokeType (2.0f));
    g.drawLine (29, 46, 73, 46, 1.0f);
    g.drawLine (51, 19, 42, 46, 1.0f);
    g.drawLine (51, 19, 60, 46, 1.0f);
    text (g, "DIAMOND KING CORBA:", { 86, 18, 320, 20 }, 17.0f, emerald, true);
    g.setGradientFill ({ white, 86, 0, lilac, 320, 0, false });
    g.setFont (font (37.0f, true));
    g.drawText ("AUTO TUNE", juce::Rectangle<float> (85, 38, 320, 42), juce::Justification::centredLeft, false);
    text (g, "KEY", { 416, 24, 70, 16 }, 12.0f, mist, true);
    text (g, "SCALE", { 498, 24, 100, 16 }, 12.0f, mist, true);
    text (g, "VOICE", { 656, 24, 100, 16 }, 12.0f, mist, true);

    drawPitch (g, { 24, 94, 852, 208 });
    panelBox (g, { 24, 356, 612, 228 });
    for (auto& k : knobs)
    {
        const auto b = k.slider.getBounds().toFloat();
        text (g, k.name, { b.getX(), b.getY() - 13, b.getWidth(), 16 }, 12.0f, lilac, true, juce::Justification::centred);
    }
    drawCupAndSnake (g);
}

void CobraPanel::drawPitch (juce::Graphics& g, juce::Rectangle<float> r)
{
    panelBox (g, r);
    auto left = r.reduced (20, 14).removeFromLeft (200);
    text (g, "TUNED NOTE", left.removeFromTop (18), 13.0f, mist, true);
    text (g, noteName (target), left.removeFromTop (92), 76.0f, target >= 0 ? white : mist, true);
    text (g, "You sing: " + noteName (detected), left.removeFromTop (22), 15.0f, lilac);

    // how far the voice is from the note it is being pulled to
    const auto meterArea = left.removeFromBottom (22).reduced (0, 8);
    g.setColour (white.withAlpha (0.10f));
    g.fillRoundedRectangle (meterArea, 3.0f);
    g.setColour (mist);
    g.fillRect (meterArea.getCentreX() - 1, meterArea.getY() - 4, 2.0f, meterArea.getHeight() + 8);
    if (detected >= 0)
    {
        const float off = juce::jlimit (-1.0f, 1.0f, detected + (float) processor.params.getRawParameterValue ("transpose")->load() - target);
        const float x = meterArea.getCentreX() + off * meterArea.getWidth() * 0.5f;
        g.setColour (std::abs (off) < 0.1f ? emerald : purple);
        g.fillEllipse (x - 6, meterArea.getCentreY() - 6, 12, 12);
    }

    // scrolling pitch trail
    const auto graph = juce::Rectangle<float> (250, r.getY() + 14, r.getRight() - 266, r.getHeight() - 28);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (graph, 8.0f);
    float centre = 60.0f;
    for (auto it = history.rbegin(); it != history.rend(); ++it)
        if (it->second >= 0) { centre = it->second; break; }
    const float span = 12.0f, perNote = graph.getHeight() / span;
    const int key = (int) processor.params.getRawParameterValue ("key")->load();
    const int scale = (int) processor.params.getRawParameterValue ("scale")->load();
    juce::Graphics::ScopedSaveState saved (g);
    g.reduceClipRegion (graph.toNearestInt());
    auto toY = [&] (float midi) { return graph.getCentreY() - (midi - centre) * perNote; };
    for (int n = (int) centre - 7; n <= (int) centre + 7; ++n)
        if (cobra::noteAllowed (n, key, scale))
        {
            const bool root = (((n - key) % 12) + 12) % 12 == 0;
            g.setColour ((root ? emerald : lilac).withAlpha (root ? 0.30f : 0.14f));
            g.fillRect (graph.getX() + 34, toY ((float) n), graph.getWidth() - 34, 1.0f);
            text (g, noteName ((float) n), { graph.getX() + 6, toY ((float) n) - 7, 32, 14 }, 11.0f, mist);
        }
    auto trail = [&] (bool tunedLine, juce::Colour colour, float thickness)
    {
        juce::Path p;
        bool drawing = false;
        float last = 0;
        for (size_t i = 0; i < history.size(); ++i)
        {
            const float v = tunedLine ? history[i].second : history[i].first;
            const float x = graph.getX() + 38 + (graph.getWidth() - 46) * (float) i / (float) (history.size() - 1);
            if (v < 0) { drawing = false; continue; }
            if (! drawing) p.startNewSubPath (x, toY (v));
            else { if (tunedLine && std::abs (v - last) > 0.01f) p.lineTo (x, toY (last)); p.lineTo (x, toY (v)); }
            drawing = true;
            last = v;
        }
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    trail (false, purple.withAlpha (0.9f), 2.0f);
    trail (true, emerald.withAlpha (0.25f), 8.0f);
    trail (true, emerald, 2.8f);
    if (detected < 0)
        text (g, "Sing or play a vocal", graph, 15.0f, mist.withAlpha (0.8f), false, juce::Justification::centred);
}

// A cobra coiled around a double cup of lean. It sways when idle and strikes up with the voice.
void CobraPanel::drawCupAndSnake (juce::Graphics& g)
{
    const float cx = 778.0f, top = 442.0f, bottom = 578.0f;
    const juce::Colour foam (0xfff4f1ea), shade (0xffc4bcd6), drink (0xff7b2cd6);
    auto cycle = [this] (float perSecond, float offset) { return std::fmod (time * perSecond + offset, 1.0f); };

    const float halo = 96.0f + energy * 16.0f;
    g.setGradientFill ({ purple.withAlpha (0.28f + 0.3f * energy), cx, top + 30, purple.withAlpha (0.0f), cx + halo, top + 30, true });
    g.fillEllipse (cx - halo, top + 30 - halo, halo * 2, halo * 2);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillEllipse (cx - 74, bottom - 9, 148, 20);

    // the coil: 2.5 turns climbing from the tail (right) to the neck (left)
    constexpr int count = 360;
    struct Bit { juce::Point<float> p; float radius; bool front; };
    std::array<Bit, count> coil;
    for (int i = 0; i < count; ++i)
    {
        const float u = (float) i / (count - 1);
        const float a = pi * 0.5f + u * pi * 5.0f;
        const float reach = 43.0f + 12.0f * u + std::sin (u * 17.0f - time * 3.0f) * 1.3f + bounce * 1.5f;
        coil[(size_t) i] = { { cx + reach * std::sin (a), bottom - 12.0f - u * 96.0f + 12.0f * std::cos (a) },
                             2.5f + 6.8f * juce::jmin (1.0f, u * 2.4f), std::cos (a) >= -0.05f };
    }
    auto scales = [&] (juce::Point<float> p, float radius, int i, float dim)
    {
        if ((i + (int) (time * 14.0f)) % 14 != 0 || radius < 5) return;
        g.setColour (lilac.interpolatedWith (purple, 0.4f).withMultipliedBrightness (dim));
        g.fillPath (diamond (p.x, p.y, radius * 0.95f, radius * 1.15f));
    };
    auto drawCoil = [&] (bool front)
    {
        const float dim = front ? 1.0f : 0.55f;
        for (int pass = 0; pass < 3; ++pass)
            for (int i = 0; i < count; ++i)
            {
                const auto& b = coil[(size_t) i];
                if (b.front != front) continue;
                if (pass == 2) { scales (b.p, b.radius, i, dim); continue; }
                const float rad = pass == 0 ? b.radius + 1.6f : b.radius;
                g.setColour (pass == 0 ? juce::Colour (0xff04251a) : leaf.interpolatedWith (emerald, 0.35f).withMultipliedBrightness (dim));
                g.fillEllipse (b.p.x - rad, b.p.y - rad, rad * 2, rad * 2);
            }
    };

    drawCoil (false);

    // double foam cup
    auto body = [&] (float yTop, float yBottom, float halfTop, float halfBottom)
    {
        juce::Path p;
        p.startNewSubPath (cx - halfTop, yTop);
        p.lineTo (cx + halfTop, yTop);
        p.lineTo (cx + halfBottom, yBottom - 5);
        p.quadraticTo (cx, yBottom + 6, cx - halfBottom, yBottom - 5);
        p.closeSubPath();
        g.setGradientFill ({ foam, cx - halfTop * 0.4f, 0, shade, cx + halfTop, 0, false });
        g.fillPath (p);
    };
    body (top + 14, bottom, 48, 33);
    body (top, bottom - 28, 47, 39);
    g.setColour (foam);
    g.fillEllipse (cx - 50, top - 11, 100, 22);
    const juce::Rectangle<float> surface (cx - 44, top - 7, 88, 14);
    g.setGradientFill ({ juce::Colour (0xffb66bff), cx - 30, surface.getY(), drink.darker (0.35f), cx + 34, surface.getBottom(), false });
    g.fillEllipse (surface);
    for (int i = 0; i < 3; ++i)
    {
        const float x = cx - 27.0f + 19.0f * (float) i + std::sin (time * 1.6f + (float) i * 2.0f) * 2.5f;
        const float y = top - 8.0f + std::sin (time * 3.1f + (float) i * 2.1f) * 1.8f - bounce * 5.0f;
        juce::Path cube;
        cube.addRoundedRectangle (x, y, 14.0f, 10.0f, 2.5f);
        cube.applyTransform (juce::AffineTransform::rotation (-0.35f + 0.3f * (float) i + std::sin (time + (float) i) * 0.2f, x + 7, y + 5));
        g.setColour (lilac.withAlpha (0.65f));
        g.fillPath (cube);
        g.setColour (white.withAlpha (0.75f));
        g.strokePath (cube, juce::PathStrokeType (1.0f));
    }
    juce::Path straw;
    const float sway = std::sin (time * 2.4f) * 2.0f + bounce * 4.0f;
    straw.startNewSubPath (cx + 13, top);
    straw.lineTo (cx + 36 + sway, top - 38);
    straw.lineTo (cx + 58 + sway, top - 42);
    g.setColour (lilac);
    g.strokePath (straw, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float drip = cycle (0.45f, 0.0f), length = 12.0f + 17.0f * juce::jmin (1.0f, drip / 0.65f);
    g.setColour (drink);
    g.fillRoundedRectangle (cx + 20, top + 7, 7, length, 3.5f);
    g.fillEllipse (cx + 18.5f, top + length, 10, 11);

    for (int i = 0; i < 8; ++i)
    {
        const float t = cycle (0.22f + 0.03f * (float) (i % 3), 0.37f * (float) i);
        const float x = cx - 30.0f + (float) ((i * 29) % 60) + std::sin (time * 2.0f + (float) i) * 3.0f;
        const float size = 3.0f + (float) (i % 3) * 1.5f + energy * 2.0f;
        g.setColour (lilac.withAlpha ((1.0f - t) * (0.4f + 0.55f * energy)));
        g.drawEllipse (x, top - 10.0f - t * 62.0f, size, size, 1.3f);
    }

    drawCoil (true);

    // neck, hood and head
    const auto base = coil[count - 1].p;
    const float swing = std::sin (time * 1.7f) * 6.0f, rise = energy * 14.0f + bounce * 6.0f;
    const juce::Point<float> head (cx - 78.0f + swing, top - 38.0f - rise);
    const juce::Point<float> c1 (base.x - 26.0f, base.y - 8.0f), c2 (head.x - 22.0f - swing, head.y + 52.0f), neckEnd (head.x, head.y + 8.0f);
    auto onNeck = [&] (float t)
    {
        const float v = 1.0f - t;
        return base * (v * v * v) + c1 * (3 * v * v * t) + c2 * (3 * v * t * t) + neckEnd * (t * t * t);
    };
    const float flare = 18.0f + 8.0f * energy + std::sin (time * 2.2f) * 1.5f;
    juce::Path hood;
    hood.startNewSubPath (head.x, head.y - 10);
    hood.cubicTo (head.x + flare * 1.25f, head.y - 6, head.x + flare, head.y + 28, head.x + 5, head.y + 42);
    hood.lineTo (head.x - 5, head.y + 42);
    hood.cubicTo (head.x - flare, head.y + 28, head.x - flare * 1.25f, head.y - 6, head.x, head.y - 10);
    hood.closeSubPath();
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i <= 70; ++i)
        {
            const auto p = onNeck ((float) i / 70.0f);
            const float rad = 9.3f + (pass == 0 ? 1.6f : 0.0f);
            g.setColour (pass == 0 ? juce::Colour (0xff04251a) : leaf.interpolatedWith (emerald, 0.35f));
            g.fillEllipse (p.x - rad, p.y - rad, rad * 2, rad * 2);
        }
    g.setGradientFill ({ emerald, head.x, head.y - 10, leaf, head.x, head.y + 42, false });
    g.fillPath (hood);
    g.setColour (juce::Colour (0xff04251a));
    g.strokePath (hood, juce::PathStrokeType (1.8f));
    for (int i = 0; i < 4; ++i)                 // belly plates down the hood
    {
        const float y = head.y + 15.0f + 7.0f * (float) i, half = 8.5f - 1.4f * (float) i;
        g.setColour (lilac.withAlpha (0.85f));
        g.fillRoundedRectangle (head.x - half, y, half * 2, 4.0f, 2.0f);
    }
    for (float side : { -1.0f, 1.0f })
        { g.setColour (purple); g.fillPath (diamond (head.x + side * flare * 0.65f, head.y + 11, 7, 11)); }

    const float flick = cycle (0.8f, 0.0f);
    if (flick < 0.3f || bounce > 0.5f)          // forked tongue
    {
        const float reach = bounce > 0.5f ? 17.0f : 17.0f * std::sin (flick / 0.3f * pi);
        juce::Path tongue;
        const float tx = head.x + std::sin (time * 40.0f) * 1.5f, ty = head.y + 9 + reach;
        tongue.startNewSubPath (head.x, head.y + 9);
        tongue.lineTo (tx, ty);
        tongue.lineTo (tx - 4, ty + 6);
        tongue.startNewSubPath (tx, ty);
        tongue.lineTo (tx + 4, ty + 6);
        g.setColour (juce::Colour (0xffff4f8b));
        g.strokePath (tongue, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    juce::Path skull;
    skull.startNewSubPath (head.x - 13, head.y - 3);
    skull.cubicTo (head.x - 13, head.y - 18, head.x + 13, head.y - 18, head.x + 13, head.y - 3);
    skull.quadraticTo (head.x + 9, head.y + 11, head.x, head.y + 12);
    skull.quadraticTo (head.x - 9, head.y + 11, head.x - 13, head.y - 3);
    g.setGradientFill ({ emerald.brighter (0.2f), head.x, head.y - 16, leaf, head.x, head.y + 12, false });
    g.fillPath (skull);
    g.setColour (juce::Colour (0xff04251a));
    g.strokePath (skull, juce::PathStrokeType (1.8f));
    g.setColour (lilac);
    g.fillPath (diamond (head.x, head.y - 8, 7, 10));
    for (float side : { -1.0f, 1.0f })
    {
        const float ex = head.x + side * 6.5f, ey = head.y - 1;
        const float shine = 6.0f + 5.0f * energy;
        g.setGradientFill ({ juce::Colour (0xffffe45c).withAlpha (0.75f), ex, ey, juce::Colour (0x00ffe45c), ex + shine, ey, true });
        g.fillEllipse (ex - shine, ey - shine, shine * 2, shine * 2);
        g.setColour (juce::Colour (0xffffe45c));
        g.fillEllipse (ex - 3.5f, ey - 2.5f, 7, 5);
        g.setColour (juce::Colours::black);
        g.fillEllipse (ex - 0.9f, ey - 2.5f, 1.8f, 5);
    }
}

CobraEditor::CobraEditor (CobraProcessor& p) : AudioProcessorEditor (p), panel (p)
{
    addAndMakeVisible (panel);
    setResizable (true, true);
    setResizeLimits (675, 450, 1800, 1200);
    getConstrainer()->setFixedAspectRatio (1.5);
    setSize (900, 600);
}

void CobraEditor::resized()
{
    panel.setTransform ({});
    panel.setBounds (0, 0, 900, 600);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / 900.0f));
}

#include "ui/Keyboard.h"
#include "plugin/PluginProcessor.h"

namespace linus::ui
{

static bool isBlack (int n) { const int k = n % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }

KeyboardPanel::KeyboardPanel (UiContext& c) : ctx (c)
{
    octDown.onClick = [this] { lowest = juce::jmax (0, lowest - 12); repaint(); };
    octUp.onClick = [this] { lowest = juce::jmin (127 - 60, lowest + 12); repaint(); };
    octDown.setTooltip ("Octave down");
    octUp.setTooltip ("Octave up");
    addAndMakeVisible (octDown);
    addAndMakeVisible (octUp);
}

int KeyboardPanel::midiChannel() const
{
    const int ch = ctx.selectedChannel();
    if (! ctx.sampler().isChannel (ch)) return 1;
    const int m = ctx.sampler().getChannelInfo (ch).midiChannel;
    return m == kMidiChannelOmni ? 1 : m + 1;
}

void KeyboardPanel::refresh()
{
    const int ch = ctx.selectedChannel();
    std::bitset<128> s, ks, h;
    int sw = -1;
    if (ctx.sampler().isChannel (ch))
    {
        if (auto inst = ctx.sampler().channelInstrument (ch)) { s = inst->info.keyBindings; ks = inst->info.keyswitchBindings; }
        auto& cs = ctx.sampler().getEngine().channel (ch);
        const auto a = cs.heldKeys[0].load(), b = cs.heldKeys[1].load();
        for (int k = 0; k < 64; ++k) { h[(size_t) k] = ((a >> k) & 1) != 0; h[(size_t) (k + 64)] = ((b >> k) & 1) != 0; }
        sw = cs.lastKeyswitch.load();
    }
    if (s != sampled || ks != keyswitch || h != held || sw != activeKeyswitch || ch != shownChannel)
    {
        // Jump to the instrument's keyswitches when a new instrument appears.
        if (ks.any() && ks != keyswitch)
            for (int k = 0; k < 128; ++k) if (ks[(size_t) k]) { lowest = juce::jlimit (0, 67, k - k % 12); break; }
        sampled = s; keyswitch = ks; held = h; activeKeyswitch = sw; shownChannel = ch;
        repaint();
    }
}

juce::Rectangle<float> KeyboardPanel::keyRect (int note) const
{
    const float ww = (float) kbArea.getWidth() / (float) numWhite;
    int whiteIndex = 0;
    for (int n = lowest; n < note; ++n) if (! isBlack (n)) ++whiteIndex;
    if (! isBlack (note))
        return { (float) kbArea.getX() + whiteIndex * ww, (float) kbArea.getY(), ww, (float) kbArea.getHeight() };
    return { (float) kbArea.getX() + whiteIndex * ww - ww * 0.3f, (float) kbArea.getY(), ww * 0.6f, (float) kbArea.getHeight() * 0.6f };
}

int KeyboardPanel::keyAt (juce::Point<int> p) const
{
    if (! kbArea.contains (p)) return -1;
    int last = lowest;
    for (int n = lowest; n < 128; ++n)
    {
        if (! isBlack (n)) { if (keyRect (n).getRight() > (float) kbArea.getRight() + 1.0f) break; last = n; continue; }
        if (keyRect (n).contains (p.toFloat())) return n;
    }
    for (int n = lowest; n <= last; ++n) if (! isBlack (n) && keyRect (n).contains (p.toFloat())) return n;
    return -1;
}

void KeyboardPanel::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    g.setColour (juce::Colours::black);
    g.fillRect (getLocalBounds().removeFromTop (1));

    auto s = side;
    g.setColour (colours::text);
    g.setFont (Fonts::body (11.5f));
    const int ch = ctx.selectedChannel();
    g.drawText (ctx.sampler().isChannel (ch) ? "Channel " + juce::String (ch + 1).paddedLeft ('0', 2) + " keyboard" : juce::String ("No channel"),
                s.removeFromTop (16), juce::Justification::left);
    auto legend = [&] (juce::Colour c, const juce::String& t)
    {
        auto r = s.removeFromTop (17);
        g.setColour (c);
        g.fillRoundedRectangle (r.removeFromLeft (10).withSizeKeepingCentre (10, 10).toFloat(), 2.0f);
        g.setColour (colours::dim);
        g.drawText (t, r.withTrimmedLeft (6), juce::Justification::left);
    };
    legend (juce::Colour (0xfff6e2bd), "Sampled");
    legend (juce::Colour (0xff8fd8d1), "Keyswitch");
    legend (colours::amber, "Playing");

    int last = lowest;
    for (int n = lowest; n < 128; ++n) { if (! isBlack (n) && keyRect (n).getRight() > (float) kbArea.getRight() + 1.0f) break; last = n; }
    for (int n = lowest; n <= last; ++n)
    {
        if (isBlack (n)) continue;
        auto r = keyRect (n).reduced (0.5f, 0);
        juce::Colour c (0xffe8eaec);
        if (keyswitch[(size_t) n]) c = n == activeKeyswitch ? juce::Colour (0xff3fd8cc) : juce::Colour (0xff8fd8d1);
        else if (sampled[(size_t) n]) c = juce::Colour (0xfff6e2bd);
        if (held[(size_t) n] || n == mouseNote) c = colours::amber;
        g.setColour (c);
        g.fillRoundedRectangle (r.withTrimmedTop (-3.0f), 3.0f);
        g.setColour (juce::Colour (0xff6c737a));
        g.drawRoundedRectangle (r.withTrimmedTop (-3.0f), 3.0f, 1.0f);
        if (n % 12 == 0)
        {
            g.setColour (juce::Colour (0xff6c737a));
            g.setFont (Fonts::body (9.5f));
            g.drawText ("C" + juce::String (n / 12 - 1), r.removeFromBottom (14), juce::Justification::centred);
        }
    }
    for (int n = lowest; n <= last; ++n)
    {
        if (! isBlack (n)) continue;
        auto r = keyRect (n);
        juce::Colour c (0xff16191c);
        if (keyswitch[(size_t) n]) c = n == activeKeyswitch ? juce::Colour (0xff3fd8cc) : juce::Colour (0xff2a7d76);
        if (held[(size_t) n] || n == mouseNote) c = juce::Colour (0xffc9821c);
        g.setColour (c);
        g.fillRoundedRectangle (r.withTrimmedTop (-3.0f), 2.0f);
    }
}

void KeyboardPanel::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    side = r.removeFromLeft (140);
    auto oct = side.removeFromBottom (24);
    octDown.setBounds (oct.removeFromLeft (30));
    oct.removeFromLeft (6);
    octUp.setBounds (oct.removeFromLeft (30));
    kbArea = r;
    numWhite = juce::jlimit (14, 52, kbArea.getWidth() / 22);
}

void KeyboardPanel::play (int note, bool on)
{
    if (note < 0) return;
    auto& p = ctx.processor();
    p.injectMidi (on ? juce::MidiMessage::noteOn (midiChannel(), note, (juce::uint8) 100) : juce::MidiMessage::noteOff (midiChannel(), note));
}

void KeyboardPanel::mouseDown (const juce::MouseEvent& e)
{
    mouseNote = keyAt (e.getPosition());
    play (mouseNote, true);
    repaint();
}

void KeyboardPanel::mouseDrag (const juce::MouseEvent& e)
{
    const int n = keyAt (e.getPosition());
    if (n == mouseNote) return;
    play (mouseNote, false);
    mouseNote = n;
    play (mouseNote, true);
    repaint();
}

void KeyboardPanel::mouseUp (const juce::MouseEvent&)
{
    play (mouseNote, false);
    mouseNote = -1;
    repaint();
}

} // namespace linus::ui

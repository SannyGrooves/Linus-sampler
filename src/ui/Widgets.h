#pragma once

#include "ui/Theme.h"

namespace linus::ui
{

/** Small caption + control pair used in channel units ("MIDI ch", "Output", ...). */
class Caption final : public juce::Component
{
public:
    explicit Caption (juce::String t) : text (std::move (t)) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics& g) override
    {
        g.setColour (colours::faint);
        g.setFont (Fonts::body (10.5f));
        g.drawText (text, getLocalBounds(), juce::Justification::bottomLeft);
    }
    void setText (const juce::String& t) { text = t; repaint(); }
private:
    juce::String text;
};

/** Round status LED (MIDI activity, disk). */
class Led final : public juce::Component
{
public:
    void setOn (bool on) { if (on != lit) { lit = on; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().withSizeKeepingCentre (8.0f, 8.0f);
        if (lit)
        {
            g.setColour (colours::teal.withAlpha (0.35f));
            g.fillEllipse (r.expanded (3.0f));
        }
        g.setColour (lit ? colours::teal : juce::Colour (0xff1d3533));
        g.fillEllipse (r);
        g.setColour (juce::Colours::black);
        g.drawEllipse (r, 1.0f);
    }
private:
    bool lit = false;
};

/** Vertical peak meter. */
class Meter final : public juce::Component
{
public:
    void setLevel (float l) { l = juce::jlimit (0.0f, 1.2f, l); if (std::abs (l - level) > 0.004f) { level = l; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff14181b));
        g.fillRoundedRectangle (r, 2.0f);
        const float db = juce::Decibels::gainToDecibels (level, -60.0f);
        const float frac = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        auto fill = r.reduced (1.0f).removeFromBottom ((r.getHeight() - 2.0f) * frac);
        g.setGradientFill (juce::ColourGradient (colours::teal, 0, r.getBottom(), level > 1.0f ? colours::red : colours::amber, 0, r.getY(), false));
        g.fillRect (fill);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (r, 2.0f, 1.0f);
    }
private:
    float level = 0.0f;
};

/** Small rotary knob with a caption underneath. */
class LabelledKnob final : public juce::Component
{
public:
    explicit LabelledKnob (juce::String caption) : text (std::move (caption))
    {
        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        knob.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        addAndMakeVisible (knob);
    }
    void resized() override { auto r = getLocalBounds(); knob.setBounds (r.removeFromTop (r.getHeight() - 13)); }
    void paint (juce::Graphics& g) override
    {
        g.setColour (colours::faint);
        g.setFont (Fonts::body (10.0f));
        g.drawText (text, getLocalBounds().removeFromBottom (12), juce::Justification::centred);
    }
    void setCaption (const juce::String& t) { text = t; repaint(); }
    juce::Slider knob;
private:
    juce::String text;
};

/** Caption + combo box, for switch / selector parameters (effect types, modulation waves, EQ shapes). */
class ChoiceControl final : public juce::Component
{
public:
    explicit ChoiceControl (juce::String caption) : text (std::move (caption)) { addAndMakeVisible (box); }
    void resized() override { box.setBounds (getLocalBounds().withTrimmedTop (14)); }
    void paint (juce::Graphics& g) override
    {
        g.setColour (colours::faint);
        g.setFont (Fonts::body (10.0f));
        g.drawText (text, getLocalBounds().removeFromTop (13), juce::Justification::left);
    }
    juce::ComboBox box;
private:
    juce::String text;
};

/** Amber primary button. */
inline void makePrimary (juce::TextButton& b)
{
    b.setColour (juce::TextButton::buttonColourId, colours::amber);
    b.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff241a06));
    b.getProperties().set ("bold", true);
}

/** Toggle button with an "on" colour (mute = red, solo = amber). */
inline void makeToggle (juce::TextButton& b, juce::Colour on)
{
    b.setClickingTogglesState (true);
    b.setColour (juce::TextButton::buttonColourId, colours::well);
    b.setColour (juce::TextButton::buttonOnColourId, on);
    b.setColour (juce::TextButton::textColourOffId, colours::dim);
    b.setColour (juce::TextButton::textColourOnId, juce::Colour (0xff241a06));
    b.getProperties().set ("bold", true);
}

/** Fills a combo with "Main", "Aux 1".."Aux 7" (ids = bus + 1). */
inline void fillBusCombo (juce::ComboBox& c, bool withLastAux = false)
{
    c.clear (juce::dontSendNotification);
    if (withLastAux) c.addItem ("Last aux", 100);
    c.addItem ("Main", 1);
    for (int i = 1; i < 8; ++i) c.addItem ("Aux " + juce::String (i), i + 1);
}

/** Fills a combo with "Omni", "1".."16" (ids: omni = 100, channel n = n + 1). */
inline void fillMidiChannelCombo (juce::ComboBox& c)
{
    c.clear (juce::dontSendNotification);
    c.addItem ("Omni", 100);
    for (int i = 0; i < 16; ++i) c.addItem (juce::String (i + 1), i + 1);
}

} // namespace linus::ui

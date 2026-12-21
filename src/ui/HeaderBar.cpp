#include "ui/HeaderBar.h"

namespace linus::ui
{

HeaderBar::HeaderBar (UiContext& c) : ctx (c)
{
    master.setSliderStyle (juce::Slider::LinearHorizontal);
    master.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    master.setRange (0.0, 1.5, 0.001);
    master.setSkewFactor (0.6);
    master.setValue (ctx.sampler().globalVolume(), juce::dontSendNotification);
    master.setDoubleClickReturnValue (true, 1.0);
    master.setTooltip ("Master volume (F-17). Double-click for 0 dB.");
    master.onValueChange = [this] { ctx.sampler().setGlobalVolume ((float) master.getValue()); repaint (masterArea); };
    addAndMakeVisible (master);

    makeToggle (eqButton, colours::teal);
    eqButton.setClickingTogglesState (false);
    eqButton.setTooltip ("Master EQ on the main output. Lit while it is shaping the sound.");
    eqButton.onClick = [this] { ctx.showMasterEq(); };
    eqButton.setToggleState (ctx.sampler().getEngine().masterEq.isActive(), juce::dontSendNotification);
    addAndMakeVisible (eqButton);

    openButton.onClick = [this] { if (onOpenSession) onOpenSession(); };
    saveButton.onClick = [this] { if (onSaveSession) onSaveSession(); };
    makePrimary (addButton);
    addButton.setTooltip ("Add a sampler channel (up to 16)");
    addButton.onClick = [this]
    {
        auto r = ctx.sampler().addChannel();
        if (r.failed()) ctx.setStatus (r.message());
        else ctx.selectChannel (r.value);
    };
    openButton.setTooltip ("Open a session file (.lsession) or an LSCP script (.lscp)");
    saveButton.setTooltip ("Save the session as a file");
    for (auto* b : { &openButton, &saveButton, &addButton }) addAndMakeVisible (b);
}

void HeaderBar::refresh()
{
    auto& e = ctx.sampler().getEngine();
    const int v = e.totalVoices.load(), vl = e.voiceLimit.load(), s = e.totalStreams.load(), sl = e.streamLimit.load();
    const int c = juce::roundToInt (e.cpuLoad.load() * 100.0f);
    std::array<float, 12> fills {};
    int n = 0;
    for (int i = 0; i < kStreamPoolSize && n < 12; ++i)
        if (e.streamer().slot (i).state.load() == DiskStream::active) fills[(size_t) n++] = e.streamer().fillPercent (i) / 100.0f;
    if (v != voices || vl != voiceLimit || s != streams || sl != streamLimit || c != cpu || fills != bufferFill)
    {
        voices = v; voiceLimit = vl; streams = s; streamLimit = sl; cpu = c; bufferFill = fills;
        repaint (lcdArea);
    }
    if (! master.isMouseButtonDown() && std::abs (master.getValue() - ctx.sampler().globalVolume()) > 0.0005)
        master.setValue (ctx.sampler().globalVolume(), juce::dontSendNotification);
    const bool eqActive = ctx.sampler().getEngine().masterEq.isActive();
    if (eqButton.getToggleState() != eqActive) eqButton.setToggleState (eqActive, juce::dontSendNotification);
}

void HeaderBar::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    g.setColour (juce::Colours::black);
    g.fillRect (getLocalBounds().removeFromBottom (1));

    auto r = getLocalBounds().reduced (14, 10);
    g.setColour (colours::text);
    g.setFont (Fonts::display (21.0f));
    g.drawText ("Linus Sampler", r.removeFromLeft (190).withTrimmedBottom (14), juce::Justification::bottomLeft);
    g.setColour (colours::dim);
    g.setFont (Fonts::body (11.0f));
    g.drawText ("16-part streaming sampler", juce::Rectangle<int> (14, getHeight() - 24, 200, 14), juce::Justification::left);

    // LCD
    drawLcdBackground (g, lcdArea.toFloat());
    auto lcd = lcdArea.reduced (14, 7);
    auto cell = [&] (const juce::String& cap, int width, std::function<void (juce::Rectangle<int>)> body)
    {
        auto c = lcd.removeFromLeft (width);
        g.setColour (colours::amberDim);
        g.setFont (Fonts::body (10.0f));
        g.drawText (cap, c.removeFromTop (12), juce::Justification::left);
        body (c);
        lcd.removeFromLeft (16);
    };
    auto lcdText = [&] (juce::Rectangle<int> a, const juce::String& lit, const juce::String& unlit)
    {
        g.setFont (Fonts::lcd (19.0f));
        g.setColour (colours::amber);
        g.drawText (lit, a, juce::Justification::centredLeft);
        if (unlit.isNotEmpty())
        {
            const int w = juce::GlyphArrangement::getStringWidthInt (Fonts::lcd (19.0f), lit);
            g.setColour (juce::Colour (0xff3a2f17));
            g.drawText (unlit, a.withTrimmedLeft (w + 2), juce::Justification::centredLeft);
        }
    };
    cell ("Voices", 110, [&] (auto a) { lcdText (a, juce::String (voices).paddedLeft ('0', 3), juce::String (voiceLimit).paddedLeft ('0', 3)); });
    cell ("Disk streams", 110, [&] (auto a) { lcdText (a, juce::String (streams).paddedLeft ('0', 3), juce::String (streamLimit).paddedLeft ('0', 3)); });
    cell ("CPU %", 50, [&] (auto a) { lcdText (a, juce::String (juce::jmin (cpu, 99)).paddedLeft ('0', 2), {}); });
    cell ("Stream buffers", 70, [&] (auto a)
    {
        auto bars = a.reduced (0, 3);
        for (int i = 0; i < 12; ++i)
        {
            auto b = bars.removeFromLeft (4);
            bars.removeFromLeft (2);
            const float f = bufferFill[(size_t) i];
            g.setColour (juce::Colour (0xff3a2f17));
            g.fillRect (b);
            g.setColour (colours::amber);
            g.fillRect (b.removeFromBottom (juce::roundToInt (b.getHeight() * f)));
        }
    });

    // Master caption
    g.setColour (colours::dim);
    g.setFont (Fonts::body (11.0f));
    auto cap = masterArea.withHeight (16).withTrimmedRight (masterArea.getWidth() - master.getWidth());
    g.drawText ("Master volume", cap, juce::Justification::left);
    g.drawText (juce::String (juce::Decibels::gainToDecibels ((float) master.getValue(), -60.0f), 1) + " dB", cap, juce::Justification::right);
}

void HeaderBar::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    r.removeFromLeft (200);
    lcdArea = r.removeFromLeft (juce::jmin (420, r.getWidth() / 2));
    r.removeFromLeft (16);
    // Master section: volume slider + EQ button
    masterArea = r.removeFromLeft (236);
    auto m = masterArea;
    eqButton.setBounds (m.removeFromRight (40).withTrimmedTop (14).withHeight (26));
    m.removeFromRight (6);
    master.setBounds (m.withTrimmedTop (16).withHeight (22));
    auto buttons = r.removeFromRight (330).withSizeKeepingCentre (330, 30);
    addButton.setBounds (buttons.removeFromRight (116));
    buttons.removeFromRight (8);
    saveButton.setBounds (buttons.removeFromRight (60));
    buttons.removeFromRight (8);
    openButton.setBounds (buttons.removeFromRight (110));
}

} // namespace linus::ui

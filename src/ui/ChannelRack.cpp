#include "ui/ChannelRack.h"
#include "ui/DragPayload.h"

namespace linus::ui
{

static constexpr int kUnitHeight = 58;

// ------------------------------------------------------------------------------------------------
// Options panel
// ------------------------------------------------------------------------------------------------

struct ChannelOptions::SendRow final : public juce::Component
{
    SendRow (UiContext& c, int channel, int send) : ctx (c), ch (channel), id (send)
    {
        name.setFont (Fonts::semibold (12.0f));
        name.setColour (juce::Label::textColourId, colours::text);
        name.setEditable (false, true);
        name.onTextChange = [this] { ctx.sampler().setFxSendName (ch, id, name.getText()); };
        for (int cc = 0; cc < 128; ++cc) ccBox.addItem ("CC " + juce::String (cc), cc + 1);
        ccBox.onChange = [this] { ctx.sampler().setFxSendController (ch, id, ccBox.getSelectedId() - 1); };
        destBox.onChange = [this] { applyDestination(); };
        level.setSliderStyle (juce::Slider::LinearHorizontal);
        level.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        level.setRange (0.0, 1.0, 0.001);
        level.onValueChange = [this] { ctx.sampler().setFxSendLevel (ch, id, (float) level.getValue()); };
        level.setTooltip ("Send level. MIDI controller moves it too (F-18).");
        remove.setTooltip ("Remove this send");
        remove.onClick = [this] { auto& s = ctx.sampler(); juce::MessageManager::callAsync ([&s, c = ch, i = id] { s.destroyFxSend (c, i); }); };
        for (auto* comp : std::initializer_list<juce::Component*> { &name, &ccBox, &destBox, &level, &remove }) addAndMakeVisible (comp);
        refresh();
    }

    void applyDestination()
    {
        const int sel = destBox.getSelectedId();
        auto& s = ctx.sampler();
        if (sel >= 1000) { s.setFxSendEffect (ch, id, (sel - 1000) / 10, (sel - 1000) % 10); }
        else { s.removeFxSendEffect (ch, id); s.setFxSendOutputBus (ch, id, sel == 100 ? -1 : sel - 1); }
    }

    void refresh()
    {
        auto f = ctx.sampler().getFxSendInfo (ch, id);
        if (f.id < 0) return;
        if (! name.isBeingEdited()) name.setText (f.name, juce::dontSendNotification);
        ccBox.setSelectedId (f.controller + 1, juce::dontSendNotification);
        destBox.clear (juce::dontSendNotification);
        destBox.addItem ("Last aux output", 100);
        destBox.addItem ("Main output", 1);
        for (int b = 1; b < kNumOutputBuses; ++b) destBox.addItem ("Aux " + juce::String (b), b + 1);
        for (int c : ctx.sampler().chainIds())
        {
            destBox.addSeparator();
            for (int p = 0; p < kMaxChainSlots; ++p)
                destBox.addItem ("Chain " + juce::String (c + 1) + ", effect " + juce::String (p + 1), 1000 + c * 10 + p);
        }
        destBox.setSelectedId (f.chain >= 0 ? 1000 + f.chain * 10 + f.chainPosition : (f.outputBus < 0 ? 100 : f.outputBus + 1), juce::dontSendNotification);
        if (! level.isMouseButtonDown()) level.setValue (f.level, juce::dontSendNotification);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        name.setBounds (r.removeFromLeft (120));
        r.removeFromLeft (6);
        ccBox.setBounds (r.removeFromLeft (80).reduced (0, 3));
        r.removeFromLeft (8);
        remove.setBounds (r.removeFromRight (26).reduced (0, 3));
        r.removeFromRight (8);
        destBox.setBounds (r.removeFromLeft (180).reduced (0, 3));
        r.removeFromLeft (12);
        level.setBounds (r);
    }

    UiContext& ctx;
    int ch, id;
    juce::Label name;
    juce::ComboBox ccBox, destBox;
    juce::Slider level;
    juce::TextButton remove { "x" };
};

ChannelOptions::ChannelOptions (UiContext& c, int channel) : ctx (c), ch (channel)
{
    mapBox.onChange = [this]
    {
        const int id = mapBox.getSelectedId();
        ctx.sampler().setChannelMap (ch, id == 1 ? kMapNone : id == 2 ? kMapDefault : id - 10);
    };
    mapBox.setTooltip ("Bank select + program change switch instruments using this map (F-20)");
    addSend.setTooltip ("Add an FX send controlled by a MIDI CC (F-18)");
    addSend.onClick = [this]
    {
        const auto existing = ctx.sampler().fxSendIds (ch);
        const int cc = existing.empty() ? 91 : existing.size() == 1 ? 93 : 12 + (int) existing.size();
        const auto name = existing.empty() ? juce::String ("Reverb send") : existing.size() == 1 ? juce::String ("Chorus send") : juce::String ("Send");
        auto r = ctx.sampler().createFxSend (ch, cc, name);
        if (r.failed()) ctx.setStatus (r.message());
    };
    effects.onClick = [this] { ctx.showEffects (ch); };
    reset.onClick = [this] { ctx.sampler().resetChannel (ch); ctx.setStatus ("Channel " + juce::String (ch + 1) + " reset"); };
    remove.onClick = [this] { auto& s = ctx.sampler(); juce::MessageManager::callAsync ([&s, c = ch] { s.removeChannel (c); }); };
    for (auto* comp : std::initializer_list<juce::Component*> { &mapCaption, &mapBox, &addSend, &effects, &reset, &remove }) addAndMakeVisible (comp);
    refresh();
}

void ChannelOptions::rebuildSends()
{
    const auto ids = ctx.sampler().fxSendIds (ch);
    if (ids == shownSends) { for (auto& r : sendRows) r->refresh(); return; }
    shownSends = ids;
    sendRows.clear();
    for (int id : ids)
    {
        sendRows.push_back (std::make_unique<SendRow> (ctx, ch, id));
        addAndMakeVisible (*sendRows.back());
    }
    if (auto* p = getParentComponent()) p->resized();
    resized();
}

void ChannelOptions::refresh()
{
    const auto info = ctx.sampler().getChannelInfo (ch);
    mapBox.clear (juce::dontSendNotification);
    mapBox.addItem ("None (ignore program changes)", 1);
    mapBox.addItem ("Default map", 2);
    for (int id : ctx.sampler().maps().ids()) mapBox.addItem (ctx.sampler().maps().get (id)->name, id + 10);
    mapBox.setSelectedId (info.mapSetting == kMapNone ? 1 : info.mapSetting == kMapDefault ? 2 : info.mapSetting + 10, juce::dontSendNotification);
    rebuildSends();
}

int ChannelOptions::preferredHeight() const { return 56 + (int) sendRows.size() * 30 + (sendRows.empty() ? 0 : 8); }

void ChannelOptions::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff252b31));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 4.0f, 1.0f);
    if (! sendRows.empty())
    {
        g.setColour (colours::faint);
        g.setFont (Fonts::body (10.5f));
        g.drawText ("FX sends: name, MIDI controller, destination, level", 36, 50, 400, 12, juce::Justification::left);
    }
}

void ChannelOptions::resized()
{
    auto r = getLocalBounds().reduced (12, 8).withTrimmedLeft (24);
    auto top = r.removeFromTop (40);
    auto mapCol = top.removeFromLeft (230);
    mapCaption.setBounds (mapCol.removeFromTop (13));
    mapBox.setBounds (mapCol.withHeight (26).withY (mapCol.getY() + 1));
    auto buttons = top.removeFromBottom (28);
    remove.setBounds (buttons.removeFromRight (74));
    buttons.removeFromRight (6);
    reset.setBounds (buttons.removeFromRight (104));
    buttons.removeFromRight (6);
    effects.setBounds (buttons.removeFromRight (84));
    buttons.removeFromRight (6);
    addSend.setBounds (buttons.removeFromRight (96));
    if (! sendRows.empty()) r.removeFromTop (16);
    for (auto& row : sendRows) row->setBounds (r.removeFromTop (30));
}

// ------------------------------------------------------------------------------------------------
// Channel unit
// ------------------------------------------------------------------------------------------------

ChannelUnit::ChannelUnit (UiContext& c, int channel) : ctx (c), ch (channel)
{
    fillMidiChannelCombo (midiBox);
    midiBox.onChange = [this]
    {
        const int id = midiBox.getSelectedId();
        ctx.sampler().setChannelMidiChannel (ch, id == 100 ? kMidiChannelOmni : id - 1);
    };
    midiBox.setTooltip ("MIDI channel this part listens to (F-14)");
    fillBusCombo (outBox);
    outBox.onChange = [this] { ctx.sampler().setChannelOutputBus (ch, outBox.getSelectedId() - 1); };
    outBox.setTooltip ("Output: main or an aux stereo bus. Enable aux outputs in your DAW (F-15).");

    volume.setSliderStyle (juce::Slider::LinearHorizontal);
    volume.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    volume.setRange (0.0, 2.0, 0.001);
    volume.setSkewFactor (0.5);
    volume.setDoubleClickReturnValue (true, 1.0);
    volume.onValueChange = [this] { ctx.sampler().setChannelVolume (ch, (float) volume.getValue()); };
    volume.setPopupDisplayEnabled (true, true, nullptr);
    volume.textFromValueFunction = [] (double v) { return juce::String (juce::Decibels::gainToDecibels ((float) v, -60.0f), 1) + " dB"; };

    makeToggle (mute, colours::red);
    makeToggle (solo, colours::amber);
    mute.setTooltip ("Mute");
    solo.setTooltip ("Solo: mutes every channel that isn't soloed");
    mute.onClick = [this] { ctx.sampler().setChannelMute (ch, mute.getToggleState()); };
    solo.onClick = [this] { ctx.sampler().setChannelSolo (ch, solo.getToggleState()); };

    for (auto* k : { &send1, &send2 })
    {
        k->knob.setRange (0.0, 1.0, 0.001);
        k->knob.setTooltip ("FX send level (right-click for options)");
    }
    send1.knob.onValueChange = [this] { if (sendIds.size() > 0) ctx.sampler().setFxSendLevel (ch, sendIds[0], (float) send1.knob.getValue()); };
    send2.knob.onValueChange = [this] { if (sendIds.size() > 1) ctx.sampler().setFxSendLevel (ch, sendIds[1], (float) send2.knob.getValue()); };

    chevron.setButtonText (">");
    chevron.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    chevron.setTooltip ("Show options: instrument map, FX sends, reset, remove");
    chevron.onClick = [this] { expanded = ! expanded; chevron.setButtonText (expanded ? "v" : ">"); if (onExpandChanged) onExpandChanged(); };

    for (auto* comp : std::initializer_list<juce::Component*> { &led, &meter, &midiCaption, &outCaption, &volCaption, &midiBox, &outBox,
                                                                &volume, &mute, &solo, &send1, &send2, &chevron })
        addAndMakeVisible (comp);
    refreshInfo();
}

ChannelUnit::~ChannelUnit() = default;

bool ChannelUnit::isInterestedInDragSource (const SourceDetails& d)
{
    juce::File f; int index = 0;
    return resolveDragPayload (ctx, d.description, f, index);
}

void ChannelUnit::itemDropped (const SourceDetails& d)
{
    setDropHighlight (false);
    juce::File f; int index = 0;
    if (resolveDragPayload (ctx, d.description, f, index))
    {
        ctx.selectChannel (ch);
        ctx.loadIntoChannel (ch, f, index);
    }
}

bool ChannelUnit::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && isInstrumentFile (files[0]);
}

void ChannelUnit::filesDropped (const juce::StringArray& files, int, int)
{
    setDropHighlight (false);
    if (files.size() == 1 && isInstrumentFile (files[0]))
    {
        ctx.selectChannel (ch);
        ctx.loadIntoChannel (ch, juce::File (files[0]), 0);
    }
}

void ChannelRack::Content::itemDropped (const SourceDetails& d)
{
    setHighlight (false);
    juce::File f; int index = 0;
    if (addSlot.contains (d.localPosition) && resolveDragPayload (ctx, d.description, f, index))
        ctx.loadIntoChannel (-1, f, index);
}

void ChannelRack::Content::filesDropped (const juce::StringArray& files, int x, int y)
{
    setHighlight (false);
    if (! addSlot.contains (x, y)) return;
    for (auto& path : files)   // several files: one new channel each
        if (isInstrumentFile (path)) ctx.loadIntoChannel (-1, juce::File (path), 0);
}

void ChannelUnit::refreshInfo()
{
    info = ctx.sampler().getChannelInfo (ch);
    midiBox.setSelectedId (info.midiChannel == kMidiChannelOmni ? 100 : info.midiChannel + 1, juce::dontSendNotification);
    outBox.setSelectedId (info.outputBus + 1, juce::dontSendNotification);
    if (! volume.isMouseButtonDown()) volume.setValue (info.volume, juce::dontSendNotification);
    mute.setToggleState (info.mute, juce::dontSendNotification);
    solo.setToggleState (info.solo, juce::dontSendNotification);
    mute.setAlpha (info.mutedBySolo ? 0.6f : 1.0f);
    mute.setTooltip (info.mutedBySolo ? "Muted because another channel is soloed" : "Mute");

    sendIds = ctx.sampler().fxSendIds (ch);
    LabelledKnob* knobs[] = { &send1, &send2 };
    for (int i = 0; i < 2; ++i)
    {
        auto* k = knobs[i];
        if (i < (int) sendIds.size())
        {
            const auto f = ctx.sampler().getFxSendInfo (ch, sendIds[(size_t) i]);
            k->setCaption (f.name.substring (0, 6));
            k->knob.setEnabled (true);
            if (! k->knob.isMouseButtonDown()) k->knob.setValue (f.level, juce::dontSendNotification);
        }
        else
        {
            k->setCaption (i == 0 ? "Rev" : "Cho");
            k->knob.setEnabled (false);
            k->knob.setValue (0.0, juce::dontSendNotification);
        }
    }

    juce::String tip = info.instrumentName.isNotEmpty() ? info.instrumentName + "\n" + info.instrumentFile.getFullPathName()
                                                        : juce::String ("Click to load an instrument");
    if (info.loadError.isNotEmpty()) tip = info.loadError + "\nClick to choose the file again.";
    setTooltip (tip);
    repaint();
}

void ChannelUnit::refreshTelemetry()
{
    auto& cs = ctx.sampler().getEngine().channel (ch);
    const auto m = cs.midiActivity.load();
    if (m != lastMidi) { lastMidi = m; ledHold = 4; }
    led.setOn (ledHold > 0);
    if (ledHold > 0) --ledHold;
    meter.setLevel (cs.peak.load());
    const int status = ctx.sampler().getChannelInfo (ch).instrumentStatus;
    const int voices = cs.voiceCount.load();
    if (status != info.instrumentStatus || voices != info.voices) { info.instrumentStatus = status; info.voices = voices; repaint (nameArea); }
}

void ChannelUnit::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const bool selected = ctx.selectedChannel() == ch;
    g.setColour (colours::unit);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (selected ? colours::amberDim : juce::Colours::black);
    g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, selected ? 1.5f : 1.0f);
    if (dropHighlight)
    {
        g.setColour (colours::amber.withAlpha (0.12f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (colours::amber);
        g.drawRoundedRectangle (r.reduced (1.0f), 4.0f, 2.0f);
    }

    // rack ear with screws
    auto ear = juce::Rectangle<float> (0, 0, 22, r.getHeight());
    g.setColour (juce::Colour (0xff282e35));
    g.fillRoundedRectangle (ear, 4.0f);
    g.setColour (juce::Colours::black);
    g.fillRect (ear.withX (21).withWidth (1));
    for (float y : { 11.0f, r.getHeight() - 11.0f })
    {
        g.setColour (juce::Colour (0xff11151a));
        g.fillEllipse (11.0f - 3.5f, y - 3.5f, 7.0f, 7.0f);
        g.setColour (juce::Colour (0xff4a535d));
        g.drawEllipse (11.0f - 3.5f, y - 3.5f, 7.0f, 7.0f, 1.2f);
    }

    g.setColour (selected ? colours::amber : colours::dim);
    g.setFont (Fonts::lcd (15.0f));
    g.drawText (juce::String (ch + 1).paddedLeft ('0', 2), numberArea, juce::Justification::centredLeft);

    // Instrument LCD
    drawLcdBackground (g, nameArea.toFloat());
    auto t = nameArea.reduced (10, 5);
    const bool empty = info.instrumentFile == juce::File() && info.instrumentName.isEmpty();
    const bool failed = info.instrumentStatus < -1;
    const bool loading = info.instrumentStatus >= 0 && info.instrumentStatus < 100;
    g.setColour (empty ? colours::amberDim : (failed ? colours::red : colours::amber));
    g.setFont (Fonts::semibold (14.0f));
    juce::String title = empty ? "Empty" : info.instrumentName.isNotEmpty() ? info.instrumentName : info.instrumentFile.getFileNameWithoutExtension();
    if (failed) title = "Missing: " + info.instrumentFile.getFileName();
    g.drawText (title, t.removeFromTop (17), juce::Justification::centredLeft, true);
    if (loading)
    {
        auto bar = t.withHeight (4).withY (t.getY() + 5).toFloat();
        g.setColour (juce::Colour (0xff3a2f17));
        g.fillRoundedRectangle (bar, 2.0f);
        g.setColour (colours::amber);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (float) info.instrumentStatus / 100.0f), 2.0f);
    }
    else
    {
        g.setColour (colours::amberDim);
        g.setFont (Fonts::body (10.5f));
        juce::String sub;
        if (empty) sub = "Click to load an instrument";
        else if (failed) sub = "Click to choose the file again";
        else
        {
            sub = info.engineName.toUpperCase();
            if (info.instrumentIndex > 0) sub << " #" << info.instrumentIndex;
            sub << "  " << info.voices << (info.voices == 1 ? " voice" : " voices");
        }
        g.drawText (sub, t, juce::Justification::centredLeft, true);
    }
}

void ChannelUnit::resized()
{
    auto r = getLocalBounds();
    r.removeFromLeft (22 + 12);
    numberArea = r.removeFromLeft (30);
    led.setBounds (r.removeFromLeft (16).withSizeKeepingCentre (16, 16));
    r.removeFromLeft (8);
    chevron.setBounds (r.removeFromRight (28).withSizeKeepingCentre (24, 24));
    r.removeFromRight (6);
    meter.setBounds (r.removeFromRight (8).withSizeKeepingCentre (8, 40));
    r.removeFromRight (10);
    auto knobs = r.removeFromRight (68);
    send2.setBounds (knobs.removeFromRight (34).withSizeKeepingCentre (34, 44));
    send1.setBounds (knobs.removeFromRight (34).withSizeKeepingCentre (34, 44));
    r.removeFromRight (10);
    auto ms = r.removeFromRight (58).withSizeKeepingCentre (58, 24);
    solo.setBounds (ms.removeFromRight (26));
    mute.setBounds (ms.removeFromLeft (26));
    r.removeFromRight (12);
    auto vol = r.removeFromRight (juce::jmin (150, r.getWidth() / 4));
    volCaption.setBounds (vol.removeFromTop (22).withTrimmedTop (8));
    volume.setBounds (vol.withHeight (22));
    r.removeFromRight (12);
    auto out = r.removeFromRight (80);
    outCaption.setBounds (out.removeFromTop (20).withTrimmedTop (6));
    outBox.setBounds (out.withHeight (26));
    r.removeFromRight (8);
    auto midi = r.removeFromRight (74);
    midiCaption.setBounds (midi.removeFromTop (20).withTrimmedTop (6));
    midiBox.setBounds (midi.withHeight (26));
    r.removeFromRight (14);
    nameArea = r.withSizeKeepingCentre (r.getWidth(), 40);
}

void ChannelUnit::mouseUp (const juce::MouseEvent& e)
{
    ctx.selectChannel (ch);
    if (e.mods.isPopupMenu()) { showMenu(); return; }
    if (nameArea.contains (e.getPosition())) ctx.showLoadDialog (ch);
}

void ChannelUnit::showMenu()
{
    juce::PopupMenu m;
    m.addItem ("Load instrument...", [this] { ctx.showLoadDialog (ch); });
    m.addItem ("Reload", info.instrumentFile.existsAsFile(), false, [this] { ctx.loadIntoChannel (ch, info.instrumentFile, info.instrumentIndex); });
    m.addItem ("Show in file browser", info.instrumentFile.existsAsFile(), false, [f = info.instrumentFile] { f.revealToUser(); });
    m.addSeparator();
    m.addItem ("Effects...", [this] { ctx.showEffects (ch); });
    m.addItem ("Reset channel", [this] { ctx.sampler().resetChannel (ch); });
    m.addItem ("Remove channel", [this] { auto& s = ctx.sampler(); juce::MessageManager::callAsync ([&s, c = ch] { s.removeChannel (c); }); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

// ------------------------------------------------------------------------------------------------
// Rack
// ------------------------------------------------------------------------------------------------

ChannelRack::ChannelRack (UiContext& c) : ctx (c)
{
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (10);
    content.onAdd = [this]
    {
        auto r = ctx.sampler().addChannel();
        if (r.failed()) ctx.setStatus (r.message()); else ctx.selectChannel (r.value);
    };
    addAndMakeVisible (viewport);
    ctx.sampler().addListener (this);
    rebuild();
}

ChannelRack::~ChannelRack() { ctx.sampler().removeListener (this); }

void ChannelRack::rebuild()
{
    const auto ids = ctx.sampler().channelIds();
    std::vector<int> current;
    for (auto& u : units) current.push_back (u->getChannel());
    if (current != ids)
    {
        units.clear();
        std::map<int, std::unique_ptr<ChannelOptions>> keep;
        for (int id : ids)
        {
            units.push_back (std::make_unique<ChannelUnit> (ctx, id));
            auto* u = units.back().get();
            u->onExpandChanged = [this, id, u]
            {
                if (u->isExpanded()) { options[id] = std::make_unique<ChannelOptions> (ctx, id); content.addAndMakeVisible (*options[id]); }
                else options.erase (id);
                layoutContent();
            };
            content.addAndMakeVisible (*u);
        }
        options.clear();
    }
    layoutContent();
}

void ChannelRack::layoutContent()
{
    const int w = juce::jmax (600, viewport.getWidth() - viewport.getScrollBarThickness() - 4);
    int y = 10;
    for (auto& u : units)
    {
        u->setBounds (10, y, w - 20, kUnitHeight);
        y += kUnitHeight;
        if (auto it = options.find (u->getChannel()); it != options.end())
        {
            it->second->setBounds (10, y - 2, w - 20, it->second->preferredHeight());
            y += it->second->preferredHeight() - 2;
        }
        y += 7;
    }
    content.addSlot = (int) units.size() < kMaxChannels ? juce::Rectangle<int> (10, y, w - 20, kUnitHeight) : juce::Rectangle<int>();
    y += (content.addSlot.isEmpty() ? 0 : kUnitHeight) + 10;
    content.setSize (w, y);
    content.repaint();
}

void ChannelRack::Content::paint (juce::Graphics& g)
{
    if (addSlot.isEmpty()) return;
    juce::Path p;
    p.addRoundedRectangle (addSlot.toFloat().reduced (1.0f), 4.0f);
    juce::Path dashed;
    const float dashes[] = { 6.0f, 4.0f };
    juce::PathStrokeType (1.5f).createDashedStroke (dashed, p, dashes, 2);
    g.setColour (highlight ? colours::amber : colours::line);
    g.fillPath (dashed);
    g.setColour (highlight ? colours::amber : colours::dim);
    g.setFont (Fonts::body (13.0f));
    g.drawText (highlight ? "Drop to load into a new channel" : "+ Add channel (up to 16 per instance)  or drop an instrument here",
                addSlot, juce::Justification::centred);
}

void ChannelRack::paint (juce::Graphics& g) { g.fillAll (juce::Colour (0xff1a1e22)); }
void ChannelRack::resized() { viewport.setBounds (getLocalBounds()); layoutContent(); }

void ChannelRack::refreshTelemetry() { for (auto& u : units) u->refreshTelemetry(); }

void ChannelRack::selectionChanged() { for (auto& u : units) u->repaint(); }

void ChannelRack::samplerEvent (const SamplerEvent& e)
{
    using T = SamplerEvent::Type;
    switch (e.type)
    {
        case T::channelCount:
        case T::sessionLoaded: rebuild(); break;
        case T::channelInfo:
            for (auto& u : units) if (u->getChannel() == e.id) u->refreshInfo();
            if (auto it = options.find (e.id); it != options.end()) it->second->refresh();
            break;
        case T::fxSendCount:
        case T::fxSendInfo:
            for (auto& u : units) if (u->getChannel() == e.id) u->refreshInfo();
            if (auto it = options.find (e.id); it != options.end()) { it->second->refresh(); layoutContent(); }
            break;
        case T::mapCount:
        case T::mapInfo:
        case T::chainCount:
            for (auto& [id, o] : options) o->refresh();
            layoutContent();
            break;
        default: break;
    }
}

} // namespace linus::ui

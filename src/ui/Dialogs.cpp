#include "ui/Dialogs.h"
#include "plugin/PluginProcessor.h"

namespace linus::ui
{

// ------------------------------------------------------------------------------------------------
// Overlay
// ------------------------------------------------------------------------------------------------

Overlay::Overlay (juce::String t, int w, int h) : title (std::move (t)), panelW (w), panelH (h)
{
    closeButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    closeButton.setTooltip ("Close (Esc)");
    closeButton.onClick = [this] { close(); };
    addAndMakeVisible (closeButton);
    setWantsKeyboardFocus (true);
}

juce::Rectangle<int> Overlay::panelBounds() const
{
    return getLocalBounds().withSizeKeepingCentre (juce::jmin (panelW, getWidth() - 40), juce::jmin (panelH, getHeight() - 40));
}

void Overlay::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xa0080a0c));
    auto p = panelBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (p.translated (0, 8).expanded (4), 10.0f);
    g.setColour (colours::panel);
    g.fillRoundedRectangle (p, 8.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (p, 8.0f, 1.0f);
    g.setColour (colours::text);
    g.setFont (Fonts::display (15.0f));
    g.drawText (title, p.toNearestInt().reduced (20, 0).withHeight (48), juce::Justification::centredLeft);
    g.setColour (juce::Colours::black);
    g.fillRect (p.getX(), p.getY() + 48, p.getWidth(), 1.0f);
}

void Overlay::resized()
{
    auto p = panelBounds();
    closeButton.setBounds (p.getRight() - 40, p.getY() + 10, 28, 28);
    layout (p.withTrimmedTop (49).reduced (20, 14));
}

void Overlay::mouseUp (const juce::MouseEvent& e)
{
    if (! panelBounds().contains (e.getPosition())) close();
}

bool Overlay::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { close(); return true; }
    return false;
}

void Overlay::close()
{
    if (onClose) juce::MessageManager::callAsync ([cb = onClose] { cb(); });
}

// ------------------------------------------------------------------------------------------------
// Load dialog
// ------------------------------------------------------------------------------------------------

LoadDialog::LoadDialog (UiContext& c, int channel)
    : Overlay (channel >= 0 ? "Load instrument into channel " + juce::String (channel + 1).paddedLeft ('0', 2) : juce::String ("Load instrument into a new channel"), 640, 520),
      ctx (c), ch (channel)
{
    const char* names[] = { "From file", "From library", "From favourites" };
    for (int i = 0; i < 3; ++i)
    {
        modeButtons[i].setButtonText (names[i]);
        modeButtons[i].setClickingTogglesState (false);
        modeButtons[i].setColour (juce::TextButton::buttonOnColourId, colours::unitHi);
        modeButtons[i].onClick = [this, i] { setMode (i); };
        addAndMakeVisible (modeButtons[i]);
    }
    path.setReadOnly (true);
    path.setTextToShowWhenEmpty ("No file chosen", colours::faint);
    path.setFont (Fonts::body (13.0f));
    browse.onClick = [this]
    {
        auto start = ctx.services().settings().getValue ("lastInstrumentFolder", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName());
        chooser = std::make_unique<juce::FileChooser> ("Choose an instrument", juce::File (start), FormatRegistry::instance().wildcard());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult() == juce::File()) return;
            ctx.services().settings().setValue ("lastInstrumentFolder", fc.getResult().getParentDirectory().getFullPathName());
            setFile (fc.getResult());
        });
    };
    instrumentBox.onChange = [this] { repaint(); };
    search.setTextToShowWhenEmpty ("Search the library", colours::faint);
    search.setFont (Fonts::body (13.0f));
    search.addListener (this);
    favLists.onChange = [this] { refreshList(); };
    list.setModel (this);
    list.setRowHeight (28);
    cancel.onClick = [this] { close(); };
    makePrimary (load);
    load.onClick = [this] { doLoad(); };
    for (auto* comp : std::initializer_list<juce::Component*> { &path, &browse, &instrumentBox, &search, &favLists, &list, &cancel, &load })
        addAndMakeVisible (comp);

    if (ctx.sampler().isChannel (ch))
    {
        auto info = ctx.sampler().getChannelInfo (ch);
        if (info.instrumentFile != juce::File()) setFile (info.instrumentFile);
        if (info.instrumentIndex < instrumentBox.getNumItems()) instrumentBox.setSelectedItemIndex (info.instrumentIndex);
    }
    setMode (ctx.services().library().instrumentCount() > 0 && file == juce::File() ? 1 : 0);
}

LoadDialog::~LoadDialog() { list.setModel (nullptr); }

void LoadDialog::setMode (int m)
{
    mode = m;
    for (int i = 0; i < 3; ++i) modeButtons[i].setToggleState (i == m, juce::dontSendNotification);
    path.setVisible (m == 0); browse.setVisible (m == 0); instrumentBox.setVisible (m == 0);
    search.setVisible (m == 1); favLists.setVisible (m == 2); list.setVisible (m != 0);
    if (m == 2)
    {
        favLists.clear (juce::dontSendNotification);
        auto& f = ctx.services().favourites();
        for (int i = 0; i < (int) f.lists().size(); ++i) favLists.addItem (f.lists()[(size_t) i].name, i + 1);
        if (favLists.getNumItems() > 0) favLists.setSelectedItemIndex (0, juce::dontSendNotification);
    }
    refreshList();
    resized();
    repaint();
}

void LoadDialog::setFile (const juce::File& f)
{
    file = f;
    path.setText (f.getFullPathName(), false);
    infos.clear();
    error.clear();
    instrumentBox.clear (juce::dontSendNotification);
    if (auto* l = FormatRegistry::instance().loaderFor (f))
    {
        if (l->listInstruments (f, infos, error))
            for (int i = 0; i < (int) infos.size(); ++i) instrumentBox.addItem (juce::String (i) + "  " + infos[(size_t) i].name, i + 1);
    }
    else error = "This file type isn't supported. Choose an .sfz or .sf2 file.";
    if (instrumentBox.getNumItems() > 0) instrumentBox.setSelectedItemIndex (0, juce::dontSendNotification);
    load.setEnabled (error.isEmpty() && ! infos.empty());
    repaint();
}

void LoadDialog::refreshList()
{
    rows.clear();
    if (mode == 1)
    {
        LibraryQuery q;
        q.name = search.getText().trim();
        for (auto& i : ctx.services().library().find ("/", q)) rows.push_back ({ i.name, i.file, i.index });
    }
    else if (mode == 2)
    {
        const int l = favLists.getSelectedId() - 1;
        auto& f = ctx.services().favourites();
        if (juce::isPositiveAndBelow (l, (int) f.lists().size()))
            for (auto& it : f.lists()[(size_t) l].items) rows.push_back ({ it.name, it.file, it.index });
    }
    list.updateContent();
    list.deselectAllRows();
    list.repaint();
    if (mode != 0) load.setEnabled (false);
}

int LoadDialog::getNumRows() { return (int) rows.size(); }

void LoadDialog::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row >= (int) rows.size()) return;
    auto& [name, f, idx] = rows[(size_t) row];
    if (selected) { g.setColour (colours::selected); g.fillRoundedRectangle (2, 1, (float) w - 4, (float) h - 2, 3.0f); }
    g.setColour (f.existsAsFile() ? colours::text : colours::red);
    g.setFont (Fonts::body (13.0f));
    g.drawText (name, 10, 0, w / 2, h, juce::Justification::centredLeft, true);
    g.setColour (colours::faint);
    g.setFont (Fonts::body (11.0f));
    g.drawText (f.getFileName() + (idx > 0 ? " #" + juce::String (idx) : juce::String()), w / 2, 0, w / 2 - 10, h, juce::Justification::centredRight, true);
}

void LoadDialog::selectedRowsChanged (int row)
{
    if (mode == 0) return;
    load.setEnabled (juce::isPositiveAndBelow (row, (int) rows.size()) && std::get<1> (rows[(size_t) row]).existsAsFile());
}

void LoadDialog::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    list.selectRow (row);
    doLoad();
}

void LoadDialog::textEditorTextChanged (juce::TextEditor&) { refreshList(); }

void LoadDialog::doLoad()
{
    if (mode == 0)
    {
        if (file == juce::File() || infos.empty()) return;
        ctx.loadIntoChannel (ch, file, juce::jmax (0, instrumentBox.getSelectedItemIndex()));
    }
    else
    {
        const int row = list.getSelectedRow();
        if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
        ctx.loadIntoChannel (ch, std::get<1> (rows[(size_t) row]), std::get<2> (rows[(size_t) row]));
    }
    close();
}

void LoadDialog::paint (juce::Graphics& g)
{
    Overlay::paint (g);
    if (mode != 0) return;
    auto r = infoArea;
    g.setFont (Fonts::body (12.5f));
    if (error.isNotEmpty())
    {
        g.setColour (colours::red);
        g.drawFittedText (error, r, juce::Justification::topLeft, 4);
        return;
    }
    const int idx = instrumentBox.getSelectedItemIndex();
    if (! juce::isPositiveAndBelow (idx, (int) infos.size())) return;
    auto& in = infos[(size_t) idx];
    auto keysText = [] (const std::bitset<128>& b)
    {
        int lo = -1, hi = -1;
        for (int k = 0; k < 128; ++k) if (b[(size_t) k]) { if (lo < 0) lo = k; hi = k; }
        return lo < 0 ? juce::String ("none") : juce::MidiMessage::getMidiNoteName (lo, true, true, 4) + " - " + juce::MidiMessage::getMidiNoteName (hi, true, true, 4);
    };
    std::vector<std::pair<juce::String, juce::String>> kv {
        { "Format", in.formatFamily + " " + in.formatVersion },
        { "Name", in.name },
        { "Product", in.product.isNotEmpty() ? in.product : juce::String ("-") },
        { "Key range", keysText (in.keyBindings) },
        { "Keyswitches", in.keyswitchBindings.any() ? keysText (in.keyswitchBindings) : juce::String ("none") },
        { "File size", juce::File::descriptionOfSizeInBytes (file.getSize()) } };
    for (auto& [k, v] : kv)
    {
        auto line = r.removeFromTop (22);
        g.setColour (colours::dim);
        g.drawText (k, line.removeFromLeft (110), juce::Justification::left);
        g.setColour (colours::text);
        g.drawText (v, line, juce::Justification::left, true);
    }
    g.setColour (colours::faint);
    g.drawFittedText ("Loading runs in the background: other channels keep playing.", r.withTrimmedTop (8), juce::Justification::topLeft, 2);
}

void LoadDialog::layout (juce::Rectangle<int> r)
{
    auto modes = r.removeFromTop (32);
    for (int i = 0; i < 3; ++i) { modeButtons[i].setBounds (modes.removeFromLeft (130)); modes.removeFromLeft (8); }
    r.removeFromTop (14);
    auto footer = r.removeFromBottom (32);
    load.setBounds (footer.removeFromRight (90));
    footer.removeFromRight (8);
    cancel.setBounds (footer.removeFromRight (90));
    r.removeFromBottom (12);
    if (mode == 0)
    {
        auto row = r.removeFromTop (32);
        browse.setBounds (row.removeFromRight (100));
        row.removeFromRight (8);
        path.setBounds (row);
        r.removeFromTop (12);
        instrumentBox.setBounds (r.removeFromTop (30));
        r.removeFromTop (16);
        infoArea = r;
    }
    else
    {
        auto top = r.removeFromTop (32);
        search.setBounds (top);
        favLists.setBounds (top);
        r.removeFromTop (10);
        list.setBounds (r);
    }
}

// ------------------------------------------------------------------------------------------------
// Effects dialog
// ------------------------------------------------------------------------------------------------

struct EffectsDialog::EffectBlock final : public juce::Component
{
    static constexpr int knobW = 58, knobH = 60, choiceW = 104, choiceH = 38, gap = 6, header = 30;

    EffectBlock (UiContext& c, int chain, int pos, int effectId) : ctx (c), chainId (chain), position (pos), id (effectId)
    {
        auto* fx = ctx.sampler().getEffect (id);
        for (int p = 0; fx != nullptr && p < fx->numParams(); ++p)
        {
            auto& prm = fx->param (p);
            if (prm.isChoice())
            {
                auto* cc = choices.add (new ChoiceControl (prm.name));
                cc->box.addItemList (prm.choices, 1);
                cc->box.setSelectedItemIndex (prm.getIndex(), juce::dontSendNotification);
                cc->box.onChange = [this, p, cc] { ctx.sampler().setEffectParam (id, p, (float) cc->box.getSelectedItemIndex()); };
                addAndMakeVisible (cc);
                continue;
            }
            auto* k = knobs.add (new LabelledKnob (prm.name));
            k->knob.setRange (prm.minValue, prm.maxValue, 0.0);
            if (prm.skew != 1.0f) k->knob.setSkewFactor (prm.skew);
            k->knob.setValue (prm.get(), juce::dontSendNotification);
            k->knob.setDoubleClickReturnValue (true, prm.defaultValue);
            k->knob.setPopupDisplayEnabled (true, true, nullptr);
            k->knob.textFromValueFunction = [u = prm.unit] (double v)
            {
                const auto num = std::abs (v) >= 1000.0 && u == "Hz" ? juce::String (v / 1000.0, 2) + " k" : juce::String (v, std::abs (v) < 10 ? 2 : 0) + " ";
                return (num + u).trim();
            };
            k->knob.onValueChange = [this, p, k] { ctx.sampler().setEffectParam (id, p, (float) k->knob.getValue()); };
            addAndMakeVisible (k);
        }
        bypass.setClickingTogglesState (true);
        bypass.setToggleState (fx != nullptr && ! fx->bypass.load(), juce::dontSendNotification);
        bypass.setColour (juce::TextButton::buttonOnColourId, colours::teal);
        bypass.setTooltip ("On / bypass");
        bypass.onClick = [this] { if (auto* f = ctx.sampler().getEffect (id)) f->bypass.store (! bypass.getToggleState()); };
        remove.setTooltip ("Remove effect from the chain");
        remove.onClick = [this]
        {
            auto& s = ctx.sampler();
            juce::MessageManager::callAsync ([&s, c = chainId, p = position, i = id] { s.removeChainEffect (c, p); s.destroyEffect (i); });
        };
        addAndMakeVisible (bypass);
        addAndMakeVisible (remove);
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (colours::unit);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 4.0f, 1.0f);
        g.setColour (colours::text);
        g.setFont (Fonts::semibold (13.0f));
        if (auto* fx = ctx.sampler().getEffect (id)) g.drawText (fx->getType(), 12, 6, getWidth() - 70, 20, juce::Justification::left);
    }
    /** Height needed to show every control at this width: selectors wrap in rows, then a grid of knobs. */
    int heightForWidth (int width) const
    {
        const int inner = juce::jmax (1, width - 16);
        const int perChoiceRow = juce::jmax (1, (inner + gap) / (choiceW + gap));
        const int perKnobRow = juce::jmax (1, inner / knobW);
        const int choiceRows = (choices.size() + perChoiceRow - 1) / perChoiceRow;
        const int knobRows = (knobs.size() + perKnobRow - 1) / perKnobRow;
        return header + choiceRows * (choiceH + gap) + knobRows * knobH + 10;
    }
    void resized() override
    {
        remove.setBounds (getWidth() - 30, 6, 22, 20);
        bypass.setBounds (getWidth() - 56, 6, 22, 20);
        auto r = getLocalBounds().reduced (8, 0).withTrimmedTop (header);
        const int perChoiceRow = juce::jmax (1, (r.getWidth() + gap) / (choiceW + gap));
        for (int i = 0; i < choices.size(); ++i)
        {
            const int row = i / perChoiceRow, col = i % perChoiceRow;
            choices[i]->setBounds (r.getX() + col * (choiceW + gap), r.getY() + row * (choiceH + gap), choiceW, choiceH);
        }
        if (! choices.isEmpty()) r.removeFromTop (((choices.size() + perChoiceRow - 1) / perChoiceRow) * (choiceH + gap));
        const int perKnobRow = juce::jmax (1, r.getWidth() / knobW);
        for (int i = 0; i < knobs.size(); ++i)
            knobs[i]->setBounds (r.getX() + (i % perKnobRow) * knobW, r.getY() + (i / perKnobRow) * knobH, knobW, knobH - 4);
    }
    UiContext& ctx;
    int chainId, position, id;
    juce::OwnedArray<LabelledKnob> knobs;
    juce::OwnedArray<ChoiceControl> choices;
    juce::TextButton bypass { "" }, remove { "x" };
};

struct EffectsDialog::ChainView final : public juce::Component
{
    ChainView (UiContext& c, int chain) : ctx (c), id (chain)
    {
        fillBusCombo (bus);
        bus.setSelectedId (ctx.sampler().chainOutputBus (id) + 1, juce::dontSendNotification);
        bus.onChange = [this] { ctx.sampler().setChainOutputBus (id, bus.getSelectedId() - 1); };
        bus.setTooltip ("Where this chain's output goes");
        insert.onClick = [this]
        {
            // Sections: Reverb (R3 Verb first), Delay (Groove Delay first), Modulation, Dynamics, EQ.
            juce::PopupMenu m;
            auto types = EffectFactory::availableTypes();
            types.removeString (EffectFactory::mainReverb);
            types.removeString (EffectFactory::mainDelay);
            types.insert (0, EffectFactory::mainDelay);
            types.insert (0, EffectFactory::mainReverb);
            for (auto* section : { "Reverb", "Delay", "Modulation", "Dynamics", "EQ" })
            {
                m.addSectionHeader (section);
                for (auto& t : types)
                    if (EffectFactory::categoryFor (t) == section)
                        m.addItem (t + "  (" + EffectFactory::descriptionFor (t) + ")", [this, t]
                        {
                            auto r = ctx.sampler().createEffect (t);
                            if (r.ok() && ctx.sampler().appendChainEffect (id, r.value).failed()) { ctx.sampler().destroyEffect (r.value); ctx.setStatus ("This chain is full (4 effects)"); }
                        });
            }
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&insert));
        };
        removeChain.onClick = [this] { auto& s = ctx.sampler(); juce::MessageManager::callAsync ([&s, i = id] { s.removeChain (i); }); };
        addAndMakeVisible (bus);
        addAndMakeVisible (insert);
        addAndMakeVisible (removeChain);
        const auto fx = ctx.sampler().chainEffects (id);
        for (int p = 0; p < (int) fx.size(); ++p)
            if (fx[(size_t) p] >= 0) { blocks.add (new EffectBlock (ctx, id, p, fx[(size_t) p])); addAndMakeVisible (blocks.getLast()); }
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (colours::panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 6.0f, 1.0f);
        g.setColour (colours::text);
        g.setFont (Fonts::semibold (13.0f));
        g.drawText ("Chain " + juce::String (id + 1), 12, 8, 80, 24, juce::Justification::left);
        g.setColour (colours::dim);
        g.setFont (Fonts::body (11.5f));
        g.drawText ("output", 80, 8, 50, 24, juce::Justification::left);
        if (blocks.isEmpty())
            g.drawText ("Empty chain: insert an effect, then point a send at it.", 12, 44, getWidth() - 24, 60, juce::Justification::centred);
        for (int i = 1; i < blocks.size(); ++i)
        {
            g.setColour (colours::faint);
            g.drawText (">", blocks[i]->getX() - 12, blocks[i]->getY(), 12, blocks[i]->getHeight(), juce::Justification::centred);
        }
    }
    int blockWidth (int width) const
    {
        const int n = juce::jmax (1, blocks.size());
        return (width - 24 - (n - 1) * 14) / n;
    }
    /** Tall enough for the effect with the most controls (they wrap into rows in narrow blocks). */
    int preferredHeight (int width) const
    {
        int h = 90;
        for (auto* b : blocks) h = juce::jmax (h, b->heightForWidth (blockWidth (width)));
        return juce::jmax (150, h + 56);
    }
    void resized() override
    {
        bus.setBounds (126, 8, 90, 24);
        removeChain.setBounds (getWidth() - 100, 8, 88, 24);
        insert.setBounds (getWidth() - 220, 8, 112, 24);
        auto r = getLocalBounds().reduced (12).withTrimmedTop (32);
        const int w = blockWidth (getWidth());
        for (auto* b : blocks) { b->setBounds (r.removeFromLeft (w)); r.removeFromLeft (14); }
    }
    UiContext& ctx;
    int id;
    juce::ComboBox bus;
    juce::TextButton insert { "+ Insert effect" }, removeChain { "Remove chain" };
    juce::OwnedArray<EffectBlock> blocks;
};

struct EffectsDialog::SendView final : public juce::Component
{
    SendView (UiContext& c, int channel, int send) : ctx (c), ch (channel), id (send)
    {
        level.setSliderStyle (juce::Slider::LinearHorizontal);
        level.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        level.setRange (0.0, 1.0, 0.001);
        level.onValueChange = [this] { ctx.sampler().setFxSendLevel (ch, id, (float) level.getValue()); repaint(); };
        dest.onChange = [this]
        {
            const int sel = dest.getSelectedId();
            if (sel >= 1000) ctx.sampler().setFxSendEffect (ch, id, (sel - 1000) / 10, (sel - 1000) % 10);
            else { ctx.sampler().removeFxSendEffect (ch, id); ctx.sampler().setFxSendOutputBus (ch, id, sel == 100 ? -1 : sel - 1); }
        };
        for (int cc = 0; cc < 128; ++cc) controller.addItem ("MIDI CC " + juce::String (cc), cc + 1);
        controller.onChange = [this] { ctx.sampler().setFxSendController (ch, id, controller.getSelectedId() - 1); };
        addAndMakeVisible (level);
        addAndMakeVisible (dest);
        addAndMakeVisible (controller);
        refresh();
    }
    void refresh()
    {
        auto f = ctx.sampler().getFxSendInfo (ch, id);
        info = f;
        if (! level.isMouseButtonDown()) level.setValue (f.level, juce::dontSendNotification);
        controller.setSelectedId (f.controller + 1, juce::dontSendNotification);
        dest.clear (juce::dontSendNotification);
        dest.addItem ("Last aux output", 100);
        dest.addItem ("Main output", 1);
        for (int b = 1; b < kNumOutputBuses; ++b) dest.addItem ("Aux " + juce::String (b), b + 1);
        for (int c : ctx.sampler().chainIds())
            for (int p = 0; p < kMaxChainSlots; ++p) dest.addItem ("Chain " + juce::String (c + 1) + ", position " + juce::String (p + 1), 1000 + c * 10 + p);
        dest.setSelectedId (f.chain >= 0 ? 1000 + f.chain * 10 + f.chainPosition : (f.outputBus < 0 ? 100 : f.outputBus + 1), juce::dontSendNotification);
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (colours::unit);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 4.0f, 1.0f);
        g.setColour (colours::text);
        g.setFont (Fonts::semibold (13.0f));
        g.drawText (info.name, 12, 6, getWidth() - 24, 20, juce::Justification::left);
        g.setColour (colours::dim);
        g.setFont (Fonts::body (11.0f));
        g.drawText ("Level " + juce::String (level.getValue(), 2), 12, getHeight() - 22, 100, 16, juce::Justification::left);
    }
    void resized() override
    {
        controller.setBounds (getWidth() - 132, 6, 120, 22);
        level.setBounds (12, 30, getWidth() - 24, 20);
        dest.setBounds (getWidth() - 200, getHeight() - 28, 188, 22);
    }
    UiContext& ctx;
    int ch, id;
    FxSendInfo info;
    juce::Slider level;
    juce::ComboBox dest, controller;
};

EffectsDialog::EffectsDialog (UiContext& c, int channel) : Overlay ("Effects", 1100, 560), ctx (c), ch (channel)
{
    addChain.onClick = [this] { auto r = ctx.sampler().addChain (0); if (r.failed()) ctx.setStatus (r.message()); };
    addSend.onClick = [this]
    {
        if (! ctx.sampler().isChannel (ch)) return;
        const auto existing = ctx.sampler().fxSendIds (ch);
        auto r = ctx.sampler().createFxSend (ch, existing.empty() ? 91 : 93, existing.empty() ? "Reverb send" : "Chorus send");
        if (r.failed()) ctx.setStatus (r.message());
    };
    chainViewport.setViewedComponent (&chainContent, false);
    chainViewport.setScrollBarsShown (true, false);
    addAndMakeVisible (addChain);
    addAndMakeVisible (addSend);
    addAndMakeVisible (chainViewport);
    ctx.sampler().addListener (this);
    rebuild();
}

EffectsDialog::~EffectsDialog() { ctx.sampler().removeListener (this); }

void EffectsDialog::rebuild()
{
    chains.clear();
    for (int c : ctx.sampler().chainIds())
    {
        chains.push_back (std::make_unique<ChainView> (ctx, c));
        chainContent.addAndMakeVisible (*chains.back());
    }
    sends.clear();
    if (ctx.sampler().isChannel (ch))
        for (int s : ctx.sampler().fxSendIds (ch))
        {
            sends.push_back (std::make_unique<SendView> (ctx, ch, s));
            addAndMakeVisible (*sends.back());
        }
    resized();
    repaint();
}

void EffectsDialog::samplerEvent (const SamplerEvent& e)
{
    using T = SamplerEvent::Type;
    if (e.type == T::chainCount || e.type == T::chainInfo || e.type == T::fxSendCount || e.type == T::effectInstanceCount || e.type == T::channelCount)
        rebuild();
    else if (e.type == T::fxSendInfo)
        for (auto& s : sends) s->refresh();
}

void EffectsDialog::paint (juce::Graphics& g)
{
    Overlay::paint (g);
    g.setColour (colours::text);
    g.setFont (Fonts::semibold (13.5f));
    const auto info = ctx.sampler().getChannelInfo (ch);
    g.drawText ("Sends on channel " + juce::String (ch + 1).paddedLeft ('0', 2) + (info.instrumentName.isNotEmpty() ? "  " + info.instrumentName : juce::String()),
                sendArea.withHeight (24), juce::Justification::left, true);
    g.drawText ("Send effect chains", chainArea.withHeight (24), juce::Justification::left);
    g.setColour (colours::faint);
    g.setFont (Fonts::body (11.5f));
    g.drawFittedText ("Each send's level follows its MIDI controller, so a sequencer can ride reverb and chorus. "
                      "Send to a chain below, or to an aux output and use your DAW's effects.",
                      sendArea.withTop (sendArea.getBottom() - 70), juce::Justification::topLeft, 4);
    g.drawText ("Effects in a chain run in order; chains run side by side.", chainArea.withHeight (24).withTrimmedLeft (150), juce::Justification::left);
    if (sends.empty())
        g.drawFittedText ("No sends on this channel yet.", sendArea.withTrimmedTop (36).withHeight (40), juce::Justification::topLeft, 2);
}

void EffectsDialog::layout (juce::Rectangle<int> r)
{
    sendArea = r.removeFromLeft (340);
    r.removeFromLeft (20);
    chainArea = r;
    auto s = sendArea.withTrimmedTop (32);
    for (auto& v : sends) { v->setBounds (s.removeFromTop (90)); s.removeFromTop (10); }
    addSend.setBounds (s.removeFromTop (28).withWidth (110));
    auto c = chainArea.withTrimmedTop (32);
    addChain.setBounds (c.removeFromBottom (28).withWidth (110));
    c.removeFromBottom (10);
    chainViewport.setBounds (c);
    int y = 0;
    const int w = c.getWidth() - 12;
    for (auto& v : chains) { const int h = v->preferredHeight (w); v->setBounds (0, y, w, h); y += h + 12; }
    chainContent.setSize (w, juce::jmax (y, 10));
}

// ------------------------------------------------------------------------------------------------
// Settings
// ------------------------------------------------------------------------------------------------

SettingsDialog::SettingsDialog (UiContext& c) : Overlay ("Settings", 640, 560), ctx (c)
{
    auto setup = [] (juce::Slider& s, double lo, double hi, double v)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 24);
        s.setRange (lo, hi, 1.0);
        s.setValue (v, juce::dontSendNotification);
    };
    setup (voices, 1, kMaxVoiceLimit, ctx.sampler().voiceLimit());
    setup (streams, 0, kStreamPoolSize, ctx.sampler().streamLimit());
    setup (bend, 1, 24, ctx.sampler().getEngine().pitchBendRange.load());
    voices.onValueChange = [this] { ctx.sampler().setVoiceLimit ((int) voices.getValue()); };
    streams.onValueChange = [this] { ctx.sampler().setStreamLimit ((int) streams.getValue()); };
    bend.onValueChange = [this] { ctx.sampler().getEngine().pitchBendRange.store ((int) bend.getValue()); };
    cubic.setToggleState (ctx.sampler().getEngine().cubicInterpolation.load(), juce::dontSendNotification);
    cubic.onClick = [this] { ctx.sampler().getEngine().cubicInterpolation.store (cubic.getToggleState()); };
    lscp.setToggleState (ctx.processor().isLscpServerRunning(), juce::dontSendNotification);
    port.setText (juce::String ((int) ctx.processor().uiState.getProperty ("lscpPort", LscpServer::kDefaultPort)), false);
    port.setInputRestrictions (5, "0123456789");
    lscp.onClick = [this]
    {
        const bool ok = ctx.processor().setLscpServerEnabled (lscp.getToggleState(), port.getText().getIntValue());
        if (! ok) { lscp.setToggleState (false, juce::dontSendNotification); ctx.setStatus ("Couldn't start the LSCP server on that port"); }
        repaint();
    };
    demoButton.onClick = [this] { demo::install (demo::defaultFolder(), true); ctx.setStatus ("Demo instruments reinstalled in " + demo::defaultFolder().getFullPathName()); };
    dataButton.onClick = [] { AppServices::dataFolder().revealToUser(); };
    for (auto* comp : std::initializer_list<juce::Component*> { &voices, &streams, &bend, &cubic, &demoButton, &dataButton }) addAndMakeVisible (comp);
    if (LinusSamplerProcessor::lscpServerAvailable)   // builds without the server don't show its settings
        for (auto* comp : std::initializer_list<juce::Component*> { &lscp, &port }) addAndMakeVisible (comp);
}

void SettingsDialog::paint (juce::Graphics& g)
{
    Overlay::paint (g);
    auto r = textArea;
    g.setFont (Fonts::body (12.5f));
    auto label = [&] (const juce::String& t, int y) { g.setColour (colours::dim); g.drawText (t, r.getX(), y, 200, 24, juce::Justification::left); };
    label ("Voice limit", voices.getY());
    label ("Disk stream limit", streams.getY());
    label ("Pitch bend range (semitones)", bend.getY());
    if (LinusSamplerProcessor::lscpServerAvailable) label ("Port", port.getY());
    g.setColour (colours::faint);
    g.setFont (Fonts::body (11.5f));
    g.drawFittedText ("When notes go over the voice limit, the oldest voices fade out. Raise the stream limit together with the voice limit "
                      "for large streamed libraries; every stream uses a 128 KB buffer.",
                      r.getX(), streams.getBottom() + 4, r.getWidth(), 34, juce::Justification::topLeft, 3);
    if (LinusSamplerProcessor::lscpServerAvailable)
        g.drawFittedText ("LSCP has no password: only programs on this computer can connect (127.0.0.1), and only while this is on.",
                          r.getX(), port.getBottom() + 4, r.getWidth(), 34, juce::Justification::topLeft, 3);
    g.setColour (colours::dim);
    g.drawFittedText ("Linus Sampler " JucePlugin_VersionString " - clean-room sampler inspired by LinuxSampler's feature set, not affiliated with it. "
                      "Built with JUCE. VST is a trademark of Steinberg Media Technologies GmbH.",
                      r.getX(), r.getBottom() - 40, r.getWidth(), 40, juce::Justification::bottomLeft, 3);
}

void SettingsDialog::layout (juce::Rectangle<int> r)
{
    textArea = r;
    auto row = [&] (juce::Component& c, int h = 28) { auto x = r.removeFromTop (h); c.setBounds (x.withTrimmedLeft (220)); r.removeFromTop (8); };
    row (voices);
    row (streams);
    r.removeFromTop (34);
    row (bend);
    cubic.setBounds (r.removeFromTop (26)); r.removeFromTop (16);
    if (LinusSamplerProcessor::lscpServerAvailable)
    {
        lscp.setBounds (r.removeFromTop (26)); r.removeFromTop (6);
        auto p = r.removeFromTop (28); port.setBounds (p.withTrimmedLeft (220).withWidth (90)); r.removeFromTop (44);
    }
    auto b = r.removeFromTop (30);
    demoButton.setBounds (b.removeFromLeft (220));
    b.removeFromLeft (10);
    dataButton.setBounds (b.removeFromLeft (160));
}

// ------------------------------------------------------------------------------------------------
// Console
// ------------------------------------------------------------------------------------------------

ConsolePanel::ConsolePanel (UiContext& c) : ctx (c), interpreter (c.sampler())
{
    log.setMultiLine (true);
    log.setReadOnly (true);
    log.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::plain)));
    log.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff14181b));
    input.setTextToShowWhenEmpty ("Type an LSCP command, e.g. GET CHANNEL INFO 0, and press Enter", colours::faint);
    input.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::plain)));
    input.onReturnKey = [this]
    {
        const auto cmd = input.getText().trim();
        if (cmd.isEmpty()) return;
        transcript << "> " << cmd << "\n" << interpreter.execute (cmd).replace ("\r\n", "\n");
        input.clear();
        refresh();
    };
    addAndMakeVisible (log);
    addAndMakeVisible (input);
    ctx.sampler().addListener (this);
    refresh();
}

ConsolePanel::~ConsolePanel() { ctx.sampler().removeListener (this); }

void ConsolePanel::samplerEvent (const SamplerEvent& e) { if (e.type == SamplerEvent::Type::log) refresh(); }

void ConsolePanel::refresh()
{
    juce::String text;
    for (auto& l : ctx.sampler().logLines())
        text << l.time.formatted ("%H:%M:%S ") << (l.level == LogLine::Level::error ? "ERROR " : l.level == LogLine::Level::warning ? "WARN  " : "      ") << l.text << "\n";
    text << transcript;
    log.setText (text, false);
    log.moveCaretToEnd();
}

void ConsolePanel::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    g.setColour (juce::Colours::black);
    g.fillRect (getLocalBounds().removeFromTop (1));
}

void ConsolePanel::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    input.setBounds (r.removeFromBottom (28));
    r.removeFromBottom (6);
    log.setBounds (r);
}

} // namespace linus::ui

#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"
#include "session/Session.h"

#if JucePlugin_Build_Standalone
 #include <juce_audio_utils/juce_audio_utils.h>
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

namespace linus
{

using namespace ui;

static juce::PopupMenu::Item withShortcut (juce::PopupMenu::Item item, const char* shortcut)
{
    item.shortcutKeyDescription = shortcut;
    return item;
}

LinusSamplerEditor::LinusSamplerEditor (LinusSamplerProcessor& p)
    : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);
    juce::LookAndFeel::setDefaultLookAndFeel (&lnf);

    header = std::make_unique<HeaderBar> (*this);
    header->onOpenSession = [this] { openSession(); };
    header->onSaveSession = [this] { saveSession (false); };
    browser = std::make_unique<Browser> (*this);
    rack = std::make_unique<ChannelRack> (*this);
    keyboard = std::make_unique<KeyboardPanel> (*this);
    console = std::make_unique<ConsolePanel> (*this);

    auto& ui = proc.uiState;
    selected = ui.getProperty ("selectedChannel", 0);
    browserVisible = ui.getProperty ("browserVisible", true);
    consoleVisible = ui.getProperty ("consoleVisible", false);
    keyboardVisible = ui.getProperty ("keyboardVisible", true);
    if (! sampler().isChannel (selected) && ! sampler().channelIds().empty()) selected = sampler().channelIds().front();

    addAndMakeVisible (menuBar);
    addAndMakeVisible (*header);
    addChildComponent (*browser);
    addAndMakeVisible (*rack);
    addChildComponent (*keyboard);
    addChildComponent (*console);
    browser->setVisible (browserVisible);
    keyboard->setVisible (keyboardVisible);
    console->setVisible (consoleVisible);

    sampler().addListener (this);

    setResizable (true, true);
    setResizeLimits (980, 620, 3000, 2000);
    const int w = ui.getProperty ("editorWidth", 1280), h = ui.getProperty ("editorHeight", 820);
    setSize (w, h);
    setWantsKeyboardFocus (true);
    startTimerHz (30);

    // First run: install the generated demo instruments, add them to the library and favourites,
    // and give a brand-new instance something to play.
    services().ensureDemoContent ([safe = juce::Component::SafePointer<LinusSamplerEditor> (this)] (juce::File folder)
    {
        if (safe == nullptr) return;
        auto& self = *safe;
        if (! (bool) self.proc.uiState.getProperty ("initialised", false))
        {
            self.proc.uiState.setProperty ("initialised", true, nullptr);
            const auto ids = self.sampler().channelIds();
            if (ids.size() == 1 && self.sampler().getChannelInfo (ids[0]).instrumentFile == juce::File())
            {
                self.loadIntoChannel (ids[0], demo::keysFile (folder), 0);
                self.setStatus ("Loaded Linus Demo Keys. Play the keyboard below, or load your own instruments.");
            }
        }
    });
}

LinusSamplerEditor::~LinusSamplerEditor()
{
    proc.uiState.setProperty ("editorWidth", getWidth(), nullptr);
    proc.uiState.setProperty ("editorHeight", getHeight(), nullptr);
    sampler().removeListener (this);
    overlay.reset();
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

Sampler& LinusSamplerEditor::sampler() { return proc.getSampler(); }

bool LinusSamplerEditor::isStandalone() const { return proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone; }

// ------------------------------------------------------------------------------------------------
// Layout
// ------------------------------------------------------------------------------------------------

void LinusSamplerEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::window);
    g.setColour (juce::Colour (0xff171b1f));
    g.fillRect (statusBar);
    g.setColour (juce::Colours::black);
    g.fillRect (statusBar.withHeight (1));
    g.setFont (Fonts::body (11.0f));
    auto r = statusBar.reduced (14, 0);
    g.setColour (colours::faint);
    const auto sr = sampler().getEngine().getSampleRate();
    juce::String left = juce::String (sr / 1000.0, 1) + " kHz";
    if (isStandalone()) left = "Standalone  " + left; else left = juce::String (proc.getWrapperTypeDescription (proc.wrapperType)) + "  " + left;
    g.drawText (left, r.removeFromLeft (200), juce::Justification::centredLeft);
    auto& e = sampler().getEngine();
    g.drawText ("Peak voices " + juce::String (e.peakVoices.load()) + "   Stolen " + juce::String ((juce::int64) e.voicesStolen.load())
                + "   Disk underruns " + juce::String ((juce::int64) e.streamer().underruns.load()),
                r.removeFromRight (380), juce::Justification::centredRight);
    g.setColour (colours::dim);
    g.drawText (statusText, r, juce::Justification::centredLeft, true);
}

void LinusSamplerEditor::resized()
{
    auto r = getLocalBounds();
    menuBar.setBounds (r.removeFromTop (28));
    header->setBounds (r.removeFromTop (66));
    statusBar = r.removeFromBottom (24);
    if (keyboardVisible) keyboard->setBounds (r.removeFromBottom (118));
    if (consoleVisible) console->setBounds (r.removeFromBottom (170));
    if (browserVisible) browser->setBounds (r.removeFromLeft (juce::jlimit (260, 360, getWidth() / 4)));
    rack->setBounds (r);
    if (overlay != nullptr) overlay->setBounds (getLocalBounds());
}

void LinusSamplerEditor::setBrowserVisible (bool v) { browserVisible = v; browser->setVisible (v); proc.uiState.setProperty ("browserVisible", v, nullptr); resized(); }
void LinusSamplerEditor::setConsoleVisible (bool v) { consoleVisible = v; console->setVisible (v); proc.uiState.setProperty ("consoleVisible", v, nullptr); resized(); }
void LinusSamplerEditor::setKeyboardVisible (bool v) { keyboardVisible = v; keyboard->setVisible (v); proc.uiState.setProperty ("keyboardVisible", v, nullptr); resized(); }

// ------------------------------------------------------------------------------------------------
// UiContext
// ------------------------------------------------------------------------------------------------

void LinusSamplerEditor::selectChannel (int ch)
{
    if (ch == selected) return;
    selected = ch;
    proc.uiState.setProperty ("selectedChannel", ch, nullptr);
    rack->selectionChanged();
    keyboard->refresh();
    keyboard->repaint();
}

void LinusSamplerEditor::loadIntoChannel (int ch, const juce::File& file, int index)
{
    if (! sampler().isChannel (ch))
    {
        auto r = sampler().addChannel();
        if (r.failed()) { setStatus (r.message()); return; }
        ch = r.value;
    }
    selectChannel (ch);
    auto r = sampler().loadInstrument (ch, file, index, false);
    setStatus (r.failed() ? juce::String (r.message()) : "Loading " + file.getFileName() + " into channel " + juce::String (ch + 1) + "...");
}

void LinusSamplerEditor::showOverlay (std::unique_ptr<Overlay> o)
{
    overlay = std::move (o);
    overlay->onClose = [this] { overlay.reset(); grabKeyboardFocus(); };
    addAndMakeVisible (*overlay);
    overlay->setBounds (getLocalBounds());
    overlay->grabKeyboardFocus();
}

void LinusSamplerEditor::showLoadDialog (int ch) { showOverlay (std::make_unique<LoadDialog> (*this, ch)); }
void LinusSamplerEditor::showEffects (int ch) { showOverlay (std::make_unique<EffectsDialog> (*this, ch)); }
void LinusSamplerEditor::showMasterEq() { showOverlay (std::make_unique<MasterEqDialog> (*this)); }
void LinusSamplerEditor::showLibraryBrowser (int page) { showOverlay (std::make_unique<LibraryBrowserDialog> (*this, page)); }
void LinusSamplerEditor::showSettings() { showOverlay (std::make_unique<SettingsDialog> (*this)); }

void LinusSamplerEditor::showOverlayForTesting (int which)
{
    if (which == 0) showLoadDialog (selected);
    else if (which == 1) showEffects (selected);
    else if (which == 2) showSettings();
    else if (which == 3) showMasterEq();
    else if (which == 5) showLibraryBrowser (LibraryBrowserDialog::browsePage);
    else if (which == 6) showLibraryBrowser (LibraryBrowserDialog::importPage);
    else overlay.reset();
}

void LinusSamplerEditor::addSendChain (const juce::String& effectType, int cc, const juce::String& sendName, float level)
{
    auto chain = sampler().addChain (0);
    if (chain.failed()) { setStatus (chain.message()); return; }
    auto fx = sampler().createEffect (effectType);
    if (fx.ok()) sampler().appendChainEffect (chain.value, fx.value);
    auto send = sampler().createFxSend (selected, cc, sendName);
    if (send.ok()) { sampler().setFxSendEffect (selected, send.value, chain.value, 0); sampler().setFxSendLevel (selected, send.value, level); }
    setStatus (effectType + " added: MIDI CC " + juce::String (cc) + " controls the send level");
}

void LinusSamplerEditor::setStatus (const juce::String& text)
{
    statusText = text;
    statusTime = juce::Time::getMillisecondCounterHiRes();
    repaint (statusBar);
}

// ------------------------------------------------------------------------------------------------
// Timer + events
// ------------------------------------------------------------------------------------------------

void LinusSamplerEditor::timerCallback()
{
    header->refresh();
    rack->refreshTelemetry();
    if (keyboardVisible) keyboard->refresh();
    static int counter = 0;
    if (++counter % 15 == 0) repaint (statusBar);
}

void LinusSamplerEditor::samplerEvent (const SamplerEvent& e)
{
    if (e.type == SamplerEvent::Type::channelCount || e.type == SamplerEvent::Type::sessionLoaded)
    {
        const auto ids = sampler().channelIds();
        if (! sampler().isChannel (selected) && ! ids.empty()) selectChannel (ids.back());
    }
    if (e.type == SamplerEvent::Type::log)
    {
        auto lines = sampler().logLines();
        if (! lines.empty()) setStatus (lines.back().text);
    }
}

// ------------------------------------------------------------------------------------------------
// Sessions
// ------------------------------------------------------------------------------------------------

void LinusSamplerEditor::newSession()
{
    sampler().clearAll();
    sampler().addChannel();
    sessionFile = juce::File();
    setStatus ("New session");
}

void LinusSamplerEditor::openSession()
{
    auto start = services().settings().getValue ("lastSessionFolder", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getFullPathName());
    chooser = std::make_unique<juce::FileChooser> ("Open session", juce::File (start), "*.lsession;*.lscp");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f == juce::File()) return;
        services().settings().setValue ("lastSessionFolder", f.getParentDirectory().getFullPathName());
        if (f.hasFileExtension ("lscp"))
        {
            sampler().clearAll();
            LscpInterpreter lscp (sampler());
            juce::StringArray errors;
            const int failed = lscp.runScript (f.loadFileAsString(), errors);
            for (auto& e : errors) sampler().log (LogLine::Level::warning, f.getFileName() + " " + e);
            setStatus ("Imported " + f.getFileName() + (failed > 0 ? " with " + juce::String (failed) + " error(s) (see console)" : juce::String()));
            if (sampler().channelIds().empty()) sampler().addChannel();
            return;
        }
        juce::String error;
        auto extra = session::loadFromFile (sampler(), f, error);
        if (error.isNotEmpty()) { setStatus (error); return; }
        sessionFile = f;
        setStatus ("Opened " + f.getFileName());
    });
}

void LinusSamplerEditor::saveSession (bool saveAs)
{
    if (! saveAs && sessionFile != juce::File())
    {
        setStatus (session::saveToFile (sampler(), sessionFile, proc.uiState) ? "Saved " + sessionFile.getFileName() : "Couldn't save " + sessionFile.getFullPathName());
        return;
    }
    auto start = services().settings().getValue ("lastSessionFolder", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getFullPathName());
    chooser = std::make_unique<juce::FileChooser> ("Save session", juce::File (start).getChildFile ("Untitled.lsession"), "*.lsession");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
        [this] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            f = f.withFileExtension ("lsession");   // the extension is added for you (unlike the original .lscp workflow)
            services().settings().setValue ("lastSessionFolder", f.getParentDirectory().getFullPathName());
            if (session::saveToFile (sampler(), f, proc.uiState)) { sessionFile = f; setStatus ("Saved " + f.getFileName()); }
            else setStatus ("Couldn't save " + f.getFullPathName());
        });
}

void LinusSamplerEditor::exportScript (bool mapsOnly)
{
    chooser = std::make_unique<juce::FileChooser> (mapsOnly ? "Export MIDI instrument maps" : "Export LSCP script",
                                                   juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (mapsOnly ? "maps.lscp" : "session.lscp"), "*.lscp");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
        [this, mapsOnly] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            f = f.withFileExtension ("lscp");
            auto script = LscpInterpreter::exportScript (sampler());
            if (mapsOnly)
            {
                juce::StringArray lines, keep;
                lines.addLines (script);
                for (auto& l : lines) if (l.startsWith ("#") || l.contains ("MIDI_INSTRUMENT")) keep.add (l);
                script = keep.joinIntoString ("\r\n") + "\r\n";
            }
            setStatus (f.replaceWithText (script) ? "Exported " + f.getFileName() : "Couldn't write " + f.getFullPathName());
        });
}

void LinusSamplerEditor::showAudioSettings()
{
   #if JucePlugin_Build_Standalone
    if (auto* holder = juce::StandalonePluginHolder::getInstance()) holder->showAudioSettingsDialog();
   #endif
}

// ------------------------------------------------------------------------------------------------
// Menus
// ------------------------------------------------------------------------------------------------

juce::StringArray LinusSamplerEditor::getMenuBarNames() { return { "File", "Edit", "Channels", "Library", "Effects", "View", "Help" }; }

juce::PopupMenu LinusSamplerEditor::getMenuForIndex (int index, const juce::String&)
{
    juce::PopupMenu m;
    const bool hasCh = sampler().isChannel (selected);
    switch (index)
    {
        case 0:
            m.addItem ("New session", [this] { newSession(); });
            m.addItem (withShortcut (juce::PopupMenu::Item ("Open session...").setAction ([this] { openSession(); }), "Ctrl+O"));
            m.addSeparator();
            m.addItem (withShortcut (juce::PopupMenu::Item ("Save session").setAction ([this] { saveSession (false); }), "Ctrl+S"));
            m.addItem (withShortcut (juce::PopupMenu::Item ("Save session as...").setAction ([this] { saveSession (true); }), "Ctrl+Shift+S"));
            m.addSeparator();
            m.addItem ("Import LSCP script...", [this] { openSession(); });
            m.addItem ("Export LSCP script...", [this] { exportScript (false); });
            m.addItem ("Export MIDI instrument maps...", [this] { exportScript (true); });
            m.addSeparator();
            if (isStandalone()) m.addItem ("Audio and MIDI settings...", [this] { showAudioSettings(); });
            m.addItem (withShortcut (juce::PopupMenu::Item ("Settings...").setAction ([this] { showSettings(); }), "Ctrl+,"));
            if (isStandalone())
            {
                m.addSeparator();
                m.addItem ("Quit", [] { juce::JUCEApplicationBase::quit(); });
            }
            break;
        case 1:
            m.addItem (withShortcut (juce::PopupMenu::Item ("Find instrument").setAction ([this] { setBrowserVisible (true); browser->focusSearch(); }), "Ctrl+F"));
            m.addSeparator();
            m.addItem ("Reset sampler (stop all voices)", [this] { sampler().reset(); setStatus ("All channels reset"); });
            break;
        case 2:
            m.addItem ("Add channel", (int) sampler().channelIds().size() < kMaxChannels, false, [this] { auto r = sampler().addChannel(); if (r.ok()) selectChannel (r.value); });
            m.addItem (withShortcut (juce::PopupMenu::Item ("Load instrument into selected channel...").setEnabled (hasCh).setAction ([this] { showLoadDialog (selected); }), "Ctrl+L"));
            m.addItem ("Effects for selected channel...", hasCh, false, [this] { showEffects (selected); });
            m.addSeparator();
            m.addItem ("Mute selected channel", hasCh, hasCh && sampler().getChannelInfo (selected).mute, [this] { sampler().setChannelMute (selected, ! sampler().getChannelInfo (selected).mute); });
            m.addItem ("Solo selected channel", hasCh, hasCh && sampler().getChannelInfo (selected).solo, [this] { sampler().setChannelSolo (selected, ! sampler().getChannelInfo (selected).solo); });
            m.addItem ("Clear all solos", [this] { for (int c : sampler().channelIds()) sampler().setChannelSolo (c, false); });
            m.addSeparator();
            m.addItem ("Reset selected channel", hasCh, false, [this] { sampler().resetChannel (selected); });
            m.addItem ("Remove selected channel", hasCh, false, [this] { sampler().removeChannel (selected); });
            break;
        case 3:
            m.addItem (withShortcut (juce::PopupMenu::Item ("Library browser...").setAction ([this] { showLibraryBrowser (LibraryBrowserDialog::browsePage); }), "Ctrl+B"));
            m.addItem ("Bulk import with automatic categories...", [this] { showLibraryBrowser (LibraryBrowserDialog::importPage); });
            m.addItem ("Add instruments to library...", [this] { setBrowserVisible (true); browser->showTab (0); browser->addInstrumentsFromDisk(); });
            m.addSeparator();
            m.addItem ("Show library", [this] { setBrowserVisible (true); browser->showTab (0); });
            m.addItem ("Show favourites", [this] { setBrowserVisible (true); browser->showTab (1); });
            m.addItem ("Show MIDI instrument maps", [this] { setBrowserVisible (true); browser->showTab (2); });
            m.addSeparator();
            m.addItem ("Open demo instruments folder", [this] { services().demoFolder().revealToUser(); });
            break;
        case 4:
            m.addItem ("Effects window...", [this] { showEffects (selected); });
            m.addItem ("Master EQ (main output)...", [this] { showMasterEq(); });
            m.addSeparator();
            m.addItem ("Add send effect chain", [this] { auto r = sampler().addChain (0); setStatus (r.failed() ? juce::String (r.message()) : "Added chain " + juce::String (r.value + 1)); });
            m.addItem ("Add R3 Verb reverb chain with a send on the selected channel", hasCh, false,
                       [this] { addSendChain (EffectFactory::mainReverb, 91, "Reverb send", 0.3f); });
            m.addItem ("Add Groove Delay chain with a send on the selected channel", hasCh, false,
                       [this] { addSendChain (EffectFactory::mainDelay, 94, "Delay send", 0.25f); });
            break;
        case 5:
            m.addItem ("Show browser", true, browserVisible, [this] { setBrowserVisible (! browserVisible); });
            m.addItem ("Show keyboard", true, keyboardVisible, [this] { setKeyboardVisible (! keyboardVisible); });
            m.addItem ("Show console", true, consoleVisible, [this] { setConsoleVisible (! consoleVisible); });
            m.addSeparator();
            for (int pct : { 100, 125, 150, 200 })
                m.addItem ("Interface size " + juce::String (pct) + "%", true, std::abs (getTransform().getScaleFactor() * 100.0f - (float) pct) < 1.0f,
                           [this, pct] { setScaleFactor ((float) pct / 100.0f); });
            break;
        case 6:
            m.addItem ("Quick start", [this] { showQuickStart(); });
            m.addItem ("User manual (online)", [] { juce::URL ("https://github.com/SannyGrooves/linus-sampler/blob/main/docs/USER_MANUAL.md").launchInDefaultBrowser(); });
            m.addSeparator();
            m.addItem ("About Linus Sampler", [this] { showSettings(); });
            break;
        default: break;
    }
    return m;
}

void LinusSamplerEditor::showQuickStart()
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Quick start",
        "1. Click an empty channel's display to load an instrument (.sfz or .sf2), or double-click one in the library.\n"
        "2. Play the keyboard at the bottom, or MIDI from your DAW / controller. Each channel listens to its MIDI channel.\n"
        "3. Route a channel to an aux output with Output, and enable that output in your DAW.\n"
        "4. Effects > Add R3 Verb / Groove Delay chain gives the selected channel a reverb send (MIDI CC 91) or a delay send (CC 94).\n"
        "   The EQ button next to the master volume opens the master EQ on the main output.\n"
        "5. MIDI instrument maps (browser, Maps tab) let program changes switch instruments.\n"
        "6. Your DAW saves everything with the project. In the standalone app use File > Save session.");
}

bool LinusSamplerEditor::keyPressed (const juce::KeyPress& k)
{
    const bool cmd = k.getModifiers().isCommandDown();
    // Keys a focused child doesn't use bubble up to here, so Esc closes a dialog whatever has focus inside it.
    if (k.getKeyCode() == juce::KeyPress::escapeKey && overlay != nullptr) { overlay.reset(); resized(); return true; }
    if (cmd && k.getKeyCode() == 'O') { openSession(); return true; }
    if (cmd && k.getKeyCode() == 'S') { saveSession (k.getModifiers().isShiftDown()); return true; }
    if (cmd && k.getKeyCode() == 'F') { setBrowserVisible (true); browser->focusSearch(); return true; }
    if (cmd && k.getKeyCode() == 'L') { showLoadDialog (selected); return true; }
    if (cmd && k.getKeyCode() == 'B') { showLibraryBrowser (LibraryBrowserDialog::browsePage); return true; }
    if (cmd && k.getKeyCode() == ',') { showSettings(); return true; }
    return false;
}

} // namespace linus

#pragma once

#include "ui/Browser.h"
#include "ui/ChannelRack.h"
#include "ui/Dialogs.h"
#include "ui/HeaderBar.h"
#include "ui/Keyboard.h"
#include "ui/LibraryBrowser.h"
#include "ui/MasterEqPanel.h"
#include "ui/Theme.h"
#include "ui/UiContext.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace linus
{

class LinusSamplerProcessor;

/** The editor: menu bar, header, browser, channel rack, keyboard, console and overlays (F-33, F-32). */
class LinusSamplerEditor final : public juce::AudioProcessorEditor,
                                 public UiContext,
                                 public juce::DragAndDropContainer,
                                 private juce::MenuBarModel,
                                 private juce::Timer,
                                 private Sampler::Listener
{
public:
    explicit LinusSamplerEditor (LinusSamplerProcessor&);
    ~LinusSamplerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    // UiContext
    LinusSamplerProcessor& processor() override { return proc; }
    Sampler& sampler() override;
    AppServices& services() override { return *servicesPtr; }
    int selectedChannel() const override { return selected; }
    void selectChannel (int ch) override;
    void loadIntoChannel (int ch, const juce::File& file, int index) override;
    void showLoadDialog (int ch) override;
    void showEffects (int ch) override;
    void showMasterEq() override;
    void showLibraryBrowser (int page) override;
    void showSettings() override;
    void setStatus (const juce::String& text) override;

    /** Used by tests and screenshots: 0 load, 1 effects, 2 settings, 3 master EQ, 5 library browser,
        6 bulk import, anything else closes the dialog. */
    void showOverlayForTesting (int which);

private:
    // MenuBarModel
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int index, const juce::String& name) override;
    void menuItemSelected (int, int) override {}

    void timerCallback() override;
    void samplerEvent (const SamplerEvent&) override;
    void showOverlay (std::unique_ptr<ui::Overlay> o);
    /** Creates a chain with `effectType`, and a send on the selected channel feeding it (MIDI CC `cc`). */
    void addSendChain (const juce::String& effectType, int cc, const juce::String& sendName, float level);
    void openSession();
    void saveSession (bool saveAs);
    void exportScript (bool mapsOnly);
    void newSession();
    void showQuickStart();
    void setBrowserVisible (bool v);
    void setConsoleVisible (bool v);
    void setKeyboardVisible (bool v);
    bool isStandalone() const;
    void showAudioSettings();

    LinusSamplerProcessor& proc;
    juce::SharedResourcePointer<AppServices> servicesPtr;
    ui::LinusLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };
    juce::MenuBarComponent menuBar { this };
    std::unique_ptr<ui::HeaderBar> header;
    std::unique_ptr<ui::Browser> browser;
    std::unique_ptr<ui::ChannelRack> rack;
    std::unique_ptr<ui::KeyboardPanel> keyboard;
    std::unique_ptr<ui::ConsolePanel> console;
    std::unique_ptr<ui::Overlay> overlay;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::File sessionFile;

    int selected = 0;
    bool browserVisible = true, consoleVisible = false, keyboardVisible = true;
    juce::String statusText;
    double statusTime = 0.0;
    juce::Rectangle<int> statusBar;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LinusSamplerEditor)
};

} // namespace linus

#pragma once

#include "control/Lscp.h"
#include "ui/UiContext.h"
#include "ui/Widgets.h"

namespace linus::ui
{

/** Dims the editor and shows a panel in the middle. Closes with Escape, the close button or a click outside. */
class Overlay : public juce::Component
{
public:
    Overlay (juce::String title, int width, int height);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void close();
    std::function<void()> onClose;

protected:
    juce::Rectangle<int> panelBounds() const;
    virtual void layout (juce::Rectangle<int> content) = 0;
    juce::String title;
    juce::TextButton closeButton { "x" };
    int panelW, panelH;
};

/** Load instrument: from file (with instrument index, F-09/F-13), from the library (F-21), from favourites (F-22). */
class LoadDialog final : public Overlay, private juce::ListBoxModel, private juce::TextEditor::Listener
{
public:
    LoadDialog (UiContext& c, int channel);
    ~LoadDialog() override;
    void paint (juce::Graphics&) override;

private:
    void layout (juce::Rectangle<int> content) override;
    void setMode (int m);
    void setFile (const juce::File& f);
    void doLoad();
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int row) override;
    void textEditorTextChanged (juce::TextEditor&) override;
    void refreshList();

    UiContext& ctx;
    int ch;
    int mode = 0;
    juce::TextButton modeButtons[3], browse { "Browse..." }, cancel { "Cancel" }, load { "Load" };
    juce::TextEditor path, search;
    juce::ComboBox instrumentBox, favLists;
    juce::ListBox list;
    std::vector<std::tuple<juce::String, juce::File, int>> rows;
    juce::File file;
    std::vector<InstrumentInfo> infos;
    juce::String error;
    juce::Rectangle<int> infoArea;
    std::unique_ptr<juce::FileChooser> chooser;
};

/** FX sends of a channel and the send effect chains with their parameters (F-18, F-19). */
class EffectsDialog final : public Overlay, private Sampler::Listener
{
public:
    EffectsDialog (UiContext& c, int channel);
    ~EffectsDialog() override;
    void paint (juce::Graphics&) override;

private:
    struct EffectBlock;
    struct ChainView;
    void layout (juce::Rectangle<int> content) override;
    void rebuild();
    void samplerEvent (const SamplerEvent&) override;

    UiContext& ctx;
    int ch;
    juce::TextButton addChain { "+ Add chain" }, addSend { "+ Add send" };
    juce::Viewport chainViewport;
    juce::Component chainContent;
    std::vector<std::unique_ptr<ChainView>> chains;
    struct SendView;
    std::vector<std::unique_ptr<SendView>> sends;
    juce::Rectangle<int> sendArea, chainArea;
};

/** Voice/stream limits, interpolation, pitch-bend range, LSCP server, demo content, about. */
class SettingsDialog final : public Overlay
{
public:
    explicit SettingsDialog (UiContext& c);
    void paint (juce::Graphics&) override;

private:
    void layout (juce::Rectangle<int> content) override;
    UiContext& ctx;
    juce::Slider voices, streams, bend;
    juce::ToggleButton cubic { "High-quality interpolation (4-point)" }, lscp { "Allow LSCP remote control on this computer" };
    juce::TextEditor port;
    juce::TextButton demoButton { "Reinstall demo instruments" }, dataButton { "Open data folder" };
    juce::Rectangle<int> textArea;
};

/** Log of warnings/errors plus a command line for LSCP commands (F-32 "LS console"). */
class ConsolePanel final : public juce::Component, private Sampler::Listener
{
public:
    explicit ConsolePanel (UiContext& c);
    ~ConsolePanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void samplerEvent (const SamplerEvent&) override;
    void refresh();
    UiContext& ctx;
    LscpInterpreter interpreter;
    juce::TextEditor log, input;
    juce::String transcript;
};

} // namespace linus::ui

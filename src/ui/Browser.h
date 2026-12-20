#pragma once

#include "ui/UiContext.h"
#include "ui/Widgets.h"

namespace linus::ui
{

/** Left panel: Library (F-21), Favourites (F-22) and MIDI instrument maps (F-20). */
class Browser final : public juce::Component, private juce::ChangeListener, private juce::Timer, private Sampler::Listener
{
public:
    explicit Browser (UiContext& c);
    ~Browser() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    void showTab (int index);
    void focusSearch();
    void addInstrumentsFromDisk();
    /** Context menu for an instrument (library or favourites): load, add to map, add to favourites. */
    void showInstrumentMenu (const juce::String& name, const juce::File& file, int index, int libraryId, std::function<void (juce::PopupMenu&)> extra = {});
    void askAddToMap (const juce::String& name, const juce::File& file, int index);

    class LibraryTree;
    class FavouritesPanel;
    class MapsPanel;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void samplerEvent (const SamplerEvent& e) override;

    UiContext& ctx;
    juce::TextButton tabButtons[3];
    int current = 0;
    std::unique_ptr<LibraryTree> library;
    std::unique_ptr<FavouritesPanel> favourites;
    std::unique_ptr<MapsPanel> maps;
    std::unique_ptr<juce::FileChooser> chooser;
    int scanJob = -1;
};

} // namespace linus::ui

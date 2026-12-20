#pragma once

#include "ui/UiContext.h"
#include "ui/Widgets.h"

#include <bitset>

namespace linus::ui
{

/** Keyboard for the selected channel: plays notes, colours sampled keys and keyswitches,
    and lights keys that are held by incoming MIDI (F-26, F-09). */
class KeyboardPanel final : public juce::Component
{
public:
    explicit KeyboardPanel (UiContext& c);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void refresh();   // 30 Hz

private:
    int keyAt (juce::Point<int> p) const;
    juce::Rectangle<float> keyRect (int note) const;
    void play (int note, bool on);
    int midiChannel() const;

    UiContext& ctx;
    juce::TextButton octDown { "<" }, octUp { ">" };
    juce::Rectangle<int> kbArea, side;
    int lowest = 24, numWhite = 36;
    std::bitset<128> sampled, keyswitch, held;
    int activeKeyswitch = -1;
    int mouseNote = -1;
    int shownChannel = -2;
};

} // namespace linus::ui

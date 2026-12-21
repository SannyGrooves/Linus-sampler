#pragma once

#include "ui/UiContext.h"
#include "ui/Widgets.h"

namespace linus::ui
{

/** Logo, LCD readouts (voices, streams, CPU, stream buffers), master section (volume + master EQ) and session buttons (F-07, F-08, F-17, F-23). */
class HeaderBar final : public juce::Component
{
public:
    explicit HeaderBar (UiContext& c);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();          // 30 Hz from the editor timer

    std::function<void()> onOpenSession, onSaveSession;

private:
    UiContext& ctx;
    juce::Slider master;
    juce::TextButton eqButton { "EQ" };   // master EQ: lit while it changes the sound, click opens the panel
    juce::TextButton openButton { "Open session" }, saveButton { "Save" }, addButton { "+ Add channel" };
    juce::Rectangle<int> lcdArea, masterArea;
    int voices = 0, voiceLimit = 0, streams = 0, streamLimit = 0, cpu = 0;
    std::array<float, 12> bufferFill {};
};

} // namespace linus::ui

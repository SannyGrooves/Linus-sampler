#pragma once

#include "ui/UiContext.h"
#include "ui/Widgets.h"

namespace linus::ui
{

class ChannelUnit;

/** Expanded options of a channel: instrument map, FX sends and channel actions (F-14, F-18, F-20). */
class ChannelOptions final : public juce::Component
{
public:
    ChannelOptions (UiContext& c, int channel);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    int preferredHeight() const;

private:
    struct SendRow;
    void rebuildSends();

    UiContext& ctx;
    const int ch;
    Caption mapCaption { "MIDI instrument map" };
    juce::ComboBox mapBox;
    juce::TextButton addSend { "+ Add send" }, effects { "Effects..." }, reset { "Reset channel" }, remove { "Remove" };
    std::vector<std::unique_ptr<SendRow>> sendRows;
    std::vector<int> shownSends;
};

/** One sampler channel shown as a rack unit (F-12..F-16, F-33). */
class ChannelUnit final : public juce::Component, public juce::SettableTooltipClient,
                          public juce::DragAndDropTarget, public juce::FileDragAndDropTarget
{
public:
    ChannelUnit (UiContext& c, int channel);
    ~ChannelUnit() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

    void refreshInfo();       // on CHANNEL_INFO events
    void refreshTelemetry();  // 30 Hz
    int getChannel() const { return ch; }
    bool isExpanded() const { return expanded; }
    std::function<void()> onExpandChanged;

    // Drop an instrument from the browser or a file from Explorer to load it here.
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override { setDropHighlight (true); }
    void itemDragExit (const SourceDetails&) override { setDropHighlight (false); }
    void itemDropped (const SourceDetails&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { setDropHighlight (true); }
    void fileDragExit (const juce::StringArray&) override { setDropHighlight (false); }
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    void showMenu();
    void setDropHighlight (bool on) { if (dropHighlight != on) { dropHighlight = on; repaint(); } }
    bool dropHighlight = false;
    void openSendKnobMenu (int sendIndex);

    UiContext& ctx;
    const int ch;
    ChannelInfo info;
    bool expanded = false;
    Led led;
    Meter meter;
    Caption midiCaption { "MIDI ch" }, outCaption { "Output" }, volCaption { "Volume" };
    juce::ComboBox midiBox, outBox;
    juce::Slider volume;
    juce::TextButton mute { "M" }, solo { "S" }, chevron;
    LabelledKnob send1 { "Send 1" }, send2 { "Send 2" };
    juce::Rectangle<int> nameArea, numberArea;
    juce::uint32 lastMidi = 0;
    int ledHold = 0;
    std::vector<int> sendIds;
};

/** Scrollable list of channel units with their options panels and an "Add channel" slot. */
class ChannelRack final : public juce::Component, private Sampler::Listener
{
public:
    explicit ChannelRack (UiContext& c);
    ~ChannelRack() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void refreshTelemetry();
    void rebuild();
    void selectionChanged();

private:
    void samplerEvent (const SamplerEvent& e) override;
    void layoutContent();

    struct Content final : public juce::Component, public juce::DragAndDropTarget, public juce::FileDragAndDropTarget
    {
        explicit Content (UiContext& c) : ctx (c) {}
        void paint (juce::Graphics&) override;
        juce::Rectangle<int> addSlot;
        std::function<void()> onAdd;
        void mouseUp (const juce::MouseEvent& e) override { if (addSlot.contains (e.getPosition()) && onAdd) onAdd(); }

        // Dropping on the "Add channel" slot loads into a new channel.
        bool isInterestedInDragSource (const SourceDetails&) override { return ! addSlot.isEmpty(); }
        void itemDragMove (const SourceDetails& d) override { setHighlight (addSlot.contains (d.localPosition)); }
        void itemDragExit (const SourceDetails&) override { setHighlight (false); }
        void itemDropped (const SourceDetails&) override;
        bool isInterestedInFileDrag (const juce::StringArray&) override { return ! addSlot.isEmpty(); }
        void fileDragMove (const juce::StringArray&, int x, int y) override { setHighlight (addSlot.contains (x, y)); }
        void fileDragExit (const juce::StringArray&) override { setHighlight (false); }
        void filesDropped (const juce::StringArray&, int, int) override;
        void setHighlight (bool on) { if (highlight != on) { highlight = on; repaint (addSlot); } }

        UiContext& ctx;
        bool highlight = false;
    };

    UiContext& ctx;
    juce::Viewport viewport;
    Content content { ctx };
    std::vector<std::unique_ptr<ChannelUnit>> units;
    std::map<int, std::unique_ptr<ChannelOptions>> options;
};

} // namespace linus::ui

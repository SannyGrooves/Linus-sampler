#include <catch2/catch_test_macros.hpp>

#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"
#include "ui/DragPayload.h"

// Opens the real editor, every dialog and renders them, so layout and painting code runs in CI (needs a display:
// CI runs this under xvfb on Linux; Windows runners have a desktop).
TEST_CASE ("Editor opens, lays out and paints every dialog", "[ui]")
{
    juce::ScopedJuceInitialiser_GUI init;
    linus::LinusSamplerProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    REQUIRE (ed != nullptr);
    auto* editor = dynamic_cast<linus::LinusSamplerEditor*> (ed.get());
    REQUIRE (editor != nullptr);

    for (auto size : { juce::Point<int> (1280, 820), juce::Point<int> (960, 640), juce::Point<int> (1600, 1000) })
    {
        editor->setSize (size.x, size.y);
        for (int which = 0; which < 4; ++which)
        {
            editor->showOverlayForTesting (which);
            const auto img = editor->createComponentSnapshot (editor->getLocalBounds());
            CHECK (img.getWidth() == size.x);
        }
    }

    // Channels added through the command API appear without crashing the rack.
    for (int i = 0; i < 4; ++i) proc.getSampler().addChannel();
    proc.getSampler().pump();   // delivers queued events to listeners, as the 30 Hz timer would
    CHECK (proc.getSampler().channelIds().size() >= 5);
    const auto img = editor->createComponentSnapshot (editor->getLocalBounds());
    CHECK (img.isValid());
}

TEST_CASE ("Drag payloads resolve to instrument files", "[ui]")
{
    juce::ScopedJuceInitialiser_GUI init;
    linus::LinusSamplerProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    auto& ctx = dynamic_cast<linus::UiContext&> (*ed);

    const juce::File f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Some Folder: x/kit.sf2");
    juce::File out; int index = -1;
    REQUIRE (linus::ui::resolveDragPayload (ctx, linus::ui::makeFileDragDescription (f, 3), out, index));
    CHECK (out == f);
    CHECK (index == 3);

    CHECK_FALSE (linus::ui::resolveDragPayload (ctx, "instrument:-12345", out, index));
    CHECK_FALSE (linus::ui::resolveDragPayload (ctx, "something else", out, index));
    CHECK (linus::ui::isInstrumentFile ("C:/x/a.SFZ"));
    CHECK_FALSE (linus::ui::isInstrumentFile ("C:/x/a.wav"));
}

TEST_CASE ("Editor opens and closes repeatedly", "[ui]")
{
    // In Debug builds JUCE's leak detector fails the run if any editor object leaks.
    juce::ScopedJuceInitialiser_GUI init;
    linus::LinusSamplerProcessor proc;
    for (int i = 0; i < 50; ++i)
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        REQUIRE (ed != nullptr);
        ed->setSize (1100, 700);
        if (auto* e = dynamic_cast<linus::LinusSamplerEditor*> (ed.get())) e->showOverlayForTesting (i % 4);
    }
    SUCCEED();
}

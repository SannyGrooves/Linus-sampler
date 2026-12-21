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
        for (int which = 0; which < 5; ++which)   // load, effects, settings, master EQ, none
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

// Hidden (not run by ctest): LinusTests "[.screens]" with LINUS_SCREENSHOT_DIR set writes PNGs of the main window,
// the effects window (R3 Verb + Groove Delay chain) and the master EQ panel, for docs and visual checks.
TEST_CASE ("Screenshots of the main window, effects window and master EQ", "[.screens]")
{
    const auto dir = juce::SystemStats::getEnvironmentVariable ("LINUS_SCREENSHOT_DIR", {});
    if (dir.isEmpty()) SKIP ("LINUS_SCREENSHOT_DIR not set");
    juce::ScopedJuceInitialiser_GUI init;
    linus::LinusSamplerProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    auto* editor = dynamic_cast<linus::LinusSamplerEditor*> (ed.get());
    REQUIRE (editor != nullptr);
    editor->setSize (1280, 820);

    auto& s = proc.getSampler();
    s.prepare (48000.0, 512);
    const int ch = editor->selectedChannel();
    const int chain = s.addChain().value;
    s.appendChainEffect (chain, s.createEffect (linus::EffectFactory::mainReverb).value);
    s.appendChainEffect (chain, s.createEffect (linus::EffectFactory::mainDelay).value);
    if (const auto send = s.createFxSend (ch, 91, "Reverb send"); send.ok()) s.setFxSendEffect (ch, send.value, chain, 0);
    auto& eq = s.getEngine().masterEq;
    const std::array<std::pair<int, double>, 4> gains { { { 1, 2.5 }, { 2, -3.0 }, { 3, 1.5 }, { 4, 3.0 } } };
    for (auto [band, gain] : gains) { auto p = eq.getBand (band); p.gainDb = gain; eq.setBand (band, p); }
    auto lowCut = eq.getBand (0); lowCut.enabled = true; eq.setBand (0, lowCut);
    // Low mid (the band the panel selects first) limits; a loud 400 Hz tone shows its gain reduction
    linus::fx::geq::DynParams dyn;
    dyn.on = true;
    eq.setDynamics (2, dyn);
    eq.prepare (48000.0);
    juce::AudioBuffer<float> tone (2, 24000);
    for (int i = 0; i < tone.getNumSamples(); ++i)
        tone.setSample (0, i, 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 400.0 * i / 48000.0));
    tone.copyFrom (1, 0, tone, 0, 0, tone.getNumSamples());
    for (int start = 0; start < tone.getNumSamples(); start += 512)
        eq.process (tone.getWritePointer (0) + start, tone.getWritePointer (1) + start, juce::jmin (512, tone.getNumSamples() - start));
    s.pump();

    auto save = [&] (const char* name)
    {
        juce::File f = juce::File (dir).getChildFile (name);
        f.deleteFile();
        juce::FileOutputStream out (f);
        REQUIRE (juce::PNGImageFormat().writeImageToStream (editor->createComponentSnapshot (editor->getLocalBounds()), out));
    };
    editor->showOverlayForTesting (4);
    save ("main.png");
    editor->showOverlayForTesting (1);
    save ("effects.png");
    editor->showOverlayForTesting (3);
    save ("master-eq.png");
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
        if (auto* e = dynamic_cast<linus::LinusSamplerEditor*> (ed.get())) e->showOverlayForTesting (i % 5);
    }
    SUCCEED();
}

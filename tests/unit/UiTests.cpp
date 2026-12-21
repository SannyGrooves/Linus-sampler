#include <catch2/catch_test_macros.hpp>

#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"
#include "content/DemoContent.h"
#include "ui/DragPayload.h"
#include "ui/LibraryBrowser.h"

namespace
{
/** A temporary folder of generated instruments in many categories, for the library browser test and screenshots. */
struct InstrumentTree
{
    juce::File dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getChildFile ("linus-ui-library-" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)));
    juce::File sounds = dir.getChildFile ("Sounds");

    InstrumentTree()
    {
        const char* sfz[] = { "Keys/Concert Grand.sfz", "Keys/Upright Felt.sfz", "Keys/Suitcase EP.sfz", "Keys/Tonewheel Organ.sfz",
                              "Keys/Harpsichord.sfz", "Orchestra/Violins/Sustain.sfz", "Orchestra/Violins/Pizzicato.sfz",
                              "Orchestra/Cellos/Sustain.sfz", "Orchestra/Cellos/Spiccato.sfz", "Orchestra/Horns/Sustain.sfz",
                              "Orchestra/Flute/Legato.sfz", "Orchestra/Choir/Aahs.sfz", "Synths/Analog Bass.sfz", "Synths/Saw Lead.sfz",
                              "Synths/Glass Pad.sfz", "Synths/Riser FX.sfz", "Drums/Studio Kit.sfz", "Drums/808 Kit.sfz",
                              "Percussion/Congas.sfz", "Percussion/Shaker.sfz", "Guitars/Nylon Guitar.sfz", "Guitars/Banjo.sfz",
                              "World/Koto.sfz", "World/Sitar.sfz", "Mallets/Vibraphone.sfz", "Mallets/Marimba.sfz", "Misc/Rain Field.sfz" };
        for (auto* rel : sfz)
        {
            auto f = sounds.getChildFile (rel);
            f.getParentDirectory().createDirectory();
            f.replaceWithText ("<region> sample=tone.wav\n");
        }
        linus::Sf2Writer w;
        w.name = "GM Set";
        linus::Sf2Writer::Sample s;
        s.name = "Tone";
        for (int i = 0; i < 4000; ++i) s.data.push_back ((juce::int16) (6000.0 * std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / 44100.0)));
        w.samples.push_back (s);
        const std::pair<const char*, int> presets[] = { { "Bright Piano", 1 }, { "Celesta", 8 }, { "Accordion", 21 }, { "Jazz Guitar", 26 },
                                                        { "Fingered Bass", 33 }, { "Viola", 41 }, { "Strings", 48 }, { "Trumpet", 56 },
                                                        { "Alto Sax", 65 }, { "Ocarina", 79 }, { "Calliope", 82 }, { "Halo", 94 },
                                                        { "Atmosphere", 99 }, { "Shamisen", 106 }, { "Woodblock", 115 }, { "Applause", 126 } };
        for (auto& [name, program] : presets)
        {
            linus::Sf2Writer::Preset p;
            p.name = name;
            p.program = program;
            p.zones.push_back ({});
            w.presets.push_back (p);
        }
        linus::Sf2Writer::Preset kit;
        kit.name = "Standard";
        kit.bank = 128;
        kit.zones.push_back ({});
        w.presets.push_back (kit);
        w.write (sounds.getChildFile ("GM Set.sf2"));
    }
    ~InstrumentTree() { dir.deleteRecursively(); }
};
} // namespace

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
        for (int which = 0; which < 7; ++which)   // load, effects, settings, master EQ, none, library browser, bulk import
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

    // Library browser and bulk import, on a temporary library filled by a bulk import
    editor->showOverlayForTesting (4);
    InstrumentTree tree;
    linus::InstrumentLibrary lib (tree.dir.getChildFile ("library.json"));
    REQUIRE (lib.waitForJob (lib.bulkImport ({ tree.sounds }, {}, true), 20000));
    {
        linus::ui::LibraryBrowserDialog browser (*editor, linus::ui::LibraryBrowserDialog::browsePage, &lib);
        editor->addAndMakeVisible (browser);
        browser.setBounds (editor->getLocalBounds());
        browser.selectRow (5);
        save ("library-browser.png");
    }
    {
        linus::ui::LibraryBrowserDialog importer (*editor, linus::ui::LibraryBrowserDialog::importPage, &lib);
        editor->addAndMakeVisible (importer);
        importer.setBounds (editor->getLocalBounds());
        importer.addSources ({ tree.sounds, tree.sounds.getChildFile ("Orchestra"), tree.sounds.getChildFile ("GM Set.sf2") });
        save ("bulk-import.png");
    }
}

TEST_CASE ("Library browser lists categories, filters the table and adds import sources", "[ui][library]")
{
    juce::ScopedJuceInitialiser_GUI init;
    InstrumentTree tree;
    linus::InstrumentLibrary lib (tree.dir.getChildFile ("library.json"));
    linus::ScanJobInfo info;
    REQUIRE (lib.bulkImport ({ tree.sounds }, {}, false, &info) == 44);   // 27 SFZ files and 17 SoundFont presets
    linus::LinusSamplerProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    auto* editor = dynamic_cast<linus::LinusSamplerEditor*> (ed.get());
    REQUIRE (editor != nullptr);

    for (auto size : { juce::Point<int> (1280, 820), juce::Point<int> (960, 640), juce::Point<int> (1600, 1000) })
    {
        editor->setSize (size.x, size.y);
        linus::ui::LibraryBrowserDialog dialog (*editor, linus::ui::LibraryBrowserDialog::browsePage, &lib);
        editor->addAndMakeVisible (dialog);
        dialog.setBounds (editor->getLocalBounds());
        CHECK (dialog.numRows() == 44);
        CHECK (editor->createComponentSnapshot (editor->getLocalBounds()).isValid());

        for (int c = 0; c < linus::kNumCategories; ++c)
        {
            dialog.selectCategory (c);
            CHECK (dialog.numRows() == info.categories[(size_t) c]);
            dialog.selectRow (0);
            CHECK (editor->createComponentSnapshot (editor->getLocalBounds()).isValid());
        }
        dialog.selectCategory (-1);
        CHECK (dialog.numRows() == 44);

        dialog.setPage (linus::ui::LibraryBrowserDialog::importPage);
        CHECK (dialog.isInterestedInFileDrag ({ tree.sounds.getFullPathName() }));
        CHECK_FALSE (dialog.isInterestedInFileDrag ({ tree.dir.getChildFile ("notes.txt").getFullPathName() }));
        dialog.addSources ({ tree.sounds, tree.sounds, tree.dir.getChildFile ("notes.txt"), tree.sounds.getChildFile ("GM Set.sf2") });
        CHECK (editor->createComponentSnapshot (editor->getLocalBounds()).isValid());
        dialog.setPage (linus::ui::LibraryBrowserDialog::browsePage);
    }

    // The table follows changes to the library
    editor->setSize (1280, 820);
    linus::ui::LibraryBrowserDialog dialog (*editor, linus::ui::LibraryBrowserDialog::browsePage, &lib);
    editor->addAndMakeVisible (dialog);
    dialog.setBounds (editor->getLocalBounds());
    const auto drums = lib.listInstruments ("/Drums & Kits", false);
    REQUIRE (! drums.empty());
    lib.removeInstrument (drums.front().id);
    lib.dispatchPendingMessages();
    CHECK (dialog.numRows() == 43);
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
        if (auto* e = dynamic_cast<linus::LinusSamplerEditor*> (ed.get())) e->showOverlayForTesting (i % 7);
    }
    SUCCEED();
}

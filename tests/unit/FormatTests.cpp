// Phase 2: SFZ + SF2 loaders, instrument listing, background loading, errors, Unicode paths, GIG gate.

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "support/AllocGuard.h"
#include "support/Fixtures.h"

using namespace linus;
using namespace linus::test;
using Catch::Matchers::WithinAbs;

TEST_CASE ("Note names", "[formats]")
{
    CHECK (parseNoteName ("c4") == 60);
    CHECK (parseNoteName ("C4") == 60);
    CHECK (parseNoteName ("a4") == 69);
    CHECK (parseNoteName ("c#4") == 61);
    CHECK (parseNoteName ("db4") == 61);
    CHECK (parseNoteName ("c-1") == 0);
    CHECK (parseNoteName ("g9") == 127);
    CHECK (parseNoteName ("64") == 64);
    CHECK (parseNoteName ("h3") == -1);
    CHECK (parseNoteName ("c4", 12) == 72);
}

TEST_CASE ("SFZ: opcodes, inheritance, defines, includes, comments, warnings", "[formats][sfz][F-06]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("sfz");
    fx.wav ("samples/a b c.wav", 440.0, 0.5);
    fx.sfz ("common.sfzh", "<global> ampeg_release=0.25 volume=-3\n");
    auto file = fx.sfz ("test.sfz",
        "// comment\n#define $VEL 64\n#include \"common.sfzh\"\n"
        "<control> default_path=samples/\n"
        "/* block\ncomment */\n"
        "<group> lokey=c3 hikey=b3 pitch_keycenter=a3 fancy_opcode=1\n"
        "<region> sample=a b c.wav lovel=1 hivel=$VEL\n"
        "<region> sample=a b c.wav lovel=65 hivel=127 tune=-20 transpose=1 pan=-50 loop_mode=one_shot\n"
        "<region> sample=a b c.wav key=c5 cutoff=1200 resonance=6 fil_type=hpf_2p trigger=release group=3 off_by=4 seq_length=2 seq_position=2\n");

    auto* loader = FormatRegistry::instance().loaderFor (file);
    REQUIRE (loader != nullptr);
    CHECK (loader->engineName() == "sfz");

    std::vector<InstrumentInfo> infos; juce::String err;
    REQUIRE (loader->listInstruments (file, infos, err));
    REQUIRE (infos.size() == 1);
    CHECK (infos[0].formatFamily == "SFZ");
    CHECK (infos[0].keyBindings[48]);
    CHECK (infos[0].keyBindings[72]);
    CHECK_FALSE (infos[0].keyBindings[40]);

    LoadContext ctx;
    auto inst = loader->load (file, 0, ctx, err);
    REQUIRE (inst != nullptr);
    REQUIRE (inst->regions.size() == 3);
    auto& r0 = inst->regions[0];
    CHECK (r0.loKey == 48); CHECK (r0.hiKey == 59); CHECK (r0.pitchKeycenter == 57);
    CHECK (r0.hiVel == 64);
    CHECK_THAT (r0.egRelease, WithinAbs (0.25, 1e-6));
    CHECK_THAT (r0.volumeDb, WithinAbs (-3.0, 1e-6));
    auto& r1 = inst->regions[1];
    CHECK_THAT (r1.tuneCents, WithinAbs (80.0, 1e-4));
    CHECK_THAT (r1.pan, WithinAbs (-50.0, 1e-6));
    CHECK (r1.loopMode == LoopMode::oneShot);
    auto& r2 = inst->regions[2];
    CHECK (r2.loKey == 72); CHECK (r2.hiKey == 72); CHECK (r2.pitchKeycenter == 72);
    CHECK (r2.filterType == FilterType::highpass);
    CHECK_THAT (r2.cutoffHz, WithinAbs (1200.0, 1e-3));
    CHECK (r2.trigger == Trigger::release);
    CHECK (r2.group == 3); CHECK (r2.offBy == 4);
    CHECK (r2.seqLength == 2); CHECK (r2.seqPosition == 2);
    CHECK (ctx.warnings.joinIntoString ("|").contains ("fancy_opcode"));
    // Same sample file shared by the three regions
    CHECK (r0.sample.get() == r1.sample.get());
}

TEST_CASE ("SFZ: WAV loop points make the region loop", "[formats][sfz]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("loop");
    fx.wav ("loop.wav", 480.0, 1.0, 48000, 24000, 47999);   // 480 Hz: exactly 50 cycles in the loop
    auto file = fx.sfz ("loop.sfz", "<region> sample=loop.wav pitch_keycenter=69\n");
    Sampler s;
    const int ch = loadInto (s, file);
    auto& r = s.channelInstrument (ch)->regions[0];
    CHECK (r.loopMode == LoopMode::continuous);
    CHECK (r.sample->fileLoopStart == 24000);
    auto out = renderOffline (s, notes ({ { 0.0, 3.0, 69, 127 } }), 48000.0, 256, 0.0);
    CHECK (out.getMagnitude (0, 48000 * 2, 24000) > 0.2f);   // still sounding after 2 s of a 1 s sample
    CHECK (maxStep (out, 0, 1000) < 0.08f);                   // seamless loop
}

TEST_CASE ("SF2: presets, zones, loops, drum bank, exclusive class", "[formats][sf2][F-06][F-09]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("sf2");
    auto dir = demo::install (fx.dir.getChildFile ("demo"));
    auto file = demo::soundFontFile (dir);
    REQUIRE (file.existsAsFile());

    auto* loader = FormatRegistry::instance().loaderFor (file);
    REQUIRE (loader != nullptr);
    CHECK (loader->engineName() == "sf2");

    std::vector<InstrumentInfo> infos; juce::String err;
    REQUIRE (loader->listInstruments (file, infos, err));
    REQUIRE (infos.size() == 3);
    CHECK (infos[0].name == "Demo Organ");
    CHECK (infos[1].name == "Demo Bell");
    CHECK (infos[2].name == "Demo Kit");
    CHECK (infos[2].isDrum);
    CHECK (infos[0].formatFamily == "SF2");
    CHECK (infos[0].product == "Linus Demo Set");

    LoadContext ctx;
    auto organ = loader->load (file, 0, ctx, err);
    REQUIRE (organ != nullptr);
    REQUIRE (organ->regions.size() == 1);
    CHECK (organ->regions[0].loopMode == LoopMode::continuous);
    CHECK (organ->regions[0].pitchKeycenter == 60);

    auto kit = loader->load (file, 2, ctx, err);
    REQUIRE (kit != nullptr);
    REQUIRE (kit->regions.size() == 4);
    CHECK (kit->regions[2].group == kit->regions[3].group);   // hats share an exclusive class
    CHECK (kit->regions[2].group != 0);
    CHECK (kit->regions[0].loKey == 36);

    // Index N loads instrument N
    Sampler s;
    const int ch = loadInto (s, file, 1);
    CHECK (s.getChannelInfo (ch).instrumentName == "Demo Bell");
    auto out = renderOffline (s, notes ({ { 0.0, 0.5, 72, 127 } }), 48000.0, 256, 0.2);
    CHECK (out.getMagnitude (0, 0, 12000) > 0.1f);

    CHECK_FALSE (loader->load (file, 7, ctx, err) != nullptr);
    CHECK (err.contains ("range"));
}

TEST_CASE ("Demo content loads and plays", "[formats][demo]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("democontent");
    auto dir = demo::install (fx.dir.getChildFile ("demo"));
    for (auto f : { demo::keysFile (dir), demo::padFile (dir), demo::drumsFile (dir), demo::stringsFile (dir) })
    {
        INFO (f.getFileName());
        Sampler s;
        int ch = -1;
        REQUIRE_NOTHROW (ch = loadInto (s, f));
        CHECK (s.channelWarnings (ch).isEmpty());
        const int key = f == demo::drumsFile (dir) ? 36 : 60;
        auto out = renderOffline (s, notes ({ { 0.0, 0.6, key, 110 } }), 48000.0, 256, 0.3);
        CHECK (out.getMagnitude (0, 0, out.getNumSamples()) > 0.05f);
    }
    // Every sample the SFZ files name must exist under exactly that name (Windows once wrote garbled names).
    juce::StringArray expected;
    for (int root = 36; root <= 96; root += 6) expected.addArray ({ "keys_" + juce::String (root) + "_soft.wav", "keys_" + juce::String (root) + "_hard.wav" });
    for (auto& name : expected) CHECK (dir.getChildFile ("samples").getChildFile (name).existsAsFile());
}

TEST_CASE ("Corrupt and unsupported files fail cleanly", "[formats][F-13]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("corrupt");
    Sampler s;
    s.prepare (48000.0, 256);
    const int ch = s.addChannel().value;

    auto bad = fx.dir.getChildFile ("bad.sf2");
    bad.replaceWithText ("RIFF garbage that is not a soundfont");
    auto r = s.loadInstrument (ch, bad, 0, false);
    CHECK (r.failed());
    CHECK (s.getChannelInfo (ch).instrumentStatus == kStatusNothingLoaded);   // no partial state

    auto empty = fx.sfz ("empty.sfz", "// nothing here\n");
    CHECK (s.loadInstrument (ch, empty, 0, false).failed());

    auto missingSample = fx.sfz ("missing.sfz", "<region> sample=nope.wav\n");
    CHECK (s.loadInstrument (ch, missingSample, 0, true).failed());

    CHECK (s.loadInstrument (ch, fx.dir.getChildFile ("does-not-exist.sfz"), 0, false).failed());
    auto txt = fx.dir.getChildFile ("x.txt"); txt.replaceWithText ("hi");
    CHECK (s.loadInstrument (ch, txt, 0, false).failed());
    CHECK (s.channelInstrument (ch) == nullptr);
}

TEST_CASE ("GIG files report that support is deferred", "[formats][gig]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("gig");
    auto gig = fx.dir.getChildFile ("piano.gig");
    gig.replaceWithText ("RIFF....DLS ");
    Sampler s;
    s.prepare (48000.0, 256);
    const int ch = s.addChannel().value;
    auto r = s.loadInstrument (ch, gig, 0, false);
    CHECK (r.failed());
    CHECK (juce::String (r.message()).contains ("not available yet"));
    CHECK (FormatRegistry::instance().loaderByEngine ("gig") != nullptr);
}

TEST_CASE ("Non-ASCII paths load", "[formats][F-29]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("unicode");
    auto dir = fx.dir.getChildFile (juce::String (juce::CharPointer_UTF8 ("Kl\xc3\xa4nge \xe2\x9c\x93 \xe9\x9f\xb3")));
    dir.createDirectory();
    demo::writeWav (dir.getChildFile (juce::String (juce::CharPointer_UTF8 ("s\xc3\xa4mple.wav"))), Fixtures::sine (440.0, 0.5), 48000);
    auto file = dir.getChildFile (juce::String (juce::CharPointer_UTF8 ("\xc3\x9cnic\xc3\xb6" "de.sfz")));
    file.replaceWithText (juce::String (juce::CharPointer_UTF8 ("<region> sample=s\xc3\xa4mple.wav\n")));
    Sampler s;
    int ch = -1;
    REQUIRE_NOTHROW (ch = loadInto (s, file));
    CHECK (s.getChannelInfo (ch).instrumentStatus == 100);
}

TEST_CASE ("Background loading: progress, completion, and no glitch on other channels", "[formats][F-13][KI-1]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("bgload");
    auto playing = fx.sineInstrument ("loop_mode=loop_continuous loop_start=0 loop_end=47999");   // 440 Hz: 440 cycles in 1 s
    // A "large" instrument: 40 one-second samples
    juce::String big;
    for (int i = 0; i < 40; ++i)
    {
        fx.wav ("big" + juce::String (i) + ".wav", 200.0 + i, 3.0);
        big << "<region> sample=big" << i << ".wav key=" << (40 + i) << "\n";
    }
    auto bigFile = fx.sfz ("big.sfz", big);

    Sampler s;
    const int a = loadInto (s, playing);
    const int b = s.addChannel().value;

    constexpr int block = 256;
    juce::AudioBuffer<float> buf (2, block);
    std::array<std::array<float*, 2>, kNumOutputBuses> outs {};
    outs[0] = { buf.getWritePointer (0), buf.getWritePointer (1) };
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 69, (juce::uint8) 127), 0);
    s.process (outs, block, midi);
    midi.clear();
    for (int i = 0; i < 40; ++i) s.process (outs, block, midi);   // let the attack settle

    REQUIRE (s.loadInstrument (b, bigFile, 0, false).ok());
    CHECK (s.getChannelInfo (b).instrumentStatus >= 0);
    CHECK (s.getChannelInfo (b).instrumentStatus < 100);

    float minPeak = 1.0f;
    int blocks = 0;
    AllocGuard::reset();
    while (s.getChannelInfo (b).instrumentStatus != 100 && blocks < 20000)
    {
        {
            ScopedAudioThread audio;
            s.process (outs, block, midi);
        }
        minPeak = juce::jmin (minPeak, buf.getMagnitude (0, 0, block));
        s.pump();
        ++blocks;
        juce::Thread::yield();
    }
    CHECK (s.getChannelInfo (b).instrumentStatus == 100);
    CHECK (s.getChannelInfo (b).instrumentName == "big");
    CHECK (minPeak > 0.3f);                               // channel A never dropped out
    CHECK (AllocGuard::audioThreadAllocations() == 0);
    juce::ignoreUnused (a);
}

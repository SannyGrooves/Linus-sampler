// Benchmarks for the phase reports. Hidden from normal runs; run with:  LinusTests "[.bench]"
// Numbers are printed, not asserted, apart from the real-time and underrun checks that define "no dropouts".

#include <catch2/catch_test_macros.hpp>

#include "../support/Fixtures.h"
#include "library/InstrumentLibrary.h"

#include <cstdio>

using namespace linus;
using namespace linus::test;

namespace
{
juce::MidiMessageSequence chord (int numNotes, double seconds, int midiChannel = 1)
{
    juce::MidiMessageSequence seq;
    for (int i = 0; i < numNotes; ++i)
    {
        const int key = i % 128;
        seq.addEvent (juce::MidiMessage::noteOn (midiChannel + i / 128, key, (juce::uint8) 100).withTimeStamp (0.001 * (i % 64)));
        seq.addEvent (juce::MidiMessage::noteOff (midiChannel + i / 128, key).withTimeStamp (seconds));
    }
    seq.sort();
    return seq;
}

long rssKilobytes()
{
   #if JUCE_LINUX
    juce::StringArray lines;
    lines.addLines (juce::File ("/proc/self/status").loadFileAsString());
    for (auto& l : lines)
        if (l.startsWith ("VmRSS:")) return l.fromFirstOccurrenceOf (":", false, false).trim().getLargeIntValue();
   #endif
    return -1;
}
} // namespace

TEST_CASE ("Benchmark: RAM voices", "[.bench]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("bench-ram");
    fx.wav ("loop.wav", 440.0, 2.0, 48000, 0, 96000);
    const auto inst = fx.sfz ("loop.sfz", "<region> sample=loop.wav pitch_keycenter=69 loop_mode=loop_continuous ampeg_release=0.05\n");

    std::printf ("\nRAM voices, 48 kHz, 128-sample blocks, 10 s render, %s\n", juce::SystemStats::getCpuModel().toRawUTF8());
    std::printf ("%-8s %-8s %12s %14s\n", "voices", "interp", "x realtime", "CPU % (1 core)");
    for (bool cubic : { true, false })
        for (int n : { 32, 64, 128, 256 })
        {
            if (! cubic && n != 128 && n != 256) continue;
            Sampler s;
            s.prepare (48000.0, 128);
            s.setVoiceLimit (256);
            const int a = s.addChannel().value, b = s.addChannel().value;
            REQUIRE (s.loadInstrument (a, inst, 0, true).ok());
            REQUIRE (s.loadInstrument (b, inst, 0, true).ok());
            s.setChannelMidiChannel (a, 0);
            s.setChannelMidiChannel (b, 1);
            s.getEngine().cubicInterpolation.store (cubic);
            RenderStats st;
            renderOffline (s, chord (n, 10.0), 48000.0, 128, 0.2, &st);
            CHECK (st.peakVoices == n);
            std::printf ("%-8d %-8s %12.1f %14.2f\n", st.peakVoices, cubic ? "cubic" : "linear", st.realtimeFactor(), 100.0 / st.realtimeFactor());
        }
}

TEST_CASE ("Benchmark: streamed voices in real time", "[.bench]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("bench-stream");
    // 16 different 15-second files (720 000 frames each, above the 262 144-frame streaming threshold).
    juce::String text;
    for (int i = 0; i < 16; ++i)
    {
        fx.wav ("long" + juce::String (i) + ".wav", 110.0 * (1 + i % 4), 15.0);
        text << "<region> sample=long" << i << ".wav lokey=" << i * 8 << " hikey=" << i * 8 + 7 << " pitch_keycenter=" << i * 8 << "\n";
    }
    const auto inst = fx.sfz ("long.sfz", text);

    std::printf ("\nStreamed voices, 48 kHz, 128-sample blocks, paced at real time for 8 s (files in the OS cache)\n");
    std::printf ("%-16s %12s %10s\n", "streamed voices", "CPU % (1c)", "underruns");
    for (int n : { 64, 128 })
    {
        Sampler s;
        s.prepare (48000.0, 128);
        s.setVoiceLimit (256);
        s.setStreamLimit (200);
        const int a = s.addChannel().value;
        REQUIRE (s.loadInstrument (a, inst, 0, true).ok());
        RenderStats st;
        renderOffline (s, chord (n, 8.0), 48000.0, 128, 0.2, &st, 1.0);
        CHECK (st.underruns == 0);
        std::printf ("%-16d %12.2f %10llu\n", st.peakVoices, 100.0 * st.renderSeconds / st.audioSeconds, (unsigned long long) st.underruns);
    }
}

TEST_CASE ("Benchmark: instrument load time and memory", "[.bench]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("bench-load");
    auto dir = demo::install (fx.dir.getChildFile ("demo"));

    std::printf ("\nLoad times (modal, files in the OS cache)\n");
    const long rss0 = rssKilobytes();
    struct Item { const char* name; juce::File file; int index; };
    for (auto& it : { Item { "Demo Keys (SFZ)", demo::keysFile (dir), 0 }, Item { "Demo Strings (SFZ)", demo::stringsFile (dir), 0 },
                      Item { "Demo Set preset 0 (SF2)", dir.getChildFile ("Linus Demo Set.sf2"), 0 } })
    {
        Sampler s;
        s.prepare (48000.0, 128);
        const int ch = s.addChannel().value;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        REQUIRE (s.loadInstrument (ch, it.file, it.index, true).ok());
        std::printf ("  %-26s %7.1f ms\n", it.name, juce::Time::getMillisecondCounterHiRes() - t0);
    }
    std::printf ("  RSS before/after loads: %ld / %ld KB\n", rss0, rssKilobytes());
}

TEST_CASE ("Benchmark: cost of FX sends and effect chains", "[.bench]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("bench-fx");
    fx.wav ("loop.wav", 440.0, 2.0, 48000, 0, 96000);
    const auto inst = fx.sfz ("loop.sfz", "<region> sample=loop.wav pitch_keycenter=69 loop_mode=loop_continuous\n");

    std::printf ("\nFX cost, 128 voices on 8 channels, 48 kHz, 128-sample blocks, 10 s render\n");
    for (int variant = 0; variant < 3; ++variant)
    {
        Sampler s;
        s.prepare (48000.0, 128);
        s.setVoiceLimit (256);
        if (variant >= 1)
        {
            const int chain = s.addChain().value;
            for (auto type : { "Reverb", "Delay", "Chorus" }) s.appendChainEffect (chain, s.createEffect (type).value);
        }
        for (int c = 0; c < 8; ++c)
        {
            const int ch = s.addChannel().value;
            REQUIRE (s.loadInstrument (ch, inst, 0, true).ok());
            s.setChannelMidiChannel (ch, c);
            if (variant >= 1) { const int send = s.createFxSend (ch, 91).value; s.setFxSendLevel (ch, send, 0.4f); s.setFxSendEffect (ch, send, 0, 0); }
            if (variant >= 2) { const int send = s.createFxSend (ch, 93).value; s.setFxSendLevel (ch, send, 0.3f); s.setFxSendOutputBus (ch, send, 0); }
        }
        juce::MidiMessageSequence seq;
        for (int c = 0; c < 8; ++c)
            for (int k = 0; k < 16; ++k)
            {
                seq.addEvent (juce::MidiMessage::noteOn (c + 1, 40 + k * 3, (juce::uint8) 100).withTimeStamp (0.0));
                seq.addEvent (juce::MidiMessage::noteOff (c + 1, 40 + k * 3).withTimeStamp (10.0));
            }
        seq.sort();
        RenderStats st;
        renderOffline (s, seq, 48000.0, 128, 0.2, &st);
        const char* names[] = { "no sends", "1 send/channel -> Reverb+Delay+Chorus chain", "+ 2nd send/channel direct to main" };
        std::printf ("  %-46s %6.2f %% of one core (%d voices)\n", names[variant], 100.0 / st.realtimeFactor(), st.peakVoices);
    }
}

TEST_CASE ("Benchmark: library scan of 1000 instruments", "[.bench]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("bench-scan");
    fx.wav ("shared.wav", 440.0, 0.1);
    for (int i = 0; i < 1000; ++i)
        fx.sfz ("lib/folder" + juce::String (i / 50) + "/instrument" + juce::String (i) + ".sfz", "<region> sample=../../shared.wav\n");

    InstrumentLibrary lib (fx.dir.getChildFile ("library.json"));
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    const int job = lib.addInstruments ("/", fx.dir.getChildFile ("lib"), ScanMode::recursive, false, -1, true);
    REQUIRE (lib.waitForJob (job, 120000));
    const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
    CHECK (lib.instrumentCount() == 1000);
    const auto t1 = juce::Time::getMillisecondCounterHiRes();
    LibraryQuery q;
    q.name = "instrument9.*";
    const auto hits = lib.find ("/", q);
    std::printf ("\nLibrary: background scan of 1000 SFZ files in 20 folders: %.0f ms; regex search over 1000 entries: %.2f ms (%d hits)\n",
                 ms, juce::Time::getMillisecondCounterHiRes() - t1, (int) hits.size());
}

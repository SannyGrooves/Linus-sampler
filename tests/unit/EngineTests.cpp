// Phase 1 + 3 + 4: voices, pitch, voice limit and stealing, real-time safety, streaming, routing, mute/solo.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "support/AllocGuard.h"
#include "support/Fixtures.h"

using namespace linus;
using namespace linus::test;
using Catch::Matchers::WithinAbs;

TEST_CASE ("A note plays the sample at the right pitch", "[engine][F-08]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("pitch");
    Sampler s;
    loadInto (s, fx.sineInstrument ("ampeg_release=0.01"));

    auto a4 = renderOffline (s, notes ({ { 0.0, 0.5, 69, 127 } }), 48000.0, 128, 0.1);
    REQUIRE (a4.getMagnitude (0, 0, 24000) > 0.2f);
    CHECK_THAT (estimateFrequency (a4, 2000, 22000, 48000.0), WithinAbs (440.0, 5.0));

    auto a5 = renderOffline (s, notes ({ { 0.0, 0.5, 81, 127 } }), 48000.0, 128, 0.1);
    CHECK_THAT (estimateFrequency (a5, 2000, 22000, 48000.0), WithinAbs (880.0, 8.0));

    // Different output rate: still 440 Hz (resampling)
    auto a4at44 = renderOffline (s, notes ({ { 0.0, 0.5, 69, 127 } }), 44100.0, 128, 0.1);
    CHECK_THAT (estimateFrequency (a4at44, 2000, 20000, 44100.0), WithinAbs (440.0, 5.0));
}

TEST_CASE ("Velocity scales the level and note-off releases the voice", "[engine]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("vel");
    Sampler s;
    loadInto (s, fx.sineInstrument ("ampeg_release=0.05"));

    auto loud = renderOffline (s, notes ({ { 0.0, 0.3, 69, 127 } }), 48000.0, 128, 0.3);
    auto soft = renderOffline (s, notes ({ { 0.0, 0.3, 69, 40 } }), 48000.0, 128, 0.3);
    CHECK (soft.getMagnitude (0, 0, 12000) < loud.getMagnitude (0, 0, 12000) * 0.5f);
    // 0.3 s note + 0.05 s release: silent well before the end of the 0.6 s render
    CHECK (loud.getMagnitude (0, (int) (0.45 * 48000), 4800) < 0.001f);
    CHECK (s.getEngine().totalVoices.load() == 0);
}

TEST_CASE ("Voice limit is honoured and stealing doesn't click", "[engine][F-08][KI-2]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("steal");
    Sampler s;
    loadInto (s, fx.sineInstrument ("ampeg_release=0.5"));
    s.setVoiceLimit (1);

    // Same pitch, overlapping: every new note steals the previous voice.
    juce::MidiMessageSequence seq;
    for (int i = 0; i < 10; ++i)
    {
        seq.addEvent (juce::MidiMessage::noteOn (1, 69, (juce::uint8) 127).withTimeStamp (0.05 * i + 0.0123 * (i % 3)));
        seq.addEvent (juce::MidiMessage::noteOff (1, 69).withTimeStamp (0.05 * i + 0.04));
    }
    seq.sort();
    RenderStats stats;
    auto out = renderOffline (s, seq, 48000.0, 128, 0.2, &stats);

    CHECK (stats.peakVoices <= 1);
    CHECK (s.getEngine().voicesStolen.load() > 0);
    // A 440 Hz sine at amplitude 0.5 moves at most ~0.03 per sample; a hard cut would jump up to 1.0.
    CHECK (maxStep (out, 0) < 0.12f);
}

TEST_CASE ("Voice limit with many notes", "[engine][F-08]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("limit");
    Sampler s;
    loadInto (s, fx.sineInstrument());
    s.setVoiceLimit (8);
    juce::MidiMessageSequence seq;
    for (int k = 0; k < 24; ++k) seq.addEvent (juce::MidiMessage::noteOn (1, 40 + k, (juce::uint8) 100).withTimeStamp (0.01 * k));
    RenderStats stats;
    renderOffline (s, seq, 48000.0, 128, 0.3, &stats);
    CHECK (stats.peakVoices == 8);
}

TEST_CASE ("The audio thread never allocates (playing, stealing, loading, CC, program change)", "[engine][realtime][KI-1]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("alloc");
    Sampler s;
    const int ch = loadInto (s, fx.sineInstrument ("ampeg_release=0.2"));
    s.setVoiceLimit (16);
    const int send = s.createFxSend (ch, 91).value;
    const int chain = s.addChain().value;
    const int rev = s.createEffect ("Reverb").value;
    const int del = s.createEffect ("Delay").value;
    const int cho = s.createEffect ("Chorus").value;
    const int cmp = s.createEffect ("Compressor").value;
    const int eq = s.createEffect ("EQ").value;
    for (int id : { eq, cho, del, rev }) s.appendChainEffect (chain, id);
    juce::ignoreUnused (cmp);
    s.setFxSendEffect (ch, send, chain, 0);
    s.setFxSendLevel (ch, send, 0.5f);
    s.addMap ("m");
    s.setChannelMap (ch, kMapDefault);

    constexpr int block = 256;
    juce::AudioBuffer<float> buf (kNumOutputBuses * 2, block);
    std::array<std::array<float*, 2>, kNumOutputBuses> outs {};
    for (int b = 0; b < kNumOutputBuses; ++b) outs[(size_t) b] = { buf.getWritePointer (b * 2), buf.getWritePointer (b * 2 + 1) };
    juce::MidiBuffer midi;
    midi.ensureSize (4096);

    AllocGuard::reset();
    for (int i = 0; i < 400; ++i)
    {
        midi.clear();
        if (i % 3 == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 40 + (i % 40), (juce::uint8) 100), 10);
        if (i % 5 == 0) midi.addEvent (juce::MidiMessage::noteOff (1, 40 + ((i + 20) % 40)), 50);
        if (i % 7 == 0) midi.addEvent (juce::MidiMessage::controllerEvent (1, 91, i % 128), 30);
        if (i % 50 == 0) midi.addEvent (juce::MidiMessage::programChange (1, 3), 0);
        if (i == 200) s.getEngine().channel (ch).resetRequested.store (true);
        ScopedAudioThread audio;
        s.process (outs, block, midi);
    }
    CHECK (AllocGuard::audioThreadAllocations() == 0);
    CHECK (AllocGuard::audioThreadFrees() == 0);
}

TEST_CASE ("Instrument features: release triggers, keyswitches, round robin, exclusive groups", "[engine][F-09]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("features");
    fx.wav ("low.wav", 220.0, 1.0);
    fx.wav ("high.wav", 880.0, 1.0);

    SECTION ("release trigger plays on note-off")
    {
        Sampler s;
        loadInto (s, fx.sfz ("rel.sfz", "<region> sample=low.wav key=60 ampeg_release=0.01\n<region> sample=high.wav key=60 trigger=release pitch_keycenter=60\n"));
        auto out = renderOffline (s, notes ({ { 0.0, 0.2, 60, 100 } }), 48000.0, 128, 0.5);
        CHECK_THAT (estimateFrequency (out, 1000, 8000, 48000.0), WithinAbs (220.0, 6.0));
        CHECK_THAT (estimateFrequency (out, 12000, 20000, 48000.0), WithinAbs (880.0, 10.0));
    }
    SECTION ("keyswitch selects the articulation")
    {
        Sampler s;
        const int ch = loadInto (s, fx.sfz ("ks.sfz", "<global> sw_lokey=24 sw_hikey=25 sw_default=24\n"
                                                       "<region> sample=low.wav sw_last=24 lokey=48 hikey=72 pitch_keycenter=60\n"
                                                       "<region> sample=high.wav sw_last=25 lokey=48 hikey=72 pitch_keycenter=60\n"));
        auto info = s.channelInstrument (ch)->info;
        CHECK (info.keyswitchBindings[24]);
        CHECK (info.keyswitchBindings[25]);
        CHECK_FALSE (info.keyBindings[24]);
        auto def = renderOffline (s, notes ({ { 0.0, 0.3, 60, 100 } }), 48000.0, 128, 0.0);
        CHECK_THAT (estimateFrequency (def, 1000, 12000, 48000.0), WithinAbs (220.0, 6.0));
        auto sw = renderOffline (s, notes ({ { 0.0, 0.05, 25, 100 }, { 0.1, 0.4, 60, 100 } }), 48000.0, 128, 0.0);
        CHECK_THAT (estimateFrequency (sw, 6000, 18000, 48000.0), WithinAbs (880.0, 10.0));
        CHECK (s.getEngine().channel (ch).lastKeyswitch.load() == 25);
    }
    SECTION ("round robin alternates samples")
    {
        Sampler s;
        loadInto (s, fx.sfz ("rr.sfz", "<group> key=60 pitch_keycenter=60 seq_length=2 ampeg_release=0.01\n"
                                       "<region> sample=low.wav seq_position=1\n<region> sample=high.wav seq_position=2\n"));
        auto out = renderOffline (s, notes ({ { 0.0, 0.2, 60, 100 }, { 0.3, 0.5, 60, 100 } }), 48000.0, 128, 0.1);
        CHECK_THAT (estimateFrequency (out, 1000, 8000, 48000.0), WithinAbs (220.0, 6.0));
        CHECK_THAT (estimateFrequency (out, 16000, 23000, 48000.0), WithinAbs (880.0, 10.0));
    }
    SECTION ("exclusive group chokes the other voice")
    {
        Sampler s;
        loadInto (s, fx.sfz ("hat.sfz", "<region> sample=low.wav key=46 group=1 off_by=2 loop_mode=one_shot\n"
                                        "<region> sample=high.wav key=42 group=2 loop_mode=one_shot\n"));
        RenderStats st;
        auto out = renderOffline (s, notes ({ { 0.0, 0.05, 46, 100 }, { 0.2, 0.25, 42, 100 } }), 48000.0, 128, 0.5, &st);
        CHECK_THAT (estimateFrequency (out, 12000, 20000, 48000.0), WithinAbs (880.0, 10.0));   // open hat gone
    }
}

TEST_CASE ("Mute, solo and MUTED_BY_SOLO", "[engine][F-16]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("solo");
    Sampler s;
    const int a = loadInto (s, fx.sineInstrument());
    const int b = s.addChannel().value;
    s.loadInstrument (b, fx.dir.getChildFile ("sine.sfz"), 0, true);

    s.setChannelSolo (a, true);
    CHECK (s.getChannelInfo (b).mutedBySolo);
    CHECK_FALSE (s.getChannelInfo (a).mutedBySolo);
    CHECK_FALSE (s.getChannelInfo (b).mute);
    s.setChannelSolo (a, false);
    CHECK_FALSE (s.getChannelInfo (b).mutedBySolo);   // unmutes automatically when no solo is left

    s.setChannelMute (a, true);
    s.setChannelMute (b, true);
    auto out = renderOffline (s, notes ({ { 0.0, 0.2, 69, 100 } }), 48000.0, 128, 0.0);
    CHECK (out.getMagnitude (0, 0, out.getNumSamples()) == 0.0f);
}

TEST_CASE ("Channels follow their MIDI channel and output bus", "[engine][F-14][F-15]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("routing");
    Sampler s;
    s.prepare (48000.0, 256);
    auto file = fx.sineInstrument();
    for (int i = 0; i < 16; ++i)
    {
        const int ch = s.addChannel().value;
        REQUIRE (ch == i);
        s.loadInstrument (ch, file, 0, true);
        s.setChannelMidiChannel (ch, i);
        s.setChannelOutputBus (ch, i % kNumOutputBuses);
    }
    CHECK (s.addChannel().failed());   // 17th channel

    juce::AudioBuffer<float> buf (kNumOutputBuses * 2, 256);
    std::array<std::array<float*, 2>, kNumOutputBuses> outs {};
    for (int b = 0; b < kNumOutputBuses; ++b) outs[(size_t) b] = { buf.getWritePointer (b * 2), buf.getWritePointer (b * 2 + 1) };

    for (int midiCh = 0; midiCh < 16; ++midiCh)
    {
        s.getEngine().channel (midiCh).resetRequested.store (true);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
        s.process (outs, 256, midi);
        for (int i = 0; i < 16; ++i) s.getEngine().channel (i).resetRequested.store (true);
        juce::MidiBuffer silence;
        for (int k = 0; k < 20; ++k) s.process (outs, 256, silence);   // let fades finish

        juce::MidiBuffer note;
        note.addEvent (juce::MidiMessage::noteOn (midiCh + 1, 69, (juce::uint8) 100), 0);
        s.process (outs, 256, note);
        s.process (outs, 256, silence);
        const int expectedBus = midiCh % kNumOutputBuses;
        for (int b = 0; b < kNumOutputBuses; ++b)
        {
            const float mag = buf.getMagnitude (b * 2, 0, 256);
            if (b == expectedBus) CHECK (mag > 0.05f);
            else CHECK (mag == 0.0f);
        }
        CHECK (s.getChannelInfo (midiCh).voices == 1);
    }

    // A disabled aux bus falls back to the main bus.
    outs[3] = { nullptr, nullptr };
    for (int i = 0; i < 16; ++i) s.getEngine().channel (i).resetRequested.store (true);
    juce::MidiBuffer silence;
    for (int k = 0; k < 20; ++k) s.process (outs, 256, silence);
    juce::MidiBuffer note;
    note.addEvent (juce::MidiMessage::noteOn (4, 69, (juce::uint8) 100), 0);   // channel 3 -> bus 3 (disabled)
    s.process (outs, 256, note);
    s.process (outs, 256, silence);
    CHECK (buf.getMagnitude (0, 0, 256) > 0.05f);
}

TEST_CASE ("Disk streaming plays long samples identically to RAM playback", "[streaming][F-07]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("stream");
    auto file = fx.sineInstrument ("loop_mode=one_shot", 12.0);   // 12 s at 48 kHz = 576,000 frames > threshold

    Sampler s;
    const int ch = loadInto (s, file);
    auto inst = s.channelInstrument (ch);
    REQUIRE (inst->regions[0].sample->streamed);
    REQUIRE (inst->regions[0].sample->preloadFrames == 32768);

    RenderStats stats;
    auto out = renderOffline (s, notes ({ { 0.0, 0.1, 69, 127 } }), 48000.0, 256, 10.9, &stats, 40.0);
    CHECK (stats.underruns == 0);
    // Sound continues far past the RAM preload (32768 frames = 0.68 s)
    CHECK (out.getMagnitude (0, 48000 * 5, 48000) > 0.2f);
    CHECK (out.getMagnitude (0, 48000 * 10, 24000) > 0.2f);
    CHECK_THAT (estimateFrequency (out, 48000 * 8, 48000 * 9, 48000.0), WithinAbs (440.0, 3.0));
    CHECK (maxStep (out, 0) < 0.05f);   // no glitch at the preload/stream boundary
}

TEST_CASE ("A slow disk makes voices fade out cleanly and counts underruns", "[streaming][KI-2]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("slowdisk");
    auto file = fx.sineInstrument ("loop_mode=one_shot", 12.0);
    Sampler s;
    loadInto (s, file);
    s.getEngine().streamer().throttleMicros.store (60000);   // 60 ms per 4096-frame chunk: slower than real time

    RenderStats stats;
    auto out = renderOffline (s, notes ({ { 0.0, 0.1, 69, 127 } }), 48000.0, 256, 4.0, &stats, 3.0);
    CHECK (stats.underruns > 0);
    CHECK (maxStep (out, 0) < 0.06f);       // fade, not a click
    s.getEngine().streamer().throttleMicros.store (0);
}

TEST_CASE ("Plugin instances share sample memory", "[streaming][F-03]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("share");
    auto file = fx.sineInstrument();
    Sampler a, b;
    const int ca = loadInto (a, file);
    const int cb = loadInto (b, file);
    CHECK (a.channelInstrument (ca)->regions[0].sample.get() == b.channelInstrument (cb)->regions[0].sample.get());
}

TEST_CASE ("Stream limit: voices beyond it play the RAM head and end", "[streaming][F-07]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("streamlimit");
    auto file = fx.sineInstrument ("loop_mode=one_shot", 8.0);
    Sampler s;
    loadInto (s, file);
    s.setStreamLimit (0);
    RenderStats st;
    auto out = renderOffline (s, notes ({ { 0.0, 0.1, 69, 127 } }), 48000.0, 256, 2.0, &st);
    CHECK (s.getEngine().streamLimitHits.load() > 0);
    CHECK (out.getMagnitude (0, 0, 20000) > 0.2f);
    CHECK (out.getMagnitude (0, 48000, 24000) == 0.0f);
}

TEST_CASE ("Adding and removing channels during playback leaves other channels untouched", "[engine][F-12][KI-1]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("addremove");
    fx.wav ("loop.wav", 440.0, 1.0, 48000, 0, 48000);
    const auto inst = fx.sfz ("loop.sfz", "<region> sample=loop.wav pitch_keycenter=69 loop_mode=loop_continuous\n");

    auto render = [&] (bool churn)
    {
        Sampler s;
        s.prepare (48000.0, 128);
        const int a = s.addChannel().value;
        REQUIRE (s.loadInstrument (a, inst, 0, true).ok());
        s.setChannelMidiChannel (a, 0);

        juce::AudioBuffer<float> out (2, 48000), scratch (2, 128);
        juce::MidiBuffer midi;
        std::vector<int> extra;
        for (int pos = 0, block = 0; pos < out.getNumSamples(); pos += 128, ++block)
        {
            midi.clear();
            if (block == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 69, (juce::uint8) 100), 0);
            if (churn && block % 8 == 3)
            {
                const int ch = s.addChannel().value;          // the only note-on was in block 0, so new channels stay silent
                REQUIRE (s.loadInstrument (ch, inst, 0, (block / 8) % 2 == 0).ok());   // alternate modal and background loads
                s.setChannelMidiChannel (ch, 15);
                extra.push_back (ch);
            }
            if (churn && block % 8 == 7 && extra.size() > 2)
            {
                REQUIRE (s.removeChannel (extra.front()).ok());
                extra.erase (extra.begin());
            }
            s.pump();
            s.collectGarbage (false);
            std::array<std::array<float*, 2>, kNumOutputBuses> outputs {};
            outputs[0] = { scratch.getWritePointer (0), scratch.getWritePointer (1) };
            s.process (outputs, 128, midi);
            out.copyFrom (0, pos, scratch, 0, 0, 128);
            out.copyFrom (1, pos, scratch, 1, 0, 128);
        }
        s.waitForLoads (5000);
        return out;
    };

    const auto clean = render (false);
    const auto churned = render (true);
    REQUIRE (clean.getMagnitude (0, 0, clean.getNumSamples()) > 0.1f);
    float maxDiff = 0.0f;
    for (int i = 0; i < clean.getNumSamples(); ++i)
        maxDiff = std::max (maxDiff, std::abs (clean.getSample (0, i) - churned.getSample (0, i)));
    CHECK (maxDiff == 0.0f);
}

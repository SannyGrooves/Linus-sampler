// Golden render test (Phase 1 acceptance): a fixed MIDI phrase through the generated demo instruments must match
// the stored reference within a documented tolerance (docs/TESTING.md).
// Regenerate the reference after an intentional sound change with:  LINUS_UPDATE_GOLDEN=1 ./LinusTests "[golden]"

#include <catch2/catch_test_macros.hpp>

#include "support/Fixtures.h"

using namespace linus;
using namespace linus::test;

static constexpr float kMaxAbsDiff = 2.0e-3f;   // per sample
static constexpr double kMaxRmsDiff = 1.0e-4;

static juce::File goldenFile()
{
    return juce::File (LINUS_SOURCE_DIR).getChildFile ("tests/golden/demo-phrase.wav");
}

TEST_CASE ("Golden render of the demo phrase matches the reference", "[golden]")
{
    juce::ScopedJuceInitialiser_GUI init;
    Fixtures fx ("golden");
    auto dir = demo::install (fx.dir.getChildFile ("demo"));

    Sampler s;
    s.prepare (48000.0, 128);
    s.setVoiceLimit (24);
    const int keys = s.addChannel().value;
    const int drums = s.addChannel().value;
    REQUIRE (s.loadInstrument (keys, demo::keysFile (dir), 0, true).ok());
    REQUIRE (s.loadInstrument (drums, demo::drumsFile (dir), 0, true).ok());
    s.setChannelMidiChannel (keys, 0);
    s.setChannelMidiChannel (drums, 9);
    s.setChannelVolume (drums, 0.7f);

    juce::MidiMessageSequence seq;
    auto add = [&seq] (double t, juce::MidiMessage m) { seq.addEvent (m.withTimeStamp (t)); };
    const int chord1[] = { 48, 55, 60, 64 }, chord2[] = { 45, 52, 57, 60 };
    for (int k : chord1) { add (0.0, juce::MidiMessage::noteOn (1, k, (juce::uint8) 90)); add (0.9, juce::MidiMessage::noteOff (1, k)); }
    add (0.5, juce::MidiMessage::controllerEvent (1, 64, 127));
    for (int k : chord2) { add (1.0, juce::MidiMessage::noteOn (1, k, (juce::uint8) 60)); add (1.4, juce::MidiMessage::noteOff (1, k)); }
    add (1.8, juce::MidiMessage::controllerEvent (1, 64, 0));
    add (2.0, juce::MidiMessage::pitchWheel (1, 12000));
    add (2.0, juce::MidiMessage::noteOn (1, 72, (juce::uint8) 120));
    add (2.4, juce::MidiMessage::noteOff (1, 72));
    for (int i = 0; i < 8; ++i)
    {
        const double t = i * 0.3;
        add (t, juce::MidiMessage::noteOn (10, i % 2 == 0 ? 36 : 38, (juce::uint8) 110));
        add (t + 0.15, juce::MidiMessage::noteOn (10, i == 5 ? 46 : 42, (juce::uint8) 80));
    }
    seq.sort();

    auto out = renderOffline (s, seq, 48000.0, 128, 0.6);
    REQUIRE (out.getMagnitude (0, out.getNumSamples()) > 0.05f);

    auto ref = goldenFile();
    if (juce::SystemStats::getEnvironmentVariable ("LINUS_UPDATE_GOLDEN", {}) == "1")
    {
        ref.getParentDirectory().createDirectory();
        ref.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (ref.createOutputStream());
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), 48000.0, 2, 32, {}, 0));
        REQUIRE (w != nullptr);   // 32-bit float: the phrase peaks above 1.0, which 24-bit integer would clip
        os.release();
        w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
        WARN ("Golden reference updated: " << ref.getFullPathName());
        return;
    }

    REQUIRE (ref.existsAsFile());
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (ref.createInputStream().release(), true));
    REQUIRE (reader != nullptr);
    REQUIRE ((int) reader->lengthInSamples == out.getNumSamples());
    juce::AudioBuffer<float> expected (2, out.getNumSamples());
    reader->read (&expected, 0, out.getNumSamples(), 0, true, true);

    float maxDiff = 0.0f;
    double sumSq = 0.0;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < out.getNumSamples(); ++i)
        {
            const float d = std::abs (out.getSample (c, i) - expected.getSample (c, i));
            maxDiff = juce::jmax (maxDiff, d);
            sumSq += (double) d * d;
        }
    const double rms = std::sqrt (sumSq / (2.0 * out.getNumSamples()));
    INFO ("max diff " << maxDiff << ", rms diff " << rms);
    CHECK (maxDiff < kMaxAbsDiff);
    CHECK (rms < kMaxRmsDiff);
}

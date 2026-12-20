#pragma once

#include "content/DemoContent.h"
#include "control/OfflineRender.h"
#include "control/Sampler.h"

#include <cmath>

namespace linus::test
{

/** Temporary folder with generated instruments (all fixtures are created by code, nothing third-party). */
struct Fixtures
{
    juce::File dir;

    explicit Fixtures (const juce::String& name = "fixtures")
    {
        dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                  .getChildFile ("linus-tests-" + name + "-" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)));
        dir.createDirectory();
    }
    ~Fixtures() { dir.deleteRecursively(); }

    static std::vector<float> sine (double hz, double seconds, double sr = 48000.0, float amp = 0.5f)
    {
        std::vector<float> d ((size_t) (seconds * sr));
        for (size_t i = 0; i < d.size(); ++i) d[i] = amp * (float) std::sin (2.0 * juce::MathConstants<double>::pi * hz * (double) i / sr);
        return d;
    }

    /** WAV file with a sine; returns the file. */
    juce::File wav (const juce::String& name, double hz, double seconds, int sr = 48000, int loopStart = -1, int loopEnd = -1, float amp = 0.5f)
    {
        auto f = dir.getChildFile (name);
        demo::writeWav (f, sine (hz, seconds, sr, amp), sr, loopStart, loopEnd);
        return f;
    }

    juce::File sfz (const juce::String& name, const juce::String& text)
    {
        auto f = dir.getChildFile (name);
        f.getParentDirectory().createDirectory();
        f.replaceWithText (text);
        return f;
    }

    /** A sine instrument: one sample at A4 (440 Hz) mapped across the keyboard. */
    juce::File sineInstrument (const juce::String& extraOpcodes = {}, double seconds = 2.0)
    {
        wav ("a440.wav", 440.0, seconds);
        return sfz ("sine.sfz", "<region> sample=a440.wav pitch_keycenter=69 " + extraOpcodes + "\n");
    }
};

/** Counts zero crossings (rising) per second in a range. */
inline double estimateFrequency (const juce::AudioBuffer<float>& b, int start, int end, double sr, int ch = 0)
{
    REQUIRE (end <= b.getNumSamples());   // never read past the rendered audio
    const float* d = b.getReadPointer (ch);
    int crossings = 0;
    for (int i = start + 1; i < end; ++i) if (d[i - 1] <= 0.0f && d[i] > 0.0f) ++crossings;
    return crossings * sr / (end - start);
}

/** Largest absolute difference between consecutive samples: a click detector. */
inline float maxStep (const juce::AudioBuffer<float>& b, int ch, int start = 1, int end = -1)
{
    const float* d = b.getReadPointer (ch);
    if (end < 0) end = b.getNumSamples();
    float m = 0.0f;
    for (int i = juce::jmax (1, start); i < end; ++i) m = juce::jmax (m, std::abs (d[i] - d[i - 1]));
    return m;
}

inline juce::MidiMessageSequence notes (std::initializer_list<std::tuple<double, double, int, int>> list, int channel = 1)
{
    juce::MidiMessageSequence s;
    for (auto& [on, off, key, vel] : list)
    {
        s.addEvent (juce::MidiMessage::noteOn (channel, key, (juce::uint8) vel).withTimeStamp (on));
        s.addEvent (juce::MidiMessage::noteOff (channel, key).withTimeStamp (off));
    }
    s.sort();
    s.updateMatchedPairs();
    return s;
}

/** Prepares a sampler with one channel holding `file` (modal load). Returns the channel id. */
inline int loadInto (Sampler& s, const juce::File& file, int index = 0, double sr = 48000.0)
{
    s.prepare (sr, 512);
    const int ch = s.addChannel().value;
    auto r = s.loadInstrument (ch, file, index, true);
    if (r.failed()) throw std::runtime_error (r.message());
    return ch;
}

} // namespace linus::test

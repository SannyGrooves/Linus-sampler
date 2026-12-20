#pragma once

#include "control/Sampler.h"

namespace linus
{

struct RenderStats
{
    double renderSeconds = 0.0;   // wall-clock time spent in process()
    double audioSeconds = 0.0;
    int peakVoices = 0;
    juce::uint64 underruns = 0;
    double realtimeFactor() const { return renderSeconds > 0 ? audioSeconds / renderSeconds : 0.0; }
};

/** Renders a MIDI sequence (timestamps in seconds) through the sampler's main bus, block by block, exactly as a
    host would. Used by tools/render-cli, the golden tests and the benchmarks. */
juce::AudioBuffer<float> renderOffline (Sampler& sampler, const juce::MidiMessageSequence& sequence, double sampleRate,
                                        int blockSize, double tailSeconds, RenderStats* stats = nullptr,
                                        double maxSpeed = 0.0 /* x real time; 0 = as fast as possible */);

} // namespace linus

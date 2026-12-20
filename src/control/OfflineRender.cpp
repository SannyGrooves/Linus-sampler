#include "control/OfflineRender.h"

namespace linus
{

juce::AudioBuffer<float> renderOffline (Sampler& sampler, const juce::MidiMessageSequence& seq, double sr, int block,
                                        double tail, RenderStats* stats, double maxSpeed)
{
    const double length = (seq.getNumEvents() > 0 ? seq.getEndTime() : 0.0) + tail;
    const int total = (int) std::ceil (length * sr);
    juce::AudioBuffer<float> out (2, juce::jmax (1, total));
    out.clear();

    sampler.prepare (sr, block);
    sampler.getEngine().resetPeakVoices();
    const auto underrunsBefore = sampler.getEngine().streamer().underruns.load();

    juce::MidiBuffer midi;
    midi.ensureSize (4096);
    int next = 0;
    double busy = 0.0;
    juce::AudioBuffer<float> scratch (2, block);
    const double start = juce::Time::getMillisecondCounterHiRes();

    for (int pos = 0; pos < total; pos += block)
    {
        const int n = juce::jmin (block, total - pos);
        midi.clear();
        while (next < seq.getNumEvents())
        {
            const auto& m = seq.getEventPointer (next)->message;
            const int at = (int) std::llround (m.getTimeStamp() * sr);
            if (at >= pos + n) break;
            midi.addEvent (m, juce::jmax (0, at - pos));
            ++next;
        }
        std::array<std::array<float*, 2>, kNumOutputBuses> outputs {};
        outputs[0] = { scratch.getWritePointer (0), scratch.getWritePointer (1) };
        const auto t0 = juce::Time::getHighResolutionTicks();
        sampler.process (outputs, n, midi);
        busy += juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
        out.copyFrom (0, pos, scratch, 0, 0, n);
        out.copyFrom (1, pos, scratch, 1, 0, n);
        if (maxSpeed > 0.0)
        {
            const double due = start + 1000.0 * (pos + n) / sr / maxSpeed;
            const double now = juce::Time::getMillisecondCounterHiRes();
            if (due > now) juce::Thread::sleep ((int) (due - now));
        }
    }

    if (stats != nullptr)
    {
        stats->renderSeconds = busy;
        stats->audioSeconds = total / sr;
        stats->peakVoices = sampler.getEngine().peakVoices.load();
        stats->underruns = sampler.getEngine().streamer().underruns.load() - underrunsBefore;
    }
    return out;
}

} // namespace linus

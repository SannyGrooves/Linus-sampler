#include "engine/Instrument.h"

#include <set>

namespace linus
{

size_t Instrument::memoryBytes() const
{
    std::set<const SampleData*> seen;
    size_t n = 0;
    for (auto& r : regions)
        if (r.sample != nullptr && seen.insert (r.sample.get()).second)
            n += r.sample->memoryBytes();
    return n;
}

bool Instrument::hasReleaseTriggers() const
{
    for (auto& r : regions) if (r.trigger == Trigger::release) return true;
    return false;
}

void Instrument::computeBindings()
{
    info.keyBindings.reset();
    info.keyswitchBindings.reset();
    for (auto& r : regions)
        for (int k = juce::jmax (0, r.loKey); k <= juce::jmin (127, r.hiKey); ++k)
            info.keyBindings.set ((size_t) k);
    if (swLoKey >= 0 && swHiKey >= swLoKey)
        for (int k = swLoKey; k <= juce::jmin (127, swHiKey); ++k)
        {
            info.keyswitchBindings.set ((size_t) k);
            info.keyBindings.reset ((size_t) k);
        }
    maxSeqLength = 1;
    for (auto& r : regions) maxSeqLength = juce::jmax (maxSeqLength, r.seqLength);
}

} // namespace linus

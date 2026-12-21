#pragma once

#include "engine/SampleData.h"
#include "engine/Types.h"

#include <bitset>
#include <vector>

namespace linus
{

enum class LoopMode { none, oneShot, continuous, sustain };
enum class Trigger { attack, release };
enum class FilterType { none, lowpass, highpass, bandpass };

/** One playable zone of an instrument. Filled by the format loaders (SFZ, SF2), immutable afterwards. */
struct Region
{
    SampleDataPtr sample;

    int loKey = 0, hiKey = 127;
    int loVel = 1, hiVel = 127;
    int pitchKeycenter = 60;
    float pitchKeytrack = 100.0f;   // cents per key
    float tuneCents = 0.0f;         // includes transpose * 100
    float volumeDb = 0.0f;
    float pan = 0.0f;               // -100 .. 100
    float ampVeltrack = 100.0f;     // percent

    // Amplitude envelope (seconds, sustain 0..1)
    float egDelay = 0.0f, egAttack = 0.001f, egHold = 0.0f, egDecay = 0.0f, egSustain = 1.0f, egRelease = 0.05f;

    LoopMode loopMode = LoopMode::none;
    juce::int64 loopStart = -1, loopEnd = -1; // inclusive end, in sample frames
    juce::int64 offset = 0;
    juce::int64 end = -1;                      // last frame to play (-1 = sample end)

    Trigger trigger = Trigger::attack;

    int seqLength = 1, seqPosition = 1;        // round robin
    float loRand = 0.0f, hiRand = 1.0f;

    // Keyswitches (F-09)
    int swLast = -1;                            // only plays if this keyswitch was pressed last

    // Exclusive groups ("hi-hat choke")
    int group = 0, offBy = 0;

    FilterType filterType = FilterType::none;
    float cutoffHz = 20000.0f;
    float resonanceDb = 0.0f;

    bool matches (int key, int vel) const noexcept { return key >= loKey && key <= hiKey && vel >= loVel && vel <= hiVel; }
};

/** Metadata for one instrument inside a file (F-09). */
struct InstrumentInfo
{
    juce::String name;
    juce::String formatFamily;   // "SFZ", "SF2", "GIG"
    juce::String formatVersion;
    juce::String product;
    juce::String artists;
    juce::String description;
    bool isDrum = false;
    int bank = -1, program = -1;     // SoundFont preset bank and program, -1 for other formats
    std::bitset<128> keyBindings;
    std::bitset<128> keyswitchBindings;
};

/** A loaded instrument. Immutable once handed to the engine. */
struct Instrument
{
    InstrumentInfo info;
    juce::File file;
    int index = 0;
    std::vector<Region> regions;
    int swLoKey = -1, swHiKey = -1;  // keyswitch key range
    int swDefault = -1;
    int maxSeqLength = 1;

    size_t memoryBytes() const;
    bool hasReleaseTriggers() const;
    void computeBindings();          // fills info.keyBindings / keyswitchBindings from regions
};

using InstrumentPtr = std::shared_ptr<const Instrument>;

} // namespace linus

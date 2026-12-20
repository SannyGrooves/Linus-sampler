#pragma once

#include "engine/Types.h"

#include <juce_data_structures/juce_data_structures.h>

#include <map>
#include <vector>

namespace linus
{

/** One MIDI instrument map entry (F-20). */
struct MapEntry
{
    juce::String engine = "sfz";
    juce::File file;
    int index = 0;
    float volume = 1.0f;                  // per-entry linear gain
    LoadMode mode = LoadMode::onDemand;
    juce::String name;
};

struct InstrumentMap
{
    int id = 0;
    juce::String name;
    std::map<std::pair<int, int>, MapEntry> entries;   // (bank 0..16383, program 0..127)
};

/** MIDI instrument maps: bank select + program change -> instrument (F-20). Message thread only.
    Unlike LinuxSampler, maps are saved with the session (development-prompt Phase 6). */
class InstrumentMaps
{
public:
    int addMap (const juce::String& name);
    bool removeMap (int id);
    void removeAll();
    bool renameMap (int id, const juce::String& name);
    bool setDefaultMap (int id);
    int defaultMap() const noexcept { return defaultId; }

    std::vector<int> ids() const;
    InstrumentMap* get (int id);
    const InstrumentMap* get (int id) const;

    bool map (int id, int bank, int program, const MapEntry& entry);
    bool unmap (int id, int bank, int program);
    bool clear (int id);             // keeps the map and its name
    void clearAll();
    const MapEntry* find (int id, int bank, int program) const;

    /** Resolves a channel's map setting (NONE / DEFAULT / id) to a map id, or -1. */
    int resolve (int channelSetting) const;

    juce::ValueTree toValueTree() const;
    void fromValueTree (const juce::ValueTree& t);

private:
    std::map<int, InstrumentMap> maps;
    int nextId = 0;
    int defaultId = -1;
};

} // namespace linus

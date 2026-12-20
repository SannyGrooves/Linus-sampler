#pragma once

#include "control/Sampler.h"

#include <juce_data_structures/juce_data_structures.h>

namespace linus::session
{

/** Version of the state format. 1 = Phase 0 (envelope only), 2 = full session. Older versions load. */
constexpr int kStateVersion = 2;

/** Serialises everything: global settings, effects, chains, MIDI instrument maps, channels and FX sends (F-23).
    `extra` is stored as-is (UI and app settings). */
juce::ValueTree save (const Sampler& sampler, const juce::ValueTree& extra = {});

/** Restores a session. Instruments load in the background unless `modal`. Files that are missing are
    remembered on their channel so the UI can offer to relink them. Returns the `extra` subtree. */
juce::ValueTree load (Sampler& sampler, const juce::ValueTree& state, bool modal = false);

bool saveToFile (const Sampler& sampler, const juce::File& file, const juce::ValueTree& extra = {});
juce::ValueTree loadFromFile (Sampler& sampler, const juce::File& file, juce::String& error, bool modal = false);

} // namespace linus::session

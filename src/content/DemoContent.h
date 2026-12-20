#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <vector>

namespace linus
{

/** Minimal SoundFont 2 writer (used for the demo set and for tests). One instrument per preset. */
struct Sf2Writer
{
    struct Sample { juce::String name; std::vector<juce::int16> data; int sampleRate = 44100; int rootKey = 60; int loopStart = 0, loopEnd = 0; };
    struct Zone { int sample = 0; int loKey = 0, hiKey = 127, loVel = 0, hiVel = 127; bool loop = false; int pan = 0; int attenuationCb = 0;
                  int releaseTimecents = -12000; int exclusiveClass = 0; int overridingRootKey = -1; };
    struct Preset { juce::String name; int bank = 0, program = 0; std::vector<Zone> zones; };

    juce::String name = "Linus Sampler";
    std::vector<Sample> samples;
    std::vector<Preset> presets;

    bool write (const juce::File& file) const;
};

/** Generated demo instruments so the sampler makes sound right after installation (no third-party samples). */
namespace demo
{
    juce::File defaultFolder();                         // <user app data>/LinusSampler/Demo
    /** Creates the demo instruments if they don't exist yet. Returns the folder. */
    juce::File install (const juce::File& folder, bool overwrite = false);
    juce::File keysFile (const juce::File& folder);     // "Linus Demo Keys.sfz"
    juce::File padFile (const juce::File& folder);
    juce::File drumsFile (const juce::File& folder);
    juce::File stringsFile (const juce::File& folder);  // keyswitched
    juce::File soundFontFile (const juce::File& folder);

    /** Writes a mono 16-bit WAV (optionally with a smpl loop). */
    bool writeWav (const juce::File& file, const std::vector<float>& data, int sampleRate, int loopStart = -1, int loopEnd = -1);
}

} // namespace linus

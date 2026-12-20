#pragma once

#include <atomic>

#include <juce_audio_formats/juce_audio_formats.h>

#include <map>
#include <memory>
#include <mutex>

namespace linus
{

/** Immutable audio data for one sample (F-07).

    Small samples, looped samples and SoundFont samples are held completely in RAM.
    Large one-shot files are "streamed": only the first `preloadFrames` live in RAM and the
    DiskStreamer reads the rest on demand (D-010). Never modified after loading. */
struct SampleData
{
    juce::String name;
    juce::File file;              // source file (for streaming and relinking)
    juce::int64 fileOffsetFrames = 0; // first frame inside the file (always 0 for WAV/FLAC/AIFF)
    double sampleRate = 44100.0;
    int numChannels = 1;          // 1 or 2
    juce::int64 totalFrames = 0;  // full length
    int preloadFrames = 0;        // frames held in `ram`
    bool streamed = false;        // true if totalFrames > preloadFrames
    juce::AudioBuffer<float> ram; // numChannels x (preloadFrames + 4 guard frames)

    // Loop points stored in the file itself (e.g. WAV smpl chunk), -1 if none.
    juce::int64 fileLoopStart = -1, fileLoopEnd = -1;

    size_t memoryBytes() const noexcept { return (size_t) ram.getNumChannels() * (size_t) ram.getNumSamples() * sizeof (float); }
};

using SampleDataPtr = std::shared_ptr<const SampleData>;

/** Process-wide cache of loaded samples, shared by every plugin instance in the host (F-03).
    Thread-safe; used from loader threads only, never from the audio thread. */
class SamplePool
{
public:
    static SamplePool& instance();

    struct Options
    {
        int preloadFrames = 32768;      // frames kept in RAM for streamed samples (D-010)
        juce::int64 streamThresholdFrames = 262144; // files longer than this are streamed
        bool allowStreaming = true;
        bool forceRam = false;          // e.g. looped regions
    };

    /** Loads (or returns the cached) sample for an audio file. Returns nullptr and sets `error` on failure. */
    SampleDataPtr getOrLoadFile (const juce::File& file, const Options& options, juce::String& error);

    /** How many times opening a file had to be retried (diagnostics). */
    std::atomic<int> openRetries { 0 };

    /** Registers a sample created in memory (e.g. from a SoundFont). Not cached by path. */
    static SampleDataPtr makeFromBuffer (juce::String name, juce::AudioBuffer<float>&& data, double sampleRate,
                                         juce::int64 loopStart = -1, juce::int64 loopEnd = -1);

    juce::AudioFormatManager& formats() { return formatManager; }

    size_t cachedSampleCount();
    size_t cachedBytes();
    void purgeUnused();

private:
    SamplePool();
    struct Key
    {
        juce::String path; bool streamed;
        bool operator< (const Key& o) const { return path != o.path ? path < o.path : streamed < o.streamed; }
    };
    std::mutex mutex;
    std::map<Key, std::weak_ptr<const SampleData>> cache;
    juce::AudioFormatManager formatManager;
};

} // namespace linus

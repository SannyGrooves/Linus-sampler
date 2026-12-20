#include "engine/SampleData.h"

namespace linus
{

static constexpr int kGuardFrames = 4; // extra frames so interpolation can read past the end safely

SamplePool& SamplePool::instance()
{
    static SamplePool pool;
    return pool;
}

SamplePool::SamplePool()
{
    formatManager.registerBasicFormats(); // WAV, AIFF, FLAC, Ogg Vorbis (+ platform codecs)
}

SampleDataPtr SamplePool::getOrLoadFile (const juce::File& file, const Options& options, juce::String& error)
{
    // On Windows another process (for example real-time antivirus scanning a file that was just written) can hold a
    // file briefly, so opening is retried a few times before giving up. This runs on loader threads, never on the audio thread.
    std::unique_ptr<juce::AudioFormatReader> reader;
    for (int attempt = 0;; ++attempt)
    {
        reader.reset (formatManager.createReaderFor (file));
        if (reader != nullptr || attempt >= 6 || ! file.existsAsFile()) break;
        openRetries.fetch_add (1);
        juce::Thread::sleep (15 << attempt);   // 15, 30, ... 480 ms: about 1 s in total
    }
    if (reader == nullptr)
    {
        juce::String why;
        if (! file.existsAsFile())
            why = "the file doesn't exist";
        else
        {
            juce::FileInputStream in (file);
            why = in.openedOk() ? "not a supported audio format (" + juce::String (file.getSize()) + " bytes)"
                                : "couldn't open it: " + in.getStatus().getErrorMessage();
        }
        error = "Can't read audio file: " + file.getFullPathName() + " (" + why + ")";
        return nullptr;
    }

    const auto total = reader->lengthInSamples;
    const bool stream = options.allowStreaming && ! options.forceRam && total > options.streamThresholdFrames;

    const Key key { file.getFullPathName(), stream };
    {
        std::lock_guard<std::mutex> lock (mutex);
        auto it = cache.find (key);
        if (it != cache.end())
            if (auto existing = it->second.lock())
                return existing;
    }

    auto sd = std::make_shared<SampleData>();
    sd->name = file.getFileNameWithoutExtension();
    sd->file = file;
    sd->sampleRate = reader->sampleRate > 0 ? reader->sampleRate : 44100.0;
    sd->numChannels = juce::jlimit (1, 2, (int) reader->numChannels);
    sd->totalFrames = total;
    sd->streamed = stream;
    sd->preloadFrames = (int) (stream ? juce::jmin ((juce::int64) options.preloadFrames, total) : total);

    sd->ram.setSize (sd->numChannels, sd->preloadFrames + kGuardFrames);
    sd->ram.clear();
    reader->read (&sd->ram, 0, sd->preloadFrames, 0, true, sd->numChannels > 1);

    // Loop points from the file's metadata (WAV smpl chunk via JUCE metadata keys).
    const auto& md = reader->metadataValues;
    if (md.getValue ("NumSampleLoops", "0").getIntValue() > 0)
    {
        sd->fileLoopStart = md.getValue ("Loop0Start", "-1").getLargeIntValue();
        sd->fileLoopEnd   = md.getValue ("Loop0End", "-1").getLargeIntValue();
    }

    std::lock_guard<std::mutex> lock (mutex);
    cache[key] = sd;
    return sd;
}

SampleDataPtr SamplePool::makeFromBuffer (juce::String name, juce::AudioBuffer<float>&& data, double sampleRate,
                                          juce::int64 loopStart, juce::int64 loopEnd)
{
    auto sd = std::make_shared<SampleData>();
    sd->name = std::move (name);
    sd->sampleRate = sampleRate;
    sd->numChannels = juce::jlimit (1, 2, data.getNumChannels());
    sd->totalFrames = data.getNumSamples();
    sd->preloadFrames = data.getNumSamples();
    sd->streamed = false;
    sd->ram.setSize (sd->numChannels, sd->preloadFrames + kGuardFrames);
    sd->ram.clear();
    for (int c = 0; c < sd->numChannels; ++c)
        sd->ram.copyFrom (c, 0, data, c, 0, data.getNumSamples());
    sd->fileLoopStart = loopStart;
    sd->fileLoopEnd = loopEnd;
    return sd;
}

size_t SamplePool::cachedSampleCount()
{
    std::lock_guard<std::mutex> lock (mutex);
    size_t n = 0;
    for (auto& [k, w] : cache) if (! w.expired()) ++n;
    return n;
}

size_t SamplePool::cachedBytes()
{
    std::lock_guard<std::mutex> lock (mutex);
    size_t n = 0;
    for (auto& [k, w] : cache) if (auto s = w.lock()) n += s->memoryBytes();
    return n;
}

void SamplePool::purgeUnused()
{
    std::lock_guard<std::mutex> lock (mutex);
    for (auto it = cache.begin(); it != cache.end();)
        it = it->second.expired() ? cache.erase (it) : std::next (it);
}

} // namespace linus

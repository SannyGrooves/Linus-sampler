#include "engine/DiskStreamer.h"

namespace linus
{

static constexpr int kChunkFrames = 4096;

DiskStreamer::DiskStreamer()
    : juce::Thread ("Linus disk streamer"), streams ((size_t) kStreamPoolSize)
{
    storage.assign ((size_t) kStreamPoolSize * 2 * DiskStream::kRingFrames, 0.0f);
    for (int i = 0; i < kStreamPoolSize; ++i)
    {
        streams[(size_t) i].ring[0] = storage.data() + (size_t) i * 2 * DiskStream::kRingFrames;
        streams[(size_t) i].ring[1] = streams[(size_t) i].ring[0] + DiskStream::kRingFrames;
    }
    temp.setSize (2, kChunkFrames);
}

DiskStreamer::~DiskStreamer() { stop(); }

void DiskStreamer::start()
{
    if (! isThreadRunning())
        startThread (juce::Thread::Priority::high);
}

void DiskStreamer::stop() { stopThread (2000); }

int DiskStreamer::claim (const SampleData* sample, juce::int64 startFrame, juce::int64 endFrame) noexcept
{
    for (int i = 0; i < kStreamPoolSize; ++i)
    {
        auto& s = streams[(size_t) i];
        int expected = DiskStream::free;
        if (s.state.compare_exchange_strong (expected, DiskStream::claimed, std::memory_order_acq_rel))
        {
            s.sample = sample;
            s.endFrame = endFrame;
            s.written.store (startFrame, std::memory_order_relaxed);
            s.consumed.store (startFrame, std::memory_order_relaxed);
            s.state.store (DiskStream::active, std::memory_order_release);
            return i;
        }
    }
    return -1;
}

void DiskStreamer::close (int slot) noexcept
{
    if (slot >= 0 && slot < kStreamPoolSize)
        streams[(size_t) slot].state.store (DiskStream::closing, std::memory_order_release);
}

int DiskStreamer::activeCount() const noexcept
{
    int n = 0;
    for (auto& s : streams) if (s.state.load (std::memory_order_relaxed) == DiskStream::active) ++n;
    return n;
}

float DiskStreamer::fillPercent (int slot) const noexcept
{
    auto& s = streams[(size_t) slot];
    const auto fill = s.written.load() - s.consumed.load();
    return juce::jlimit (0.0f, 100.0f, 100.0f * (float) fill / (float) DiskStream::kRingFrames);
}

juce::AudioFormatReader* DiskStreamer::readerFor (const SampleData& sd)
{
    const auto key = sd.file.getFullPathName();
    auto it = readers.find (key);
    if (it == readers.end())
    {
        OpenReader r;
        r.reader.reset (SamplePool::instance().formats().createReaderFor (sd.file));
        it = readers.emplace (key, std::move (r)).first;
    }
    it->second.lastUse = juce::Time::getMillisecondCounter();
    return it->second.reader.get();
}

bool DiskStreamer::service (DiskStream& s)
{
    const auto written = s.written.load (std::memory_order_relaxed);
    const auto consumed = s.consumed.load (std::memory_order_acquire);
    if (written >= s.endFrame)
        return false;
    const auto free = (juce::int64) DiskStream::kRingFrames - (written - consumed);
    if (free < kChunkFrames)
        return false;

    auto* reader = readerFor (*s.sample);
    const int n = (int) juce::jmin ((juce::int64) kChunkFrames, s.endFrame - written);
    if (reader == nullptr)
    {
        // File vanished: feed silence so the voice ends cleanly instead of glitching.
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) s.ring[c][(written + i) & DiskStream::kRingMask] = 0.0f;
    }
    else
    {
        const int chans = s.sample->numChannels;
        reader->read (&temp, 0, n, s.sample->fileOffsetFrames + written, true, chans > 1);
        for (int c = 0; c < 2; ++c)
        {
            const float* src = temp.getReadPointer (juce::jmin (c, chans - 1));
            float* dst = s.ring[c];
            for (int i = 0; i < n; ++i) dst[(written + i) & DiskStream::kRingMask] = src[i];
        }
    }

    if (const int t = throttleMicros.load(); t > 0)
        juce::Thread::sleep (juce::jmax (1, t / 1000));

    s.written.store (written + n, std::memory_order_release);
    return true;
}

void DiskStreamer::run()
{
    while (! threadShouldExit())
    {
        bool didWork = false;
        for (auto& s : streams)
        {
            const int st = s.state.load (std::memory_order_acquire);
            if (st == DiskStream::closing)
                s.state.store (DiskStream::free, std::memory_order_release);
            else if (st == DiskStream::active)
                didWork |= service (s);
        }

        // Close readers nobody has used for a while.
        const auto now = juce::Time::getMillisecondCounter();
        for (auto it = readers.begin(); it != readers.end();)
            it = (now - it->second.lastUse > 10000) ? readers.erase (it) : std::next (it);

        if (! didWork)
            wait (2);
    }
}

} // namespace linus

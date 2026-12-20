#pragma once

#include "engine/SampleData.h"
#include "engine/Types.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <map>
#include <memory>
#include <vector>

namespace linus
{

/** One disk stream: a lock-free single-producer (streaming thread) / single-consumer (voice) ring buffer.

    Lifecycle (state): free -> active (claimed + set up by the audio thread) -> closing (voice finished)
    -> free (released by the streaming thread). Only the streaming thread moves closing -> free, so a slot
    is never reused while the streamer may still be writing into it. (F-07) */
struct DiskStream
{
    static constexpr int kRingFrames = 16384;          // power of two
    static constexpr int kRingMask = kRingFrames - 1;

    enum State : int { free = 0, claimed = 1, active = 2, closing = 3 };

    std::atomic<int> state { free };
    const SampleData* sample = nullptr;                // valid while active (owner instrument outlives the voice)
    juce::int64 endFrame = 0;                          // stream up to this frame (exclusive)
    std::atomic<juce::int64> written { 0 };            // absolute frame index filled up to (exclusive)
    std::atomic<juce::int64> consumed { 0 };           // absolute frame index the voice no longer needs

    float* ring[2] = { nullptr, nullptr };             // points into DiskStreamer storage
};

/** Background thread that keeps every active DiskStream topped up from disk (F-07).
    The audio thread only claims/closes slots and reads ring buffers; it never blocks. */
class DiskStreamer final : private juce::Thread
{
public:
    DiskStreamer();
    ~DiskStreamer() override;

    void start();
    void stop();

    /** Audio thread: claim a free slot for `sample`, starting after its RAM preload. Returns -1 if none free. */
    int claim (const SampleData* sample, juce::int64 startFrame, juce::int64 endFrame) noexcept;
    /** Audio thread: the voice is done with this slot. */
    void close (int slot) noexcept;

    DiskStream& slot (int i) noexcept { return streams[(size_t) i]; }

    int activeCount() const noexcept;
    float fillPercent (int slot) const noexcept;

    std::atomic<juce::uint64> underruns { 0 };   // incremented by voices that ran out of data (KI-2)
    std::atomic<int> throttleMicros { 0 };       // test hook: simulate a slow disk

private:
    void run() override;
    bool service (DiskStream& s);
    juce::AudioFormatReader* readerFor (const SampleData& sd);

    std::vector<DiskStream> streams;
    std::vector<float> storage;
    juce::AudioBuffer<float> temp;

    struct OpenReader { std::unique_ptr<juce::AudioFormatReader> reader; juce::uint32 lastUse = 0; };
    std::map<juce::String, OpenReader> readers;   // streaming thread only
};

} // namespace linus

#pragma once

#include <cstddef>

namespace linus::test
{

/** Counts heap allocations and frees made on threads marked as "audio thread".

    The test executable replaces global operator new/delete (AllocGuard.cpp). Engine tests wrap
    their processBlock calls in a ScopedAudioThread and then REQUIRE(audioThreadAllocations() == 0).
    See development-prompt.md §3.4. */
struct AllocGuard
{
    static void reset() noexcept;
    static std::size_t audioThreadAllocations() noexcept;
    static std::size_t audioThreadFrees() noexcept;
    static bool isAudioThread() noexcept;

    static void enterAudioThread() noexcept;
    static void leaveAudioThread() noexcept;
};

/** RAII marker: the current thread counts as the audio thread for this scope. */
struct ScopedAudioThread
{
    ScopedAudioThread() noexcept { AllocGuard::enterAudioThread(); }
    ~ScopedAudioThread() noexcept { AllocGuard::leaveAudioThread(); }
    ScopedAudioThread (const ScopedAudioThread&) = delete;
    ScopedAudioThread& operator= (const ScopedAudioThread&) = delete;
};

} // namespace linus::test

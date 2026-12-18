#include <catch2/catch_test_macros.hpp>

#include "support/AllocGuard.h"

#include <cstdint>
#include <new>

using linus::test::AllocGuard;
using linus::test::ScopedAudioThread;

// Explicit ::operator new / ::operator delete calls are used on purpose: optimisers may elide
// new-expression/delete pairs (C++14 allocation elision), but never explicit operator calls.

TEST_CASE ("AllocGuard ignores allocations outside the audio thread", "[allocguard]")
{
    AllocGuard::reset();
    void* p = ::operator new (64);
    ::operator delete (p);
    REQUIRE (AllocGuard::audioThreadAllocations() == 0);
    REQUIRE (AllocGuard::audioThreadFrees() == 0);
}

TEST_CASE ("AllocGuard detects allocations on the audio thread", "[allocguard]")
{
    AllocGuard::reset();
    void* p = nullptr;
    {
        ScopedAudioThread audio;
        p = ::operator new (64);
    }
    ::operator delete (p);
    REQUIRE (AllocGuard::audioThreadAllocations() == 1);
    REQUIRE_FALSE (AllocGuard::isAudioThread());
}

TEST_CASE ("AllocGuard detects frees on the audio thread", "[allocguard]")
{
    void* p = ::operator new (64);
    AllocGuard::reset();
    {
        ScopedAudioThread audio;
        ::operator delete (p);
    }
    REQUIRE (AllocGuard::audioThreadFrees() == 1);
}

TEST_CASE ("AllocGuard counts aligned allocations", "[allocguard]")
{
    AllocGuard::reset();
    void* p = nullptr;
    {
        ScopedAudioThread audio;
        p = ::operator new (100, std::align_val_t { 64 });
    }
    REQUIRE (reinterpret_cast<std::uintptr_t> (p) % 64 == 0);
    ::operator delete (p, std::align_val_t { 64 });
    REQUIRE (AllocGuard::audioThreadAllocations() == 1);
}

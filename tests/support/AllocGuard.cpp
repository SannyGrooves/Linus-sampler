#include "AllocGuard.h"

#include <atomic>
#include <cstdlib>
#include <new>

#if defined(_MSC_VER)
 #include <malloc.h>
#endif

namespace
{
std::atomic<std::size_t> gAudioAllocs { 0 };
std::atomic<std::size_t> gAudioFrees  { 0 };
thread_local int tAudioDepth = 0;

inline void noteAlloc() noexcept
{
    if (tAudioDepth > 0)
        gAudioAllocs.fetch_add (1, std::memory_order_relaxed);
}

inline void noteFree (void* p) noexcept
{
    if (p != nullptr && tAudioDepth > 0)
        gAudioFrees.fetch_add (1, std::memory_order_relaxed);
}

void* allocOrThrow (std::size_t size)
{
    noteAlloc();
    if (size == 0) size = 1;
    if (void* p = std::malloc (size))
        return p;
    throw std::bad_alloc();
}

void* alignedAlloc (std::size_t size, std::size_t align) noexcept
{
    noteAlloc();
    if (size == 0) size = align;
   #if defined(_MSC_VER)
    return _aligned_malloc (size, align);
   #else
    size = (size + align - 1) / align * align;   // aligned_alloc needs a multiple of align
    return std::aligned_alloc (align, size);
   #endif
}

void alignedFree (void* p) noexcept
{
    noteFree (p);
   #if defined(_MSC_VER)
    _aligned_free (p);
   #else
    std::free (p);
   #endif
}
} // namespace

namespace linus::test
{
void AllocGuard::reset() noexcept
{
    gAudioAllocs.store (0);
    gAudioFrees.store (0);
}
std::size_t AllocGuard::audioThreadAllocations() noexcept { return gAudioAllocs.load(); }
std::size_t AllocGuard::audioThreadFrees() noexcept       { return gAudioFrees.load(); }
bool AllocGuard::isAudioThread() noexcept                 { return tAudioDepth > 0; }
void AllocGuard::enterAudioThread() noexcept              { ++tAudioDepth; }
void AllocGuard::leaveAudioThread() noexcept              { --tAudioDepth; }
} // namespace linus::test

// ---------------------------------------------------------------------------
// Global replacements (test executable only)
// ---------------------------------------------------------------------------
void* operator new (std::size_t size)   { return allocOrThrow (size); }
void* operator new[] (std::size_t size) { return allocOrThrow (size); }

void* operator new (std::size_t size, const std::nothrow_t&) noexcept
{
    noteAlloc();
    return std::malloc (size == 0 ? 1 : size);
}
void* operator new[] (std::size_t size, const std::nothrow_t&) noexcept
{
    noteAlloc();
    return std::malloc (size == 0 ? 1 : size);
}

void* operator new (std::size_t size, std::align_val_t al)
{
    if (void* p = alignedAlloc (size, static_cast<std::size_t> (al))) return p;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t size, std::align_val_t al)
{
    if (void* p = alignedAlloc (size, static_cast<std::size_t> (al))) return p;
    throw std::bad_alloc();
}
void* operator new (std::size_t size, std::align_val_t al, const std::nothrow_t&) noexcept
{
    return alignedAlloc (size, static_cast<std::size_t> (al));
}
void* operator new[] (std::size_t size, std::align_val_t al, const std::nothrow_t&) noexcept
{
    return alignedAlloc (size, static_cast<std::size_t> (al));
}

void operator delete (void* p) noexcept                        { noteFree (p); std::free (p); }
void operator delete[] (void* p) noexcept                      { noteFree (p); std::free (p); }
void operator delete (void* p, std::size_t) noexcept           { noteFree (p); std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept         { noteFree (p); std::free (p); }
void operator delete (void* p, const std::nothrow_t&) noexcept { noteFree (p); std::free (p); }
void operator delete[] (void* p, const std::nothrow_t&) noexcept { noteFree (p); std::free (p); }

void operator delete (void* p, std::align_val_t) noexcept                { alignedFree (p); }
void operator delete[] (void* p, std::align_val_t) noexcept              { alignedFree (p); }
void operator delete (void* p, std::size_t, std::align_val_t) noexcept   { alignedFree (p); }
void operator delete[] (void* p, std::size_t, std::align_val_t) noexcept { alignedFree (p); }
void operator delete (void* p, std::align_val_t, const std::nothrow_t&) noexcept   { alignedFree (p); }
void operator delete[] (void* p, std::align_val_t, const std::nothrow_t&) noexcept { alignedFree (p); }

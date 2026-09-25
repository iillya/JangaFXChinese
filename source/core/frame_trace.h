#pragma once
#ifdef EMBERGEN_PROFILE_BUILD
#include <windows.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <ostream>

namespace EmberGenProfile {
struct TraceSpan { LONGLONG start, end; DWORD thread; unsigned event; };
// Rendering never waits for disk or another producer. The worker drains a
// bounded queue; dropped spans and the finite file budget are explicit.
class TraceQueue {
    SRWLOCK lock = SRWLOCK_INIT;
    std::array<TraceSpan, 16384> spans{};
    size_t count = 0;
public:
    std::atomic<unsigned long long> dropped{0};
    void push(TraceSpan span) noexcept {
        if (!TryAcquireSRWLockExclusive(&lock)) { dropped.fetch_add(1, std::memory_order_relaxed); return; }
        if (count == spans.size()) dropped.fetch_add(1, std::memory_order_relaxed);
        else spans[count++] = span;
        ReleaseSRWLockExclusive(&lock);
    }
    size_t drain(TraceSpan* output, size_t capacity) noexcept {
        AcquireSRWLockExclusive(&lock);
        const size_t copied = count < capacity ? count : capacity;
        for (size_t i = 0; i < copied; ++i) output[i] = spans[i];
        if (count > copied) dropped.fetch_add(count - copied, std::memory_order_relaxed);
        count = 0;
        ReleaseSRWLockExclusive(&lock);
        return copied;
    }
};
inline TraceQueue traceQueue;
inline void trace(unsigned event, LONGLONG start, LONGLONG end) noexcept {
    traceQueue.push({start, end, GetCurrentThreadId(), event});
}
}
#endif

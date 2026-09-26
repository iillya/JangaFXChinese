#pragma once
#include <windows.h>
#include <psapi.h>
#include <array>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>
#include <cstring>
#include "frame_trace.h"
#include <memory>

namespace EmberGenProfile {
#ifdef EMBERGEN_PROFILE_BUILD
// Exported marker lets the packager reject diagnostic binaries regardless of filename.
extern "C" __declspec(dllexport) inline const char* EmberGenChineseProfileBuild() { return "diagnostic"; }
// Explicit, temporary developer profiling. No timers/counters/files in normal mode.
inline bool enabled = false;
inline bool glyphBuildAvailable = false;
inline bool glyphLookupAvailable = false;
inline std::atomic<bool> collecting{false};
enum Event : size_t { Lookup, Convert, Wrap, Layout, Font, ChineseConvert, Glyph, Menu, GlyphNew, GlyphExisting, Count };
inline constexpr const char* names[] = {"lookup", "host_convert", "host_wrap", "layout_build", "font_init", "chinese_convert", "glyph_lookup", "added_menu", "glyph_new", "glyph_existing_index"};
inline constexpr bool sampled(Event event) noexcept {
    return event == Lookup || event == Convert || event == Wrap || event == ChineseConvert || event == Glyph;
}
struct Counter {
    std::atomic<unsigned long long> calls{0}, samples{0}, ticks{0}, maximum{0};
};
inline std::array<Counter, Count> counters;
inline std::atomic<unsigned long long> frames{0}, frameTicks{0}, frameMax{0}, invalidations{0};
inline std::atomic<unsigned long long> skippedAscii{0};
inline std::atomic<unsigned long long> translationHits{0}, glyphHits{0};
inline std::atomic<unsigned long long> outlineHits{0};
inline std::atomic<unsigned long long> pixelSizeHits{0};
inline void pixelSizeReused() noexcept {
    if (collecting.load(std::memory_order_relaxed)) pixelSizeHits.fetch_add(1, std::memory_order_relaxed);
}
inline void outlineReused() noexcept {
    if (collecting.load(std::memory_order_relaxed)) outlineHits.fetch_add(1, std::memory_order_relaxed);
}
inline void translationCacheHit() noexcept {
    if (collecting.load(std::memory_order_relaxed)) translationHits.fetch_add(1, std::memory_order_relaxed);
}
inline void glyphCacheHit() noexcept {
    if (collecting.load(std::memory_order_relaxed)) glyphHits.fetch_add(1, std::memory_order_relaxed);
}
inline void maximum(std::atomic<unsigned long long>& target, unsigned long long value) {
    auto previous = target.load(std::memory_order_relaxed);
    while (previous < value && !target.compare_exchange_weak(previous, value, std::memory_order_relaxed)) {}
}
// This profile's glyph array (+0x80, count +0x88) grows only on real
// allocation. A codepoint miss can still be an existing glyph-index hit.
struct GlyphBuildScope {
    const unsigned char* font = nullptr;
    intptr_t before = 0;
    LARGE_INTEGER start{};
    explicit GlyphBuildScope(void* value) noexcept {
        if (!enabled || !collecting.load(std::memory_order_relaxed)) return;
        font = static_cast<const unsigned char*>(value);
        std::memcpy(&before, font + 0x88, sizeof(before));
        QueryPerformanceCounter(&start);
    }
    ~GlyphBuildScope() {
        if (!font) return;
        LARGE_INTEGER end{}; QueryPerformanceCounter(&end);
        intptr_t after = 0; std::memcpy(&after, font + 0x88, sizeof(after));
        const auto event = after > before ? GlyphNew : GlyphExisting;
        auto& c = counters[event];
        const auto ticks = static_cast<unsigned long long>(end.QuadPart - start.QuadPart);
        c.calls.fetch_add(1, std::memory_order_relaxed); c.samples.fetch_add(1, std::memory_order_relaxed);
        c.ticks.fetch_add(ticks, std::memory_order_relaxed); maximum(c.maximum, ticks);
        trace(static_cast<unsigned>(event), start.QuadPart, end.QuadPart);
    }
};
struct Scope {
    Counter* counter = nullptr;
    LARGE_INTEGER start{};
    Event kind = Lookup;
    explicit Scope(Event event) {
        if (!enabled || !collecting.load(std::memory_order_relaxed)) return;
        auto& c = counters[event];
        const auto call = c.calls.fetch_add(1, std::memory_order_relaxed);
        // Keep expensive font/layout events exact; sample fast text calls 1/64.
        if (sampled(event) && (call & 63) != 0) return;
        counter = &c;
        kind = event;
        QueryPerformanceCounter(&start);
    }
    ~Scope() {
        if (!counter) return;
        LARGE_INTEGER end{}; QueryPerformanceCounter(&end);
        const auto elapsed = static_cast<unsigned long long>(end.QuadPart - start.QuadPart);
        counter->ticks.fetch_add(elapsed, std::memory_order_relaxed);
        counter->samples.fetch_add(1, std::memory_order_relaxed);
        maximum(counter->maximum, elapsed);
        trace(static_cast<unsigned>(kind), start.QuadPart, end.QuadPart);
    }
};
inline void frame() {
    if (!enabled || !collecting.load(std::memory_order_relaxed)) return;
    thread_local LONGLONG previous = 0;
    LARGE_INTEGER now{}; QueryPerformanceCounter(&now);
    if (previous) {
        const auto delta = static_cast<unsigned long long>(now.QuadPart - previous);
        frameTicks.fetch_add(delta, std::memory_order_relaxed); maximum(frameMax, delta);
        frames.fetch_add(1, std::memory_order_relaxed);
    }
    previous = now.QuadPart;
}
inline void initialize() {
    wchar_t value[8]{};
    enabled = GetEnvironmentVariableW(L"EMBERGEN_CHINESE_PROFILE", value, 8) == 1 && value[0] == L'1';
    collecting.store(enabled, std::memory_order_relaxed);
}
inline bool captureAllowed() noexcept { return !enabled; }
inline void fontRegistered() noexcept {
    if (collecting.load(std::memory_order_relaxed)) invalidations.fetch_add(1, std::memory_order_relaxed);
}
inline void asciiPrefillDeferred() noexcept {
    if (collecting.load(std::memory_order_relaxed)) skippedAscii.fetch_add(1, std::memory_order_relaxed);
}
inline void record(const std::filesystem::path& logs, const std::atomic<bool>& chinese) {
    if (!enabled || logs.empty()) { collecting.store(false, std::memory_order_relaxed); return; }
    struct Stop { ~Stop() { collecting.store(false, std::memory_order_relaxed); } } stop;
    LARGE_INTEGER frequency{}, started{};
    QueryPerformanceFrequency(&frequency); QueryPerformanceCounter(&started);
    std::ofstream out(logs / ("performance-" + std::to_string(GetCurrentProcessId()) + ".csv"));
    if (!out) return;
    std::ofstream spans(logs / ("spans-" + std::to_string(GetCurrentProcessId()) + ".csv"));
    if (spans) spans << "start_qpc,end_qpc,thread,event,sample_weight,qpc_frequency\n";
    auto batch = std::make_unique<std::array<TraceSpan, 16384>>();
    unsigned long long writtenSpans = 0, budgetDropped = 0;
    auto drain = [&] {
        const auto count = traceQueue.drain(batch->data(), batch->size());
        for (size_t i = 0; i < count; ++i) {
            const auto& item = (*batch)[i];
            if (!spans || writtenSpans >= 1000000 || item.event >= Count) { ++budgetDropped; continue; }
            spans << item.start << ',' << item.end << ',' << item.thread << ',' << names[item.event] << ','
                  << (sampled(static_cast<Event>(item.event)) ? 64 : 1) << ',' << frequency.QuadPart << '\n';
            ++writtenSpans;
        }
        spans.flush();
    };
    out << "second,chinese,private_bytes,working_set_bytes,process_cpu_100ns,menu_intervals,menu_ticks,menu_max_ticks,invalidations";
    for (const auto name : names) out << ',' << name << "_calls," << name << "_samples," << name << "_ticks," << name << "_max_ticks";
    out << ",skipped_ascii_prefill,qpc_frequency,elapsed_seconds,translation_cache_hits,glyph_cache_hits,glyph_build_profile_available,snapshot_qpc,trace_dropped,trace_budget_dropped,process_cpu_available,trace_available,glyph_lookup_profile_available,outline_reuse_hits,pixel_size_reuse_hits\n";
    // Finite worker; no capture of project names or displayed text.
    for (unsigned second = 0; second <= 300; ++second) {
        PROCESS_MEMORY_COUNTERS_EX memory{}; memory.cb = sizeof(memory);
        GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory));
        FILETIME created{}, exited{}, kernel{}, user{};
        const bool cpuAvailable = GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user) != FALSE;
        auto ticks = [](FILETIME time) { return (static_cast<unsigned long long>(time.dwHighDateTime) << 32) | time.dwLowDateTime; };
        out << second << ',' << chinese.load(std::memory_order_relaxed) << ',' << memory.PrivateUsage << ',' << memory.WorkingSetSize
            << ',' << ticks(kernel) + ticks(user) << ',' << frames.load() << ',' << frameTicks.load() << ',' << frameMax.load()
            << ',' << invalidations.load();
        for (const auto& c : counters) out << ',' << c.calls.load() << ',' << c.samples.load() << ',' << c.ticks.load() << ',' << c.maximum.load();
        LARGE_INTEGER now{}; QueryPerformanceCounter(&now);
        out << ',' << skippedAscii.load() << ',' << frequency.QuadPart << ','
            << static_cast<double>(now.QuadPart - started.QuadPart) / frequency.QuadPart
            << ',' << translationHits.load() << ',' << glyphHits.load() << ',' << glyphBuildAvailable
            << ',' << now.QuadPart << ',' << traceQueue.dropped.load() << ',' << budgetDropped
            << ',' << cpuAvailable << ',' << spans.good() << ',' << glyphLookupAvailable << ',' << outlineHits.load()
            << ',' << pixelSizeHits.load() << '\n'; out.flush();
        if (now.QuadPart - started.QuadPart >= frequency.QuadPart * 300) break;
        // Ten small background writes per second, never from a render callback.
        if (second < 300) for (unsigned part = 0; part < 10; ++part) { drain(); Sleep(100); }
    }
    collecting.store(false, std::memory_order_relaxed);
    drain();
    std::ofstream traceStatus(logs / ("trace-status-" + std::to_string(GetCurrentProcessId()) + ".txt"));
    traceStatus << "written=" << writtenSpans << " dropped=" << traceQueue.dropped.load()
                << " budget_dropped=" << budgetDropped << '\n';
}
#else
enum Event { Lookup, Convert, Wrap, Layout, Font, ChineseConvert, Glyph, Menu };
struct Scope { explicit Scope(Event) noexcept {} };
inline void initialize() noexcept {}
inline void frame() noexcept {}
inline bool captureAllowed() noexcept { return true; }
inline void fontRegistered() noexcept {}
inline void asciiPrefillDeferred() noexcept {}
inline void translationCacheHit() noexcept {}
inline void glyphCacheHit() noexcept {}
inline void outlineReused() noexcept {}
inline void pixelSizeReused() noexcept {}
inline void record(const std::filesystem::path&, const std::atomic<bool>&) noexcept {}
#endif
}

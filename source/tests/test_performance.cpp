#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define EMBERGEN_PROFILE_BUILD
#include "../core/performance_profile.h"
#include "../core/frame_capture_launcher.h"
#include <cassert>
#include <iostream>

int wmain(int argc, wchar_t** argv) {
    using namespace EmberGenProfile;
    alignas(intptr_t) std::array<unsigned char, 0x90> font{};
    enabled = true; collecting.store(true);
    { GlyphBuildScope existing(font.data()); }
    assert(counters[GlyphExisting].calls == 1 && counters[GlyphNew].calls == 0);
    {
        GlyphBuildScope created(font.data());
        const intptr_t count = 1;
        std::memcpy(font.data() + 0x88, &count, sizeof(count));
    }
    assert(counters[GlyphNew].calls == 1 && counters[GlyphNew].samples == 1);
    // Returning an existing glyph must not be charged as a new allocation.
    { GlyphBuildScope existing(font.data()); }
    assert(counters[GlyphExisting].calls == 2 && counters[GlyphNew].calls == 1);
    for (unsigned i = 0; i < 128; ++i) { Scope query(Glyph); }
    assert(counters[Glyph].calls == 128 && counters[Glyph].samples == 2);
    collecting.store(false);
    { GlyphBuildScope disabled(nullptr); Scope query(Glyph); }
    assert(counters[GlyphExisting].calls == 2 && counters[Glyph].calls == 128);
    auto queue = std::make_unique<TraceQueue>();
    auto output = std::make_unique<std::array<TraceSpan, 16384>>();
    for (unsigned i = 0; i < 16385; ++i) queue->push({i, i + 1, 1, 0});
    assert(queue->dropped == 1);
    assert(queue->drain(output->data(), output->size()) == 16384);
    assert(output->front().start == 0 && output->back().end == 16384);
    assert(queue->drain(output->data(), output->size()) == 0);
    queue->push({20000,20001,1,0});
    assert(queue->drain(output->data(), output->size()) == 1);
    std::cout << "PASS: glyph allocation vs index reuse, exact allocation counters, query sampling, disabled collection\n";
    std::cout << "PASS: bounded trace queue, overflow accounting and reuse after drain\n";
    if (argc == 3) {
        assert(SetEnvironmentVariableW(L"LOCALAPPDATA", argv[2]));
        assert(EmberGenFrameCapture::start(argv[1], GetCurrentProcessId(), 1));
        Sleep(2000); // Bounded headless smoke test; no presentation is expected.
        const auto log = std::filesystem::path(argv[2]) / L"EmberGenChinese/logs" /
                         (L"presentmon-" + std::to_wstring(GetCurrentProcessId()) + L".log");
        assert(std::filesystem::exists(log));
        std::cout << "PASS: hidden collector starts with explicit PID and finite timeout; no GUI\n";
    }
}

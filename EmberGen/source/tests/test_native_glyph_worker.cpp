// Headless comparison using the reviewed host's own FreeType implementation.
// Loaded only into a test-owned process whose main thread stays suspended.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include "../../../shared/runtime/windows_paths.h"
#include "../../../shared/text/outline_reuse.h"
#include "../../../shared/text/pixel_size_reuse.h"
#include "../compatibility/pixel_size_resolver.h"
#ifdef TEST_JUI_GLYPHS
#include "../../../shared/runtime/font_resolver.h"
#include <psapi.h>
#endif

// Reuse the packager's diagnostic marker: this fixture must never ship.
extern "C" __declspec(dllexport) const char* EmberGenChineseProfileBuild() { return "native glyph test"; }

namespace {
HMODULE self;
void* allocate(void*, long size) { return size > 0 ? HeapAlloc(GetProcessHeap(), 0, static_cast<SIZE_T>(size)) : nullptr; }
void release(void*, void* block) { if (block) HeapFree(GetProcessHeap(), 0, block); }
void* reallocate(void*, long, long size, void* block) {
    if (size <= 0) { release(nullptr, block); return nullptr; }
    return block ? HeapReAlloc(GetProcessHeap(), 0, block, static_cast<SIZE_T>(size)) : allocate(nullptr, size);
}
struct Memory { void* user; decltype(&allocate) alloc; decltype(&release) free; decltype(&reallocate) realloc; };
struct Bitmap { unsigned rows, width; int pitch; unsigned char* buffer; unsigned short grays; unsigned char mode, paletteMode; void* palette; };
struct Snapshot {
    std::array<unsigned char, 56> metrics;
    unsigned format, rows, width; int pitch, left, top; unsigned short grays; unsigned char mode;
    std::vector<unsigned char> pixels;
    bool operator==(const Snapshot& b) const {
        return metrics == b.metrics && format == b.format && rows == b.rows && width == b.width &&
            pitch == b.pitch && left == b.left && top == b.top && grays == b.grays && mode == b.mode && pixels == b.pixels;
    }
};
Snapshot snapshot(void* face) {
    const auto slot = *reinterpret_cast<unsigned char**>(static_cast<unsigned char*>(face) + 0x78);
    Snapshot s{};
    std::memcpy(s.metrics.data(), slot + 0x30, s.metrics.size());
    std::memcpy(&s.format, slot + 0x60, 4);
    Bitmap bitmap{}; std::memcpy(&bitmap, slot + 0x68, sizeof(bitmap));
    s.rows=bitmap.rows; s.width=bitmap.width; s.pitch=bitmap.pitch; s.grays=bitmap.grays; s.mode=bitmap.mode;
    std::memcpy(&s.left, slot + 0x90, 4); std::memcpy(&s.top, slot + 0x94, 4);
    if (bitmap.buffer && bitmap.rows) s.pixels.assign(bitmap.buffer, bitmap.buffer + bitmap.rows * static_cast<size_t>(std::abs(bitmap.pitch)));
    return s;
}
template<class T> T api(unsigned char* base, size_t rva) { return reinterpret_cast<T>(base + rva); }
DWORD WINAPI worker(void*) noexcept {
    bool passed = false;
    try {
        const auto folder = std::filesystem::path(JangaFXPaths::moduleFilename(self)).parent_path();
        std::ofstream report(folder / L"native-glyph-result.json");
        auto base = reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
        // The runner checks each installed host hash before loading this fixture.
#ifdef TEST_JUI_GLYPHS
        MODULEINFO info{};
        if (!K32GetModuleInformation(GetCurrentProcess(), reinterpret_cast<HMODULE>(base), &info, sizeof(info)))
            throw std::runtime_error("module");
        auto resolve = [&](const JangaFXProfile::TextProfile& profile) {
            const auto result = JangaFXCompatibility::scan(base, info.SizeOfImage, profile).address;
            if (!result) throw std::runtime_error("native profile");
            return const_cast<unsigned char*>(result);
        };
        auto newLibrary = reinterpret_cast<int(*)(Memory*,void**)>(resolve(JangaFXFontProfile::new_library));
        auto addDefault = reinterpret_cast<void(*)(void*)>(resolve(JangaFXFontProfile::add_default));
        auto newFace = reinterpret_cast<int(*)(void*,const char*,long,long,void**)>(resolve(JangaFXFontProfile::new_memory_face));
        auto setSize = reinterpret_cast<int(*)(void*,unsigned,unsigned)>(resolve(JangaFXFontProfile::set_size));
        auto getIndex = reinterpret_cast<unsigned(*)(void*,unsigned long)>(resolve(JangaFXFontProfile::char_index));
        auto load = reinterpret_cast<int(*)(void*,unsigned,int)>(resolve(JangaFXFontProfile::load));
        auto render = reinterpret_cast<int(*)(void*,void*,unsigned)>(resolve(JangaFXFontProfile::render));
#else
        auto newLibrary = api<int(*)(Memory*,void**)>(base,0xad56d0);
        auto addModule = api<int(*)(void*,void*)>(base,0xad28a0);
        auto newFace = api<int(*)(void*,const char*,long,long,void**)>(base,0xad5770);
        auto setSize = api<int(*)(void*,unsigned,unsigned)>(base,0xad7a70);
        auto getIndex = api<unsigned(*)(void*,unsigned long)>(base,0xad3400);
        auto load = api<int(*)(void*,unsigned,int)>(base,0xad43e0);
        auto render = api<int(*)(void*,void*,unsigned)>(base,0xad7010);
#endif
        Memory memory{nullptr,allocate,release,reallocate}; void* library = nullptr;
        if (newLibrary(&memory,&library)) throw std::runtime_error("library");
#ifdef TEST_JUI_GLYPHS
        addDefault(library);
#else
        auto modules = reinterpret_cast<void**>(base + 0x1c8a110);
        for (size_t i = 0; i < 64 && modules[i]; ++i)
            if (addModule(library,modules[i])) throw std::runtime_error("module");
#endif
        std::ifstream input(folder / L"codepoints.bin",std::ios::binary);
        std::vector<uint32_t> codepoints;
        uint32_t point;
        while (input.read(reinterpret_cast<char*>(&point),4)) codepoints.push_back(point);
        if (codepoints.empty()) throw std::runtime_error("codepoints");
        size_t checked = 0, mismatches = 0, missing = 0, reused = 0;
        size_t sizeHits = 0;
        size_t dictionaryChecked = 0, requestRva = 0;
        double dictionaryOriginalMs = 0, dictionaryReuseMs = 0;
        double originalMs = 0, reuseMs = 0;
        std::vector<std::vector<char>> retainedFonts;
        for (auto name : {L"msyh.ttc",L"msyhbd.ttc"}) {
            const auto path = std::filesystem::path(JangaFXPaths::windowsDirectory()) / L"Fonts" / name;
            std::ifstream stream(path,std::ios::binary);
            retainedFonts.emplace_back(std::istreambuf_iterator<char>(stream),std::istreambuf_iterator<char>());
            const auto& bytes = retainedFonts.back();
            void* face = nullptr;
            if (newFace(library,bytes.data(),static_cast<long>(bytes.size()),0,&face)) throw std::runtime_error("face");
            auto driver = *reinterpret_cast<unsigned char**>(static_cast<unsigned char*>(face) + 0x90);
            auto descriptor = *reinterpret_cast<unsigned char**>(driver + 0x18);
            auto request = *reinterpret_cast<unsigned char**>(descriptor + 0x98);
            requestRva = static_cast<size_t>(request - base);
#ifdef TEST_SIZE_REUSE
            void* optimizedFace = nullptr;
            if (newFace(library,bytes.data(),static_cast<long>(bytes.size()),0,&optimizedFace)) throw std::runtime_error("face");
#endif
            if (!EmberGenChinese::replacementOutlineFace(face,bytes.data(),nullptr)) throw std::runtime_error("replacement face ABI");
            EmberGenChinese::OutlineReuse cache;
            int first = 0, second = 0;
            auto optimizedLoad = [&](void* selectedFace, unsigned glyph, int flags, const void* caller) {
                bool hit = false;
                const int result = cache.get(selectedFace,glyph,flags,caller,&first,&second,
                    [&] { return load(selectedFace,glyph,flags); },
                    [&](void* slot) { return render(library,slot,0); },
                    [&](void* candidate) { return EmberGenChinese::replacementOutlineFace(candidate,bytes.data(),nullptr); }, &hit);
                if (hit) ++reused;
                return result;
            };
            for (unsigned size : {6u,8u,10u,12u,14u,16u,18u,20u,24u,28u,32u,40u,48u,64u}) {
#ifdef TEST_JUI_GLYPHS
                const unsigned width = size;
#else
                const unsigned width = 0;
#endif
                if (setSize(face,0,size)) throw std::runtime_error("size");
#ifdef TEST_SIZE_REUSE
                if (setSize(optimizedFace,0,size)) throw std::runtime_error("size");
                // Also cover every glyph index at three sizes, independently
                // on the two faces so hint interpreter state cannot leak.
                long glyphCount = 0;
                std::memcpy(&glyphCount,static_cast<unsigned char*>(face) + 0x10,4);
                const size_t allGlyphs = size == 10 || size == 18 || size == 32 ? static_cast<size_t>(glyphCount) : 0;
#else
                constexpr size_t allGlyphs = 0;
#endif
                for (size_t i = 0; i < codepoints.size() + allGlyphs; ++i) {
                    const auto cp = i < codepoints.size() ? codepoints[i] : 0;
                    const auto glyph = i < codepoints.size() ? getIndex(face,cp) : static_cast<unsigned>(i - codepoints.size());
                    if (!glyph && i < codepoints.size()) { ++missing; continue; }
                    auto run = [&](bool optimized) {
                        const auto start = std::chrono::steady_clock::now();
#ifdef TEST_SIZE_REUSE
                        auto selected = optimized ? optimizedFace : face;
                        bool hit = false;
                        const int sizeResult = optimized ? EmberGenChinese::setPixelSize(selected,width,size,&first,&first,&second,
                            [&] { return setSize(selected,width,size); },
                            [&](void* f) { return EmberGenChinese::replacementOutlineFace(f,bytes.data(),nullptr) &&
                                EmberGenChinese::usesSizeRequest(f,request); },&hit) : setSize(selected,width,size);
                        if (sizeResult || optimizedLoad(selected,glyph,0,&first) || optimizedLoad(selected,glyph,0x100004,&second))
                            throw std::runtime_error("size reuse");
                        if (hit) ++sizeHits;
#else
                        if (optimized) {
                            if (optimizedLoad(face,glyph,0,&first) || optimizedLoad(face,glyph,0x100004,&second))
                                throw std::runtime_error("reuse");
                        } else if (load(face,glyph,0) || load(face,glyph,0x100004)) throw std::runtime_error("load");
#endif
                        const auto elapsed = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
                        (optimized ? reuseMs : originalMs) += elapsed;
                        if (i < codepoints.size()) (optimized ? dictionaryReuseMs : dictionaryOriginalMs) += elapsed;
#ifdef TEST_SIZE_REUSE
                        return snapshot(selected);
#else
                        return snapshot(face);
#endif
                    };
                    // Alternate order so font-interpreter/cache warmup does not
                    // systematically favor the optimized half of every pair.
                    const auto a = run((checked & 1) != 0);
                    const auto b = run((checked & 1) == 0);
                    if (!(a == b)) ++mismatches;
                    ++checked;
                    if (i < codepoints.size()) ++dictionaryChecked;
                }
            }
            // This isolated test process is terminated immediately after the report.
        }
        passed = checked && !mismatches && reused == checked;
#ifdef TEST_SIZE_REUSE
        passed = checked && !mismatches && reused == checked * 2 && sizeHits == checked;
#endif
        report << "{\"checked\":" << checked << ",\"mismatches\":" << mismatches << ",\"missing\":" << missing
               << ",\"dictionary_checked\":" << dictionaryChecked << ",\"dictionary_original_ms\":" << dictionaryOriginalMs
               << ",\"dictionary_reuse_ms\":" << dictionaryReuseMs << ",\"request_size_rva\":" << requestRva
               << ",\"original_ms\":" << originalMs << ",\"reuse_ms\":" << reuseMs << ",\"reused\":" << reused << ",\"size_hits\":" << sizeHits << ",\"passed\":" << (passed?"true":"false") << "}\n";
    } catch (...) {}
    wchar_t eventName[96]{};
    swprintf_s(eventName,L"Local\\EmberGenChineseHook%s_%lu",passed?L"Ready":L"Failed",GetCurrentProcessId());
    if (HANDLE event = OpenEventW(EVENT_MODIFY_STATE,FALSE,eventName)) { SetEvent(event); CloseHandle(event); }
    return passed ? 0 : 1;
}
}
BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        self=instance; DisableThreadLibraryCalls(instance);
        if (HANDLE thread = CreateThread(nullptr,0,worker,nullptr,0,nullptr)) CloseHandle(thread);
    }
    return TRUE;
}

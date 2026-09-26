#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../compatibility/hook_resolver.h"
#include "../compatibility/lazy_glyph.h"
#include "../compatibility/outline_resolver.h"
#include "../compatibility/pixel_size_resolver.h"
#include "../../../shared/text/render_cache.h"
#include <cassert>
#include <fstream>
#include <iterator>
#include <sstream>
#include <iostream>
#include <algorithm>
#include <vector>

void testNativeFontCache(const char* host, size_t rva) {
    // Map without running the executable or resolving its imports. Invoke ONLY
    // the fully fingerprinted font_init cache-hit branch, which has no calls.
    // Missing entries would enter the allocator branch, so every request below
    // is backed by a fixture with the exact native name, size and registry ABI.
    HMODULE module = LoadLibraryExA(host, nullptr, DONT_RESOLVE_DLL_REFERENCES);
    assert(module);
    const auto entry = reinterpret_cast<const unsigned char*>(module) + rva;
    assert(EmberGenCompatibility::fingerprint(entry, EmberGenCompatibility::profiles[1]) ==
           EmberGenCompatibility::profiles[1].fingerprint);
    struct Text { const char* data; intptr_t size; };
    using Init = unsigned char (*)(void*, const Text*, const Text*, intptr_t, const Text*, void**, void*);
    const auto initialize = reinterpret_cast<Init>(const_cast<unsigned char*>(entry));
    using namespace EmberGenChinese;
    assert(replacementFont("") == ReplacementFont::None);
    assert(replacementFont("custom.ttf") == ReplacementFont::None);
    assert(replacementFont("Roboto-Medium.ttf.extra") == ReplacementFont::None);
    assert(replacementFont("EmberGenChinese:YaHei:Regular.extra") == ReplacementFont::None);
    assert(replacementFont("EmberGenChinese:YaHei:Bold.extra") == ReplacementFont::None);
    for (auto family : {ReplacementFont::Regular, ReplacementFont::Bold})
        assert(replacementFont(replacementFontKey(family)) == family);
    assert(replacementFontKey(ReplacementFont::None).empty());
    struct Registry {
        std::array<unsigned char, 0xb8> renderer{};
        std::array<std::array<unsigned char, 0x170>, 4> fonts{};
        std::array<void*, 4> pointers{};
        Registry() {
            for (size_t i = 0; i < fonts.size(); ++i) {
                pointers[i] = fonts[i].data();
                const auto key = replacementFontKey(i < 2 ? ReplacementFont::Regular : ReplacementFont::Bold);
                Text name{key.data(), static_cast<intptr_t>(key.size())};
                const float size = i % 2 == 0 ? 16.0f : 17.0f;
                std::memcpy(fonts[i].data() + 0x28, &name, sizeof(name));
                std::memcpy(fonts[i].data() + 0xb0, &size, sizeof(size));
            }
            const auto data = pointers.data();
            const intptr_t count = static_cast<intptr_t>(pointers.size());
            std::memcpy(renderer.data() + 0xa8, &data, sizeof(data));
            std::memcpy(renderer.data() + 0xb0, &count, sizeof(count));
        }
    };
    Registry first, second;
    const std::string_view sources[] = {"Roboto-Medium.ttf", "RobotoMono-Medium.ttf", "Roboto-Bold.ttf", "RobotoMono-Bold.ttf",
        replacementFontKey(ReplacementFont::Regular), replacementFontKey(ReplacementFont::Bold)};
    Text empty{"", 0};
    for (auto* registry : {&first, &second}) {
        const auto before = registry->renderer;
        for (const auto source : sources) {
            const auto family = replacementFont(source);
            const auto key = replacementFontKey(family);
            Text name{key.data(), static_cast<intptr_t>(key.size())};
            for (intptr_t size : {16, 17}) {
                void* result = nullptr;
                assert(initialize(registry->renderer.data(), &empty, &name, size, &empty, &result, nullptr) == 1);
                const size_t index = (family == ReplacementFont::Bold ? 2 : 0) + static_cast<size_t>(size - 16);
                assert(result == registry->pointers[index]);
            }
        }
        assert(before == registry->renderer);
    }
    FreeLibrary(module);
    std::cout << "PASS: actual native font cache accepts original and zoom-reused canonical names, isolates weights, sizes and renderers; no GUI\n";
}

int main(int argc, char** argv) {
    assert(argc == 2);
    std::ifstream stream(argv[1], std::ios::binary);
    const std::vector<unsigned char> file((std::istreambuf_iterator<char>(stream)), {});
    assert(file.size() > 4096);
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(file.data());
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(file.data() + dos->e_lfanew);
    std::vector<unsigned char> image(nt->OptionalHeader.SizeOfImage);
    std::copy_n(file.data(), nt->OptionalHeader.SizeOfHeaders, image.data());
    const auto sections = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i)
        std::copy_n(file.data() + sections[i].PointerToRawData, sections[i].SizeOfRawData,
                    image.data() + sections[i].VirtualAddress);
    std::ostringstream log;
    using namespace EmberGenCompatibility;
    assert(scan(nullptr, image.size(), log) == Addresses{});
    auto* mappedHeaders = reinterpret_cast<IMAGE_NT_HEADERS64*>(image.data() + dos->e_lfanew);
    --mappedHeaders->OptionalHeader.SizeOfImage;
    assert(scan(image.data(), image.size(), log) == Addresses{});
    assert(!scanParser(image.data(), image.size(), log));
    ++mappedHeaders->OptionalHeader.SizeOfImage;
    const auto real = scan(image.data(), image.size(), log);
    std::cout << log.str();
    bool complete = true;
    for (size_t i = 0; i < real.size(); ++i) {
        if (!real[i]) { complete = false; continue; }
        std::cout << profiles[i].name << " RVA=0x" << std::hex
                  << (real[i] - image.data()) << std::dec << '\n';
    }
    if (!complete) {
        std::cout << "INCOMPLETE: existing profiles do not cover all host functions\n";
        return 2;
    }
    std::cout << "PASS: all eight real host functions\n";
    const auto parser = scanParser(image.data(), image.size(), log);
    assert(parser && parser - image.data() == 0x4d7610);
    const size_t parserRva = static_cast<size_t>(parser - image.data());
    size_t tail = parserProfile.size - 1;
    while (tail > 256 && std::find(parserMasks, parserMasks + parserProfile.maskCount, tail) !=
                                 parserMasks + parserProfile.maskCount) --tail;
    assert(tail > 256);
    image[parserRva + tail] ^= 1;
    assert(!scanParser(image.data(), image.size(), log));
    image[parserRva + tail] ^= 1;
    assert(scanParser(image.data(), image.size(), log) == parser);
    std::cout << "PASS: full rich-text parser fingerprint rejects tail mutations\n";
    testNativeFontCache(argv[1], static_cast<size_t>(real[1] - image.data()));
    const auto lazy = resolveLazyGlyph(image.data(), image.size(), real[1]);
    assert(lazy.function && lazy.caller);
    const auto glyphBuilder = resolveGlyphBuild(image.data(), image.size(), lazy);
    assert(glyphBuilder);
    const auto pixelSizes = resolvePixelSizeReuse(image.data(),image.size(),lazy.function,log);
    assert(pixelSizes.set && pixelSizes.request && pixelSizes.primaryCaller && pixelSizes.fallbackCaller);
    assert(!resolvePixelSizeReuse(nullptr,image.size(),lazy.function,log).set);
    assert(!resolvePixelSizeReuse(image.data(),20,lazy.function,log).set);
    const auto nominal = calledBody(image.data(),image.size(),pixelSizes.set,530);
    const auto reset = calledBody(image.data(),image.size(),pixelSizes.request,191);
    for (auto entry : {pixelSizes.set,pixelSizes.request,nominal,reset}) {
        auto changed = const_cast<unsigned char*>(entry);
        changed[0] ^= 1;
        assert(!resolvePixelSizeReuse(image.data(),image.size(),lazy.function,log).set);
        changed[0] ^= 1;
    }
    auto changedCall = const_cast<unsigned char*>(lazy.function) + 457;
    changedCall[0] ^= 1;
    assert(!resolvePixelSizeReuse(image.data(),image.size(),lazy.function,log).set);
    changedCall[0] ^= 1;
    assert(resolvePixelSizeReuse(image.data(),image.size(),lazy.function,log).set == pixelSizes.set);
    std::cout << "PASS: pixel size reuse validates caller and all sizing dependencies; mutations, wrong targets and truncation rejected\n";
    const auto outlines = resolveOutlineReuse(image.data(),image.size(),glyphBuilder);
    assert(outlines.load && outlines.render && outlines.measureCaller && outlines.renderCaller);
    assert(!resolveOutlineReuse(nullptr,image.size(),glyphBuilder).load);
    assert(!resolveOutlineReuse(image.data(),20,glyphBuilder).load);
    for (auto entry : {outlines.load,outlines.render}) {
        auto mutableEntry = const_cast<unsigned char*>(entry);
        mutableEntry[0] ^= 1;
        assert(!resolveOutlineReuse(image.data(),image.size(),glyphBuilder).load);
        mutableEntry[0] ^= 1;
    }
    // Call displacements are relocations, but a changed target must be rejected.
    auto secondCall = const_cast<unsigned char*>(glyphBuilder) + 501;
    secondCall[0] ^= 1;
    assert(!resolveOutlineReuse(image.data(),image.size(),glyphBuilder).load);
    secondCall[0] ^= 1;
    assert(resolveOutlineReuse(image.data(),image.size(),glyphBuilder).load == outlines.load);
    std::cout << "PASS: optional outline reuse validates both caller sites and complete load/render bodies; wrong dependencies rejected\n";
    auto* changedBuilder = const_cast<unsigned char*>(glyphBuilder);
    changedBuilder[0] ^= 1;
    assert(!resolveGlyphBuild(image.data(), image.size(), lazy));
    changedBuilder[0] ^= 1;
    assert(!resolveGlyphBuild(image.data(), 20, lazy));
    assert(!resolveGlyphBuild(image.data(), image.size(), {}));
    std::cout << "PASS: diagnostic glyph creation body and caller verified; mutations/truncation rejected\n";
    assert(deferAsciiPrefill(true, lazy.caller, lazy.caller, 65));
    assert(!deferAsciiPrefill(false, lazy.caller, lazy.caller, 65));
    assert(!deferAsciiPrefill(true, lazy.function, lazy.caller, 65));
    assert(!deferAsciiPrefill(true, lazy.caller, lazy.caller, 0x4e2d));
    assert(!deferAsciiPrefill(true, lazy.caller, lazy.caller, 31));
    // All printable ASCII is deferred ONLY at initialization. Real drawing,
    // including a cold glyph cache, must always reach the original lookup.
    for (int cp = 0; cp <= 0xffff; ++cp) {
        assert(deferAsciiPrefill(true, lazy.caller, lazy.caller, cp) == (cp >= 32 && cp < 127));
        assert(!deferAsciiPrefill(true, lazy.function, lazy.caller, cp));
        assert(!deferAsciiPrefill(false, lazy.caller, lazy.caller, cp));
    }
    auto alteredGlyph = const_cast<unsigned char*>(lazy.function);
    alteredGlyph[0] ^= 1;
    assert(!resolveLazyGlyph(image.data(), image.size(), real[1]).function);
    alteredGlyph[0] ^= 1;
    assert(!resolveLazyGlyph(image.data(), 20, real[1]).function);
    assert(!resolveLazyGlyph(image.data(), image.size(), nullptr).function);
    std::cout << "PASS: optional lazy ASCII prefill profile; live text and non-ASCII requests preserved\n";

    // Repack each verified function at a new offset in reverse order, keeping
    // only its code and repairing the dependency displacements. No original
    // RVA, EXE hash, source strings or original section layout survive.
    std::vector<unsigned char> moved(1024 * 1024);
    std::copy_n(image.data(), 4096, moved.data());
    auto movedNt = reinterpret_cast<IMAGE_NT_HEADERS64*>(moved.data() + dos->e_lfanew);
    movedNt->FileHeader.NumberOfSections = 1;
    movedNt->OptionalHeader.SizeOfImage = static_cast<DWORD>(moved.size());
    auto section = IMAGE_FIRST_SECTION(movedNt);
    section->VirtualAddress = 4096;
    section->Misc.VirtualSize = static_cast<DWORD>(moved.size() - 4096);
    section->Characteristics = IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ;
    Addresses copies{};
    size_t cursor = 8192;
    for (size_t index = real.size(); index-- > 0;) {
        copies[index] = moved.data() + cursor;
        std::copy_n(real[index], profiles[index].size, moved.data() + cursor);
        cursor += profiles[index].size + 37;
    }
    for (size_t i = 0; i < copies.size(); ++i)
        for (auto edge = profiles[i].edges; edge->target >= 0; ++edge) {
            const auto relative = static_cast<int32_t>(copies[edge->target] - (copies[i] + edge->next));
            std::memcpy(const_cast<unsigned char*>(copies[i]) + edge->displacement, &relative, 4);
        }
    auto found = scan(moved.data(), moved.size(), log);
    assert(found == copies);
    const auto movedGlyph = moved.data() + cursor;
    std::copy_n(lazy.function, glyphProfile.size, movedGlyph);
    const auto relocatedCall = static_cast<int32_t>(movedGlyph - (copies[1] + prefillCallOffset + 5));
    std::memcpy(const_cast<unsigned char*>(copies[1]) + prefillCallOffset + 1, &relocatedCall, 4);
    assert(resolveLazyGlyph(moved.data(), moved.size(), copies[1]).function == movedGlyph);
    movedGlyph[0] ^= 1;
    assert(!resolveLazyGlyph(moved.data(), moved.size(), copies[1]).function);
    assert(scan(moved.data(), moved.size(), log) == copies); // Optional mismatch must not disable core translation.
    cursor += glyphProfile.size + 37;
    movedGlyph[0] ^= 1; // Restore the relocated lookup for its independent size optimization.
    std::array<const unsigned char*,4> relocatedSizes{};
    const std::array<const unsigned char*,4> sizingBodies{{pixelSizes.set,nominal,pixelSizes.request,reset}};
    const std::array<Profile,4> sizingProfiles{{pixelSizeProfile,nominalRequestProfile,trueTypeRequestProfile,trueTypeResetProfile}};
    for (size_t i=0;i<sizingBodies.size();++i) {
        relocatedSizes[i]=moved.data()+cursor;
        std::copy_n(sizingBodies[i],sizingProfiles[i].size,moved.data()+cursor);
        cursor+=sizingProfiles[i].size+37;
    }
    auto relocate=[&](const unsigned char* source,unsigned call,const unsigned char* target) {
        const auto relative=static_cast<int32_t>(target-(source+call+5));
        std::memcpy(const_cast<unsigned char*>(source)+call+1,&relative,4);
    };
    relocate(movedGlyph,267,relocatedSizes[0]); relocate(movedGlyph,456,relocatedSizes[0]);
    relocate(relocatedSizes[0],530,relocatedSizes[1]);
    relocate(relocatedSizes[2],83,relocatedSizes[1]);
    relocate(relocatedSizes[2],126,relocatedSizes[3]); relocate(relocatedSizes[2],191,relocatedSizes[3]);
    const auto movedSizing=resolvePixelSizeReuse(moved.data(),moved.size(),movedGlyph,log);
    assert(movedSizing.set==relocatedSizes[0] && movedSizing.request==relocatedSizes[2]);
    assert(movedSizing.primaryCaller==movedGlyph+272);
    std::cout << "PASS: pixel size caller and all four dependencies match after relocation and call repair\n";
    auto* first = const_cast<unsigned char*>(copies[0]);
    first[0] ^= 1;
    assert(!scan(moved.data(), moved.size(), log)[0]);
    first[0] ^= 1;
    const auto edge = profiles[3].edges;
    assert(edge->target >= 0);
    auto* displacement = const_cast<unsigned char*>(copies[3]) + edge->displacement;
    displacement[0] ^= 1;
    assert(!scan(moved.data(), moved.size(), log)[3]);
    displacement[0] ^= 1;
    std::copy_n(first, profiles[0].size, moved.data() + cursor);
    assert(!scan(moved.data(), moved.size(), log)[0]);
    assert(scan(moved.data(), 20, log) == Addresses{});
    std::cout << "PASS: relocation/reordering, changed code, wrong call target, duplicate, truncated PE\n";
}

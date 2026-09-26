#include "../runtime/text_resolver.h"
#include "../runtime/font_resolver.h"
#include "../runtime/menu_resolver.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>

int wmain(int argc, wchar_t** argv) {
    assert(argc == 4);
    for (int product = 0; product < 3; ++product) {
        HMODULE module = LoadLibraryExW(argv[product + 1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
        assert(module);
        const auto* base = reinterpret_cast<const unsigned char*>(module);
        IMAGE_DOS_HEADER dos{};
        std::memcpy(&dos, base, sizeof(dos));
        IMAGE_NT_HEADERS64 nt{};
        std::memcpy(&nt, base + dos.e_lfanew, sizeof(nt));
        const size_t size = nt.OptionalHeader.SizeOfImage;
        const auto& profile = JangaFXProfile::profiles[product];
        const auto exact = JangaFXCompatibility::scan(base, size, profile);
        assert(exact.validImage && exact.matches == 1 && exact.address);
        const size_t functionOffset = static_cast<size_t>(exact.address - base);
        std::vector<unsigned char> image(base, base + size);
        const auto menu = JangaFXCompatibility::resolveMenu(base, size, exact.address);
        for (const auto* address : menu) assert(address);
        for (const auto* address : menu) {
            const size_t offset = static_cast<size_t>(address - base);
            image[offset + 8] ^= 0x5a;
            assert(!JangaFXCompatibility::resolveMenu(image.data(), size, image.data()+functionOffset)[0]);
            image[offset + 8] ^= 0x5a;
        }
        const auto edge = JangaFXMenuProfile::dependencies[0];
        const size_t menuOffset = static_cast<size_t>(menu[edge.source] - base);
        image[menuOffset + edge.displacement] ^= 4;
        assert(!JangaFXCompatibility::resolveMenu(image.data(), size, image.data()+functionOffset)[0]);
        image[menuOffset + edge.displacement] ^= 4;
        assert(!JangaFXCompatibility::resolveMenu(base, 64, exact.address)[0]);
        std::wcout << L"PASS: " << profile.product << L" complete native menu ABI/dependencies; mutation and wrong branch rejected\n";
        const auto fonts = JangaFXCompatibility::resolveFonts(base, size, exact.address);
        assert(fonts.lookup && fonts.init && fonts.load && fonts.render && fonts.setSize && fonts.request);
        assert(fonts.prefillCaller && fonts.measureCaller && fonts.renderCaller);
        for (auto caller : fonts.sizeCallers) assert(caller);
        const auto request = JangaFXCompatibility::scan(base, size, JangaFXFontProfile::font_request).address;
        assert(request);
        struct String { const char* data; intptr_t size; };
        using Request = unsigned char (*)(void*, const String*, const String*, intptr_t,
                                         const String*, const String*, void**, void*);
        alignas(16) unsigned char renderer[0xb0]{};
        alignas(16) unsigned char nativeFont[0x180]{};
        const String name{"Roboto-Medium.ttf",17}, bytes{nullptr,0}, fallbacks{nullptr,0};
        const float fontSize = 18;
        void* existing = nativeFont;
        void** registry = &existing;
        const intptr_t one = 1;
        std::memcpy(renderer+0xa0, &registry, sizeof(registry));
        std::memcpy(renderer+0xa8, &one, sizeof(one));
        std::memcpy(nativeFont+0x38, &name, sizeof(name));
        std::memcpy(nativeFont+0xc0, &fontSize, sizeof(fontSize));
        void* requested = nullptr;
        // Run the actual native request's cache-hit branch. It must find the
        // original logical name after face sharing; no allocator/GPU is used.
        for (int i=0;i<10000;++i) {
            assert(reinterpret_cast<Request>(const_cast<unsigned char*>(request))(
                renderer,&name,&name,18,&bytes,&fallbacks,&requested,nullptr) == 1);
            assert(requested == existing);
        }
        auto verifyFontMutation = [&](const unsigned char* address, auto check) {
            const size_t offset = static_cast<size_t>(address - base);
            image[offset + 8] ^= 0x5a;
            check(JangaFXCompatibility::resolveFonts(image.data(), size, image.data() + functionOffset));
            image[offset + 8] ^= 0x5a;
        };
        verifyFontMutation(fonts.lookup, [](const auto& f) { assert(!f.lookup && !f.load && !f.setSize); });
        verifyFontMutation(fonts.init, [](const auto& f) { assert(f.lookup && !f.init && f.load && f.setSize); });
        verifyFontMutation(fonts.load, [](const auto& f) { assert(f.lookup && !f.load && !f.setSize); });
        verifyFontMutation(fonts.render, [](const auto& f) { assert(f.lookup && !f.load && !f.setSize); });
        verifyFontMutation(fonts.setSize, [](const auto& f) { assert(f.load && !f.setSize); });
        verifyFontMutation(fonts.request, [](const auto& f) { assert(f.load && !f.setSize); });
        // Relocation bytes are masked, so explicitly prove a changed tail-jump
        // destination cannot pass by keeping the rest of FT_Load_Glyph intact.
        const size_t loader = static_cast<size_t>(fonts.load - base);
        image[loader + 1918] ^= 4;
        assert(!JangaFXCompatibility::resolveFonts(image.data(), size, image.data()+functionOffset).load);
        image[loader + 1918] ^= 4;
        assert(!JangaFXCompatibility::resolveFonts(image.data(), 64, image.data()+functionOffset).lookup);
        std::wcout << L"PASS: " << profile.product << L" font init/lookup, outline and pixel sizing dependencies; mutation, wrong tail jump and truncation rejected\n";

        // Data-section growth does not invalidate an unchanged code body.
        image.resize(size + 4096);
        nt.OptionalHeader.SizeOfImage = static_cast<DWORD>(image.size());
        std::memcpy(image.data() + dos.e_lfanew, &nt, sizeof(nt));
        assert(JangaFXCompatibility::scan(image.data(), image.size(), profile).matches == 1);
        image.resize(size);
        nt.OptionalHeader.SizeOfImage = static_cast<DWORD>(size);
        std::memcpy(image.data() + dos.e_lfanew, &nt, sizeof(nt));

        // RIP-relative data/call addresses may move when the host is rebuilt.
        image[functionOffset + profile.masked[0]] ^= 0x5a;
        assert(JangaFXCompatibility::scan(image.data(), size, profile).matches == 1);
        image[functionOffset + profile.masked[0]] ^= 0x5a;

        // Native body changes and ambiguous matches must never install a detour.
        image[functionOffset + 8] ^= 0x5a;
        assert(!JangaFXCompatibility::scan(image.data(), size, profile).address);
        image[functionOffset + 8] ^= 0x5a;
        const size_t table = static_cast<size_t>(dos.e_lfanew) + sizeof(nt);
        bool duplicated = false;
        for (unsigned s = 0; s < nt.FileHeader.NumberOfSections; ++s) {
            IMAGE_SECTION_HEADER section{};
            std::memcpy(&section, image.data() + table + s * sizeof(section), sizeof(section));
            if (!(section.Characteristics & IMAGE_SCN_MEM_EXECUTE) ||
                section.Misc.VirtualSize < profile.size * 2) continue;
            const size_t target = section.VirtualAddress + section.Misc.VirtualSize - profile.size;
            if (target == functionOffset || target + profile.size > size) continue;
            std::memcpy(image.data() + target, image.data() + functionOffset, profile.size);
            const auto ambiguous = JangaFXCompatibility::scan(image.data(), size, profile);
            assert(ambiguous.validImage && ambiguous.matches == 2 && !ambiguous.address);
            duplicated = true;
            break;
        }
        assert(duplicated);
        assert(!JangaFXCompatibility::scan(base, 64, profile).validImage);
        FreeLibrary(module);
        std::wcout << L"PASS: " << profile.product
                   << L" unique signature, changed data/relocation tolerance, changed code/duplicate rejection\n";
    }
}

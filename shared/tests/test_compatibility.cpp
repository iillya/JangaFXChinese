#include "../runtime/text_resolver.h"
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

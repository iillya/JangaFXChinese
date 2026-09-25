#include "../runtime/font_assets.h"
#include <cassert>
#include <iostream>

int main(int argc, char** argv) {
    assert(argc == 4);
    for (int index = 1; index < argc; ++index) {
        HMODULE module = LoadLibraryExA(argv[index], nullptr, DONT_RESOLVE_DLL_REFERENCES);
        assert(module);
        auto* base = reinterpret_cast<unsigned char*>(module);
        const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        std::vector<JangaFXFontAssets::Record> records;
        assert(JangaFXFontAssets::locate(base, nt->OptionalHeader.SizeOfImage, records));
        assert(records.size() == 13);
        const std::vector<char> regular{'r', 'e', 'g'}, bold{'b', 'o', 'l', 'd'};
        assert(JangaFXFontAssets::replace(records, regular, bold));
        for (const auto& record : records) {
            const unsigned char* current = nullptr;
            uint64_t length = 0;
            std::memcpy(&current, record.fields, 8);
            std::memcpy(&length, record.fields + 8, 8);
            const auto& expected = record.bold ? bold : regular;
            assert(current == reinterpret_cast<const unsigned char*>(expected.data()));
            assert(length == expected.size());
        }
        std::cout << "PASS: validated and replaced 13 in-memory font descriptors: " << argv[index] << '\n';
        FreeLibrary(module);
    }
}

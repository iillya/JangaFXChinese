#include "../runtime/font_assets.h"
#include <cassert>
#include <iostream>

struct FailingProtection {
    inline static unsigned calls = 0;
    static bool set(void* address, size_t size, DWORD protection, DWORD* previous) {
        if (++calls == 2) return false; // First page-protection restore fails once.
        return JangaFXFontAssets::NativeProtection::set(address, size, protection, previous);
    }
};

int main(int argc, char** argv) {
    assert(argc == 4);
    assert(!JangaFXFontAssets::validSfnt(nullptr, 4096));
    std::vector<JangaFXFontAssets::Record> missing;
    assert(!JangaFXFontAssets::locate(nullptr, 4096, missing));
    for (int index = 1; index < argc; ++index) {
        HMODULE module = LoadLibraryExA(argv[index], nullptr, DONT_RESOLVE_DLL_REFERENCES);
        assert(module);
        auto* base = reinterpret_cast<unsigned char*>(module);
        const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        std::vector<JangaFXFontAssets::Record> records;
        assert(JangaFXFontAssets::locate(base, nt->OptionalHeader.SizeOfImage, records));
        assert(records.size() == 13);
        // A host update may embed a revised font with a different byte length.
        // Keep the descriptor/name/count checks, but accept a valid sfnt.
        const auto first = records.front();
        assert(JangaFXFontAssets::inImage(base, nt->OptionalHeader.SizeOfImage,
                                         first.original, static_cast<size_t>(first.originalSize + 1)));
        const uint64_t changedSize = first.originalSize + 1;
        DWORD previous = 0, restored = 0;
        assert(VirtualProtect(first.fields, 16, PAGE_READWRITE, &previous));
        std::memcpy(first.fields + 8, &changedSize, 8);
        assert(VirtualProtect(first.fields, 16, previous, &restored));
        std::vector<JangaFXFontAssets::Record> revised;
        assert(JangaFXFontAssets::locate(base, nt->OptionalHeader.SizeOfImage, revised));
        assert(revised.size() == 13);
        assert(VirtualProtect(first.fields, 16, PAGE_READWRITE, &previous));
        std::memcpy(first.fields + 8, &first.originalSize, 8);
        assert(VirtualProtect(first.fields, 16, previous, &restored));
        std::vector<unsigned char> invalid(first.original, first.original + first.originalSize);
        invalid[0] = 'X';
        assert(!JangaFXFontAssets::validSfnt(invalid.data(), invalid.size()));
        invalid[0] = 0;
        invalid[12 + 8] = 0xff;
        invalid[12 + 9] = 0xff;
        invalid[12 + 10] = 0xff;
        invalid[12 + 11] = 0xff;
        assert(!JangaFXFontAssets::validSfnt(invalid.data(), invalid.size()));
        const std::vector<char> regular{'r', 'e', 'g'}, bold{'b', 'o', 'l', 'd'};
        MEMORY_BASIC_INFORMATION before{}, after{};
        assert(VirtualQuery(first.fields, &before, sizeof(before)));
        FailingProtection::calls = 0;
        assert(!JangaFXFontAssets::replace<FailingProtection>(records, regular, bold));
        assert(VirtualQuery(first.fields, &after, sizeof(after)));
        assert(before.Protect == after.Protect);
        for (const auto& record : records) {
            const unsigned char* current = nullptr;
            uint64_t length = 0;
            std::memcpy(&current, record.fields, 8);
            std::memcpy(&length, record.fields + 8, 8);
            assert(current == record.original && length == record.originalSize);
        }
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
        assert(JangaFXFontAssets::restore(records));
        for (const auto& record : records) {
            const unsigned char* current = nullptr;
            uint64_t length = 0;
            std::memcpy(&current, record.fields, 8);
            std::memcpy(&length, record.fields + 8, 8);
            assert(current == record.original && length == record.originalSize);
        }
        std::cout << "PASS: validated and replaced 13 in-memory font descriptors: " << argv[index] << '\n';
        FreeLibrary(module);
    }
}

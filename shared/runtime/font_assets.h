#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace JangaFXFontAssets {
struct Asset {
    const char* name;
    size_t nameSize;
    bool bold;
    unsigned expectedCount;
};
inline constexpr Asset kFonts[] = {
    {"Roboto-Medium.ttf", 17, false, 5},
    {"Roboto-Bold.ttf", 15, true, 5},
    {"RobotoMono-Medium.ttf", 21, false, 2},
    {"RobotoMono-Bold.ttf", 19, true, 1},
};
struct Record { unsigned char* fields; const unsigned char* original; uint64_t originalSize; bool bold; };

inline bool inImage(const unsigned char* base, size_t imageSize,
                    const unsigned char* pointer, size_t length) noexcept {
    const uintptr_t start = reinterpret_cast<uintptr_t>(base);
    const uintptr_t address = reinterpret_cast<uintptr_t>(pointer);
    return address >= start && address - start <= imageSize && length <= imageSize - (address - start);
}

// Future host builds may embed a different revision of the same named font.
// Validate its sfnt table directory instead of requiring today's exact length.
inline bool validSfnt(const unsigned char* bytes, size_t size) noexcept {
    if (!bytes || size < 28 || size > 128 * 1024 * 1024) return false;
    const bool outline = bytes[0] == 0 && bytes[1] == 1 && bytes[2] == 0 && bytes[3] == 0;
    const bool opentype = std::memcmp(bytes, "OTTO", 4) == 0;
    if (!outline && !opentype) return false;
    const size_t tables = (static_cast<size_t>(bytes[4]) << 8) | bytes[5];
    if (!tables || tables > 256 || 12 + 16 * tables > size) return false;
    for (size_t i = 0; i < tables; ++i) {
        const auto* entry = bytes + 12 + 16 * i;
        const size_t offset = (static_cast<size_t>(entry[8]) << 24) |
                              (static_cast<size_t>(entry[9]) << 16) |
                              (static_cast<size_t>(entry[10]) << 8) | entry[11];
        const size_t length = (static_cast<size_t>(entry[12]) << 24) |
                              (static_cast<size_t>(entry[13]) << 16) |
                              (static_cast<size_t>(entry[14]) << 8) | entry[15];
        if (offset > size || length > size - offset) return false;
    }
    return true;
}

inline bool locate(unsigned char* base, size_t imageSize, std::vector<Record>& records) {
    records.clear();
    if (!base || imageSize < sizeof(IMAGE_NT_HEADERS64) ||
        !inImage(base, imageSize, base, sizeof(IMAGE_DOS_HEADER))) return false;
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 ||
        static_cast<size_t>(dos->e_lfanew) > imageSize - sizeof(IMAGE_NT_HEADERS64)) return false;
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt->FileHeader.SizeOfOptionalHeader != sizeof(IMAGE_OPTIONAL_HEADER64) ||
        nt->OptionalHeader.SizeOfImage != imageSize) return false;
    const auto sections = IMAGE_FIRST_SECTION(nt);
    if (!inImage(base, imageSize, reinterpret_cast<const unsigned char*>(sections),
                 static_cast<size_t>(nt->FileHeader.NumberOfSections) * sizeof(IMAGE_SECTION_HEADER))) return false;
    std::array<unsigned, sizeof(kFonts) / sizeof(kFonts[0])> counts{};
    for (unsigned index = 0; index < nt->FileHeader.NumberOfSections; ++index) {
        const auto& section = sections[index];
        if (std::strncmp(reinterpret_cast<const char*>(section.Name), ".rdata", 8) != 0) continue;
        if (section.VirtualAddress > imageSize ||
            !inImage(base, imageSize, base + section.VirtualAddress, section.Misc.VirtualSize)) return false;
        const size_t size = section.Misc.VirtualSize;
        for (size_t offset = 0; offset + 32 <= size; offset += 8) {
            unsigned char* fields = base + section.VirtualAddress + offset;
            const char* name = nullptr;
            uint64_t nameSize = 0, sourceSize = 0;
            const unsigned char* source = nullptr;
            std::memcpy(&name, fields, 8);
            std::memcpy(&nameSize, fields + 8, 8);
            std::memcpy(&source, fields + 16, 8);
            std::memcpy(&sourceSize, fields + 24, 8);
            for (size_t font = 0; font < counts.size(); ++font) {
                const auto& expected = kFonts[font];
                if (nameSize != expected.nameSize || sourceSize > 128 * 1024 * 1024 ||
                    !inImage(base, imageSize, reinterpret_cast<const unsigned char*>(name), nameSize) ||
                    !inImage(base, imageSize, source, static_cast<size_t>(sourceSize)) ||
                    std::memcmp(name, expected.name, nameSize) != 0) continue;
                if (!validSfnt(source, static_cast<size_t>(sourceSize)))
                    return false;
                if (++counts[font] > expected.expectedCount) return false;
                records.push_back({fields + 16, source, sourceSize, expected.bold});
            }
        }
    }
    for (size_t font = 0; font < counts.size(); ++font)
        if (counts[font] != kFonts[font].expectedCount) return false;
    return records.size() == 13;
}

struct NativeProtection {
    static bool set(void* address, size_t size, DWORD protection, DWORD* previous) noexcept {
        return VirtualProtect(address, size, protection, previous) != 0;
    }
};
template<class Protection = NativeProtection>
inline bool replace(const std::vector<Record>& records,
                    const std::vector<char>& regular, const std::vector<char>& bold) {
    if (regular.empty() || bold.empty() || records.size() != 13) return false;
    size_t done = 0;
    std::array<DWORD, 13> originalProtection{};
    bool restoredAllPages = true;
    for (const auto& record : records) {
        const auto& font = record.bold ? bold : regular;
        DWORD previous = 0;
        if (!Protection::set(record.fields, 16, PAGE_READWRITE, &previous)) break;
        originalProtection[done] = previous;
        const unsigned char* bytes = reinterpret_cast<const unsigned char*>(font.data());
        const uint64_t length = font.size();
        std::memcpy(record.fields, &bytes, 8);
        std::memcpy(record.fields + 8, &length, 8);
        ++done;
        DWORD restored = 0;
        const bool protectedAgain = Protection::set(record.fields, 16, previous, &restored);
        if (!protectedAgain) { restoredAllPages = false; break; }
    }
    if (done == records.size() && restoredAllPages) return true;
    for (size_t i = 0; i < done; ++i) {
        const auto& record = records[i];
        DWORD previous = 0;
        if (!Protection::set(record.fields, 16, PAGE_READWRITE, &previous)) continue;
        std::memcpy(record.fields, &record.original, 8);
        std::memcpy(record.fields + 8, &record.originalSize, 8);
        DWORD restored = 0;
        Protection::set(record.fields, 16, originalProtection[i], &restored);
    }
    return false;
}
inline bool restore(const std::vector<Record>& records) noexcept {
    bool complete = true;
    for (const auto& record : records) {
        DWORD previous = 0;
        if (!VirtualProtect(record.fields, 16, PAGE_READWRITE, &previous)) {
            complete = false;
            continue;
        }
        std::memcpy(record.fields, &record.original, 8);
        std::memcpy(record.fields + 8, &record.originalSize, 8);
        DWORD restored = 0;
        if (!VirtualProtect(record.fields, 16, previous, &restored)) complete = false;
    }
    return complete;
}
} // namespace JangaFXFontAssets

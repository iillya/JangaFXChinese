#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>
#include "generated_text_profiles.h"

namespace JangaFXCompatibility {

struct ScanResult {
    const unsigned char* address = nullptr;
    unsigned matches = 0;
    bool validImage = false;
};

inline uint64_t fingerprint(const unsigned char* code, const JangaFXProfile::TextProfile& profile) noexcept {
    uint64_t value = 14695981039346656037ULL;
    size_t skip = 0;
    for (size_t i = 0; i < profile.size; ++i) {
        const bool masked = skip < profile.maskCount && profile.masked[skip] == i;
        if (masked) ++skip;
        value = (value ^ (masked ? 0 : code[i])) * 1099511628211ULL;
    }
    return value;
}

// Match one verified code body in executable sections. A changed or ambiguous
// function disables the hook; relocation bytes can vary between host builds.
inline ScanResult scan(const unsigned char* image, size_t imageSize,
                       const JangaFXProfile::TextProfile& profile) noexcept {
    ScanResult result;
    if (!image || imageSize < sizeof(IMAGE_NT_HEADERS64) || profile.size < 8) return result;
    IMAGE_DOS_HEADER dos{};
    std::memcpy(&dos, image, sizeof(dos));
    if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0 ||
        static_cast<size_t>(dos.e_lfanew) > imageSize - sizeof(IMAGE_NT_HEADERS64)) return result;
    IMAGE_NT_HEADERS64 nt{};
    std::memcpy(&nt, image + dos.e_lfanew, sizeof(nt));
    if (nt.Signature != IMAGE_NT_SIGNATURE || nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt.FileHeader.SizeOfOptionalHeader != sizeof(IMAGE_OPTIONAL_HEADER64) ||
        nt.OptionalHeader.SizeOfImage != imageSize) return result;
    const size_t table = static_cast<size_t>(dos.e_lfanew) + sizeof(nt);
    const size_t bytes = static_cast<size_t>(nt.FileHeader.NumberOfSections) * sizeof(IMAGE_SECTION_HEADER);
    if (table > imageSize || bytes > imageSize - table) return result;
    result.validImage = true;
    for (unsigned s = 0; s < nt.FileHeader.NumberOfSections; ++s) {
        IMAGE_SECTION_HEADER section{};
        std::memcpy(&section, image + table + s * sizeof(section), sizeof(section));
        if (!(section.Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        const size_t start = section.VirtualAddress, size = section.Misc.VirtualSize;
        if (start > imageSize || size > imageSize - start) return {};
        if (size < profile.size) continue;
        for (size_t offset = 0; offset <= size - profile.size; ++offset) {
            const unsigned char* candidate = image + start + offset;
            uint64_t prefix = 0;
            std::memcpy(&prefix, candidate, sizeof(prefix));
            if (prefix != profile.prefix || fingerprint(candidate, profile) != profile.fingerprint) continue;
            ++result.matches;
            result.address = candidate;
        }
    }
    if (result.matches != 1) result.address = nullptr;
    return result;
}

} // namespace JangaFXCompatibility

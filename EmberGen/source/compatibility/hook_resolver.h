#pragma once
#include <windows.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <ostream>

namespace EmberGenCompatibility {
struct Edge { unsigned displacement, next; int target; };
struct Profile {
    const char* name;
    unsigned size;
    uint64_t prefix, fingerprint;
    const unsigned* masks;
    size_t maskCount;
    const Edge* edges;
};
inline uint64_t fingerprint(const unsigned char* code, const Profile& profile) {
    uint64_t result = 14695981039346656037ULL;
    size_t mask = 0;
    for (unsigned i = 0; i < profile.size; ++i) {
        const bool skipped = mask < profile.maskCount && profile.masks[mask] == i;
        if (skipped) ++mask;
        result = (result ^ (skipped ? 0 : code[i])) * 1099511628211ULL;
    }
    return result;
}
}
#include "hook_profiles.h"
#include "parser_profile.h"
namespace EmberGenCompatibility {
using Addresses = std::array<const unsigned char*, sizeof(profiles) / sizeof(Profile)>;
inline const unsigned char* scanBody(const unsigned char* base, size_t size, const Profile& profile, std::ostream& log) {
    if (profile.size < 8) return nullptr;
    if (!base || size < sizeof(IMAGE_DOS_HEADER)) return nullptr;
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 ||
        static_cast<size_t>(dos->e_lfanew) + sizeof(IMAGE_NT_HEADERS64) > size) return nullptr;
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt->FileHeader.SizeOfOptionalHeader != sizeof(IMAGE_OPTIONAL_HEADER64) ||
        nt->OptionalHeader.SizeOfImage != size) return nullptr;
    const size_t table = static_cast<size_t>(dos->e_lfanew) + sizeof(IMAGE_NT_HEADERS64);
    if (table + nt->FileHeader.NumberOfSections * sizeof(IMAGE_SECTION_HEADER) > size) return nullptr;
    const auto sections = reinterpret_cast<const IMAGE_SECTION_HEADER*>(base + table);
    const unsigned char* match = nullptr;
    unsigned count = 0;
    for (unsigned s = 0; s < nt->FileHeader.NumberOfSections; ++s) {
        const auto& section = sections[s];
        if (!(section.Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        const size_t start = section.VirtualAddress, length = section.Misc.VirtualSize;
        if (start > size || length > size - start) return nullptr;
        for (size_t offset = 0; offset + profile.size <= length; ++offset) {
            uint64_t prefix;
            std::memcpy(&prefix, base + start + offset, sizeof(prefix));
            if (prefix != profile.prefix) continue;
            const auto code = base + start + offset;
            if (fingerprint(code, profile) != profile.fingerprint) continue;
            match = code;
            ++count;
        }
    }
    log << profile.name << " matches=" << count << '\n';
    return count == 1 ? match : nullptr;
}
inline const unsigned char* scanParser(const unsigned char* base, size_t size, std::ostream& log) {
    return scanBody(base, size, parserProfile, log);
}
inline Addresses scan(const unsigned char* base, size_t size, std::ostream& log) {
    Addresses addresses{};
    if (!base || size < sizeof(IMAGE_DOS_HEADER)) return addresses;
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 ||
        static_cast<size_t>(dos->e_lfanew) + sizeof(IMAGE_NT_HEADERS64) > size) return addresses;
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt->FileHeader.SizeOfOptionalHeader != sizeof(IMAGE_OPTIONAL_HEADER64) ||
        nt->OptionalHeader.SizeOfImage != size) return addresses;
    const size_t table = static_cast<size_t>(dos->e_lfanew) + sizeof(IMAGE_NT_HEADERS64);
    if (table + nt->FileHeader.NumberOfSections * sizeof(IMAGE_SECTION_HEADER) > size) return addresses;
    const auto sections = reinterpret_cast<const IMAGE_SECTION_HEADER*>(base + table);
    std::array<unsigned, addresses.size()> matches{};
    for (unsigned s = 0; s < nt->FileHeader.NumberOfSections; ++s) {
        const auto& section = sections[s];
        if (!(section.Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        const size_t start = section.VirtualAddress, length = section.Misc.VirtualSize;
        if (start > size || length > size - start) return {};
        for (size_t offset = 0; offset + 8 <= length; ++offset) {
            uint64_t prefix;
            std::memcpy(&prefix, base + start + offset, sizeof(prefix));
            for (size_t i = 0; i < addresses.size(); ++i) {
                const auto& profile = profiles[i];
                if (prefix != profile.prefix || profile.size > length - offset) continue;
                const auto code = base + start + offset;
                if (fingerprint(code, profile) != profile.fingerprint) continue;
                ++matches[i]; addresses[i] = code;
            }
        }
    }
    for (size_t i = 0; i < addresses.size(); ++i) {
        if (matches[i] != 1) addresses[i] = nullptr;
        log << profiles[i].name << " matches=" << matches[i] << '\n';
    }
    // Refuse a matching body if its direct dependency points elsewhere.
    // Iterate to propagate unavailable dependencies to their consumers.
    for (size_t pass = 0; pass < addresses.size(); ++pass)
        for (size_t i = 0; i < addresses.size(); ++i) {
            if (!addresses[i]) continue;
            for (const Edge* edge = profiles[i].edges; edge->target >= 0; ++edge) {
                int32_t relative;
                std::memcpy(&relative, addresses[i] + edge->displacement, sizeof(relative));
                const auto target = reinterpret_cast<intptr_t>(addresses[i]) + edge->next + relative;
                if (!addresses[edge->target] || target != reinterpret_cast<intptr_t>(addresses[edge->target])) {
                    log << profiles[i].name << " dependency rejected\n";
                    addresses[i] = nullptr; break;
                }
            }
        }
    return addresses;
}
}

#pragma once
#include "lazy_glyph.h"
#include "outline_profiles.h"

namespace EmberGenCompatibility {
struct OutlineAddresses {
    const unsigned char* load = nullptr;
    const unsigned char* render = nullptr;
    const void* measureCaller = nullptr;
    const void* renderCaller = nullptr;
};
inline bool matchesBody(const unsigned char* image, size_t size,
                        const unsigned char* code, const Profile& profile) noexcept {
    if (!image || !code) return false;
    const auto base = reinterpret_cast<uintptr_t>(image), address = reinterpret_cast<uintptr_t>(code);
    return address >= base && address - base <= size && profile.size <= size - (address - base) &&
        fingerprint(code, profile) == profile.fingerprint;
}
inline const unsigned char* calledBody(const unsigned char* image, size_t size,
                                      const unsigned char* code, unsigned offset) noexcept {
    if (!image || !code) return nullptr;
    const auto base = reinterpret_cast<uintptr_t>(image), address = reinterpret_cast<uintptr_t>(code);
    if (address < base || address - base > size || offset > size - (address - base) ||
        5 > size - (address - base) - offset || code[offset] != 0xe8) return nullptr;
    int32_t displacement = 0;
    std::memcpy(&displacement, code + offset + 1, sizeof(displacement));
    const int64_t target = static_cast<int64_t>(address - base) + offset + 5 + displacement;
    return target >= 0 && static_cast<uint64_t>(target) < size ? image + target : nullptr;
}
inline OutlineAddresses resolveOutlineReuse(const unsigned char* image, size_t size,
                                           const unsigned char* glyphBuild) noexcept {
    if (!matchesBody(image, size, glyphBuild, glyphBuildProfile)) return {};
    const auto load = calledBody(image, size, glyphBuild, 394);
    if (!load || calledBody(image, size, glyphBuild, 500) != load ||
        !matchesBody(image, size, load, outlineLoadProfile)) return {};
    const auto render = calledBody(image, size, load, 1988);
    if (!matchesBody(image, size, render, outlineRenderProfile)) return {};
    return {load, render, glyphBuild + 399, glyphBuild + 505};
}
}

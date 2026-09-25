#pragma once
#include "hook_resolver.h"

namespace EmberGenCompatibility {
// Optional optimization of the existing font_init ASCII prefill loop. This
// profile is from 1.2.12; all core translation hooks remain available if it
// does not match. No disk patch or unverified absolute function address.
inline constexpr unsigned glyphMasks[] = {218,219,220,221,268,269,270,271,286,287,288,289,
    325,326,327,328,457,458,459,460,471,472,473,474};
inline constexpr Profile glyphProfile{"glyph_lookup",497,0x5441554156415741ULL,0x9b0c12b4bf6a9062ULL,
    glyphMasks,24,nullptr};
inline constexpr size_t prefillCallOffset = 4296;
struct LazyGlyph { const unsigned char* function = nullptr; const void* caller = nullptr; };
inline LazyGlyph resolveLazyGlyph(const unsigned char* image, size_t size, const unsigned char* font) {
    if (!image || !font) return {};
    const auto base = reinterpret_cast<uintptr_t>(image), address = reinterpret_cast<uintptr_t>(font);
    if (address < base || address - base > size || profiles[1].size > size - (address - base)) return {};
    // Also verify the full caller; the loop's ignored return value is essential.
    if (fingerprint(font, profiles[1]) != profiles[1].fingerprint || font[prefillCallOffset] != 0xe8) return {};
    int32_t displacement = 0;
    std::memcpy(&displacement, font + prefillCallOffset + 1, sizeof(displacement));
    const auto next = static_cast<int64_t>(address - base + prefillCallOffset + 5);
    const auto target = next + displacement;
    if (target < 0 || static_cast<uint64_t>(target) > size || glyphProfile.size > size - static_cast<size_t>(target)) return {};
    const auto function = image + target;
    if (fingerprint(function, glyphProfile) != glyphProfile.fingerprint) return {};
    return {function, font + prefillCallOffset + 5};
}
inline bool deferAsciiPrefill(bool replacementFont, const void* caller, const void* prefillCaller, int codepoint) noexcept {
    return replacementFont && prefillCaller && caller == prefillCaller && codepoint >= 32 && codepoint < 127;
}
// Diagnostic-only caller used to distinguish a newly allocated glyph from an
// existing glyph-index hit. Reviewed 1.2.12 body; production never hooks it.
inline constexpr unsigned glyphBuildMasks[] = {208,209,210,211,308,309,310,311,395,396,397,398,431,432,433,434,501,502,503,504,680,681,682,683,854,855,856,857,921,922,923,924,982,983,984,985,1119,1120,1121,1122,1222,1223,1224,1225,1279,1280,1281,1282,1456,1457,1458,1459,1483,1484,1485,1486,1574,1575,1576,1577,1652,1653,1654,1655,1722,1723,1724,1725,2155,2156,2748,2749,2750,2751,2871,2872,2873,2874,2895,2896,2897,2898,2911,2912,2913,2914,2968,2969,2970,2971,2975,2976,2977,2978,2983,2984,2985,2986,2992,2993,2994,2995,2999,3000,3001,3002,3009,3010,3011,3012,3016,3017,3018,3019,3023,3024,3025,3026,3033,3034,3035,3036,3040,3041,3042,3043,3047,3048,3049,3050,3057,3058,3059,3060};
inline constexpr Profile glyphBuildProfile{"glyph_build",3062,0x5441554156415741ULL,0x100a6453ab6361abULL,
    glyphBuildMasks,sizeof(glyphBuildMasks)/sizeof(glyphBuildMasks[0]),nullptr};
inline const unsigned char* resolveGlyphBuild(const unsigned char* image, size_t size, const LazyGlyph& glyph) {
    if (!image || !glyph.function) return nullptr;
    const auto base = reinterpret_cast<uintptr_t>(image), address = reinterpret_cast<uintptr_t>(glyph.function);
    if (address < base || address - base > size || glyphProfile.size > size - (address - base)) return nullptr;
    if (fingerprint(glyph.function, glyphProfile) != glyphProfile.fingerprint || glyph.function[324] != 0xe9) return nullptr;
    int32_t displacement = 0;
    std::memcpy(&displacement, glyph.function + 325, 4);
    const auto target = static_cast<int64_t>(address - base + 329) + displacement;
    if (target < 0 || static_cast<uint64_t>(target) > size || glyphBuildProfile.size > size - static_cast<size_t>(target)) return nullptr;
    const auto function = image + target;
    return fingerprint(function, glyphBuildProfile) == glyphBuildProfile.fingerprint ? function : nullptr;
}
}

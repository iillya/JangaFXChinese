#pragma once
#include "text_resolver.h"
#include "generated_font_profiles.h"

namespace JangaFXCompatibility {
inline bool matches(const unsigned char* image, size_t size, const unsigned char* code,
                    const JangaFXProfile::TextProfile& profile) noexcept {
    const auto base = reinterpret_cast<uintptr_t>(image), address = reinterpret_cast<uintptr_t>(code);
    return image && code && address >= base && address - base <= size &&
        profile.size <= size - (address - base) && fingerprint(code, profile) == profile.fingerprint;
}
inline const unsigned char* callTarget(const unsigned char* image, size_t size,
                                     const unsigned char* code, unsigned offset, unsigned char opcode = 0xe8) noexcept {
    const auto base = reinterpret_cast<uintptr_t>(image), address = reinterpret_cast<uintptr_t>(code);
    if (!image || !code || address < base || address - base > size || offset > size - (address - base) ||
        5 > size - (address - base) - offset || code[offset] != opcode) return nullptr;
    int32_t displacement = 0; std::memcpy(&displacement, code + offset + 1, 4);
    const int64_t target = static_cast<int64_t>(address - base) + offset + 5 + displacement;
    return target >= 0 && static_cast<uint64_t>(target) < size ? image + target : nullptr;
}
struct FontAddresses {
    const unsigned char* lookup = nullptr;
    const unsigned char* init = nullptr;
    const unsigned char* load = nullptr;
    const unsigned char* render = nullptr;
    const unsigned char* setSize = nullptr;
    const unsigned char* request = nullptr;
    const void* prefillCaller = nullptr;
    const void* measureCaller = nullptr;
    const void* renderCaller = nullptr;
    const void* sizeCallers[3]{};
};
inline FontAddresses resolveFonts(const unsigned char* image, size_t size,
                                 const unsigned char* convert) noexcept {
    using namespace JangaFXFontProfile;
    FontAddresses result;
    if (!matches(image, size, convert, JangaFXProfile::profiles[0])) return result;
    // Verify both converter branches, then their complete glyph lookup body.
    const auto glyph = callTarget(image, size, convert, 486);
    if (!matches(image, size, glyph, lookup) || callTarget(image, size, convert, 729) != glyph) return result;
    result.lookup = glyph;
    const auto initializer = scan(image, size, font_init).address;
    if (initializer && callTarget(image, size, initializer, 1704) == glyph) {
        result.init = initializer; result.prefillCaller = initializer + 1709;
    }
    const auto builder = callTarget(image, size, glyph, 156);
    if (!matches(image, size, builder, build)) return result;
    const auto bitmap = callTarget(image, size, builder, 188);
    if (!matches(image, size, bitmap, raster)) return result;
    const auto loader = callTarget(image, size, bitmap, 71);
    if (callTarget(image, size, bitmap, 129) != loader || !matches(image, size, loader, load)) return result;
    // FT_LOAD_RENDER takes a tail jump; the preceding CALL is a distinct slot
    // transform helper with a different ABI and must never be used as renderer.
    const auto renderer = callTarget(image, size, loader, 1917, 0xe9);
    if (!matches(image, size, renderer, render)) return result;
    result.load = loader; result.render = renderer;
    result.measureCaller = bitmap + 76; result.renderCaller = bitmap + 134;
    const auto setter = callTarget(image, size, glyph, 115);
    if (callTarget(image, size, glyph, 316) != setter || callTarget(image, size, bitmap, 48) != setter ||
        !matches(image, size, setter, set_size)) return result;
    const auto dispatcher = callTarget(image, size, setter, 96);
    if (!matches(image, size, dispatcher, request_size)) return result;
    const auto driver = scan(image, size, tt_request).address;
    if (!driver) return result;
    const auto nominalSize = callTarget(image, size, driver, 27);
    const auto reset = callTarget(image, size, driver, 116);
    if (!matches(image, size, nominalSize, nominal) || callTarget(image, size, driver, 85) != nominalSize ||
        !matches(image, size, reset, tt_reset) || callTarget(image, size, driver, 251) != reset) return result;
    result.setSize = setter; result.request = driver;
    result.sizeCallers[0] = glyph + 120; result.sizeCallers[1] = glyph + 321; result.sizeCallers[2] = bitmap + 53;
    return result;
}
}

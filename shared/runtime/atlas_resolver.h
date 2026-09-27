#pragma once
#include "font_resolver.h"
#include "generated_atlas_profiles.h"

namespace JangaFXCompatibility {
struct AtlasAddresses { const unsigned char* build = nullptr; const unsigned char* pack = nullptr; };
// The caller supplies the already fingerprinted glyph builder. Verify the
// complete allocator/packer dependency chain; never use fixed production RVAs.
inline AtlasAddresses resolveAtlasPages(const unsigned char* image,size_t size,
                                       const unsigned char* verifiedBuilder,bool modern) noexcept {
    using namespace JangaFXAtlasProfile;
    if (!verifiedBuilder) return {};
    if (!modern) {
        const auto pack = callTarget(image,size,verifiedBuilder,679);
        if (!matches(image,size,pack,legacy_pack) ||
            callTarget(image,size,verifiedBuilder,1573) != pack) return {};
        return {verifiedBuilder,pack};
    }
    if (!matches(image,size,verifiedBuilder,JangaFXFontProfile::build)) return {};
    const auto bitmap = callTarget(image,size,verifiedBuilder,188);
    if (!matches(image,size,bitmap,JangaFXFontProfile::raster)) return {};
    const auto allocator = callTarget(image,size,bitmap,214);
    if (!matches(image,size,allocator,modern_allocate)) return {};
    const auto pack = callTarget(image,size,allocator,69);
    if (!matches(image,size,pack,modern_pack) || callTarget(image,size,allocator,470) != pack) return {};
    return {verifiedBuilder,pack};
}
}

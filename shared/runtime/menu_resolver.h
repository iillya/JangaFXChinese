#pragma once
#include <array>
#include "text_resolver.h"
#include "generated_menu_profiles.h"

namespace JangaFXCompatibility {
using MenuAddresses = std::array<const unsigned char*,
    sizeof(JangaFXMenuProfile::profiles) / sizeof(JangaFXProfile::TextProfile)>;

inline MenuAddresses resolveMenu(const unsigned char* image, size_t size,
                                const unsigned char* converter) noexcept {
    MenuAddresses addresses{};
    for (size_t i = 0; i < addresses.size(); ++i)
        addresses[i] = scan(image, size, JangaFXMenuProfile::profiles[i]).address;
    for (const auto& dependency : JangaFXMenuProfile::dependencies) {
        const auto* source = addresses[dependency.source];
        const auto* target = addresses[dependency.target];
        if (!source || !target) return {};
        int32_t relative = 0;
        std::memcpy(&relative, source + dependency.displacement, sizeof(relative));
        if (reinterpret_cast<intptr_t>(source) + dependency.next + relative !=
            reinterpret_cast<intptr_t>(target)) return {};
    }
    // The native menu measure path must lead to this product's verified
    // converter, not a different function with a matching relocation mask.
    if (!addresses.back() || !converter) return {};
    int32_t relative = 0;
    std::memcpy(&relative, addresses.back() + 49, sizeof(relative));
    if (reinterpret_cast<intptr_t>(addresses.back()) + 53 + relative !=
        reinterpret_cast<intptr_t>(converter)) return {};
    for (const auto* address : addresses) if (!address) return {};
    return addresses;
}
} // namespace JangaFXCompatibility

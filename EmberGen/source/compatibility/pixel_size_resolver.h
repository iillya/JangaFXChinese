#pragma once
#include "outline_resolver.h"
#include "pixel_size_profiles.h"

namespace EmberGenCompatibility {
struct PixelSizeAddresses {
    const unsigned char* set = nullptr;
    const unsigned char* request = nullptr;
    const void* primaryCaller = nullptr;
    const void* fallbackCaller = nullptr;
};
inline PixelSizeAddresses resolvePixelSizeReuse(const unsigned char* image, size_t size,
                                              const unsigned char* lookup, std::ostream& log) {
    if (!matchesBody(image, size, lookup, glyphProfile)) return {};
    const auto set = calledBody(image, size, lookup, 267);
    if (!set || calledBody(image, size, lookup, 456) != set ||
        !matchesBody(image, size, set, pixelSizeProfile)) return {};
    const auto nominal = calledBody(image, size, set, 530);
    if (!matchesBody(image, size, nominal, nominalRequestProfile)) return {};
    const auto request = scanBody(image, size, trueTypeRequestProfile, log);
    if (!request || calledBody(image, size, request, 83) != nominal) return {};
    const auto reset = calledBody(image, size, request, 191);
    if (!reset || calledBody(image, size, request, 126) != reset ||
        !matchesBody(image, size, reset, trueTypeResetProfile)) return {};
    return {set, request, lookup + 272, lookup + 461};
}
}

#pragma once
#include <cstdint>
#include <cstring>

namespace EmberGenChinese {
inline bool usesSizeRequest(void* face, const void* request) noexcept {
    if (!face || !request) return false;
    const unsigned char* driver = nullptr;
    const unsigned char* descriptor = nullptr;
    const void* callback = nullptr;
    std::memcpy(&driver, static_cast<const unsigned char*>(face) + 0x90, sizeof(driver));
    if (!driver) return false;
    std::memcpy(&descriptor, driver + 0x18, sizeof(descriptor));
    if (!descriptor) return false;
    std::memcpy(&callback, descriptor + 0x98, sizeof(callback));
    return callback == request;
}
// Read the current active FreeType size, never cache a face pointer. Only the
// reviewed host's nominal square request (width=0 or width=height) qualifies.
inline bool sameNominalPixelSize(void* face, unsigned width, unsigned height) noexcept {
    if (!face || (width && width != height) || !height || height > 65535) return false;
    const auto bytes = static_cast<const unsigned char*>(face);
    unsigned flags = 0;
    unsigned short units = 0;
    const unsigned char* size = nullptr;
    std::memcpy(&flags, bytes + 8, sizeof(flags));
    if (!(flags & 1) || (flags & ((1u << 1) | (1u << 8) | (1u << 14) | (1u << 17)))) return false;
    std::memcpy(&units, bytes + 0x68, sizeof(units));
    std::memcpy(&size, bytes + 0x80, sizeof(size));
    if (!size || !units) return false;
    void* owner = nullptr;
    unsigned short x = 0, y = 0;
    int32_t xScale = 0, yScale = 0;
    std::memcpy(&owner, size, sizeof(owner));
    std::memcpy(&x, size + 0x18, sizeof(x));
    std::memcpy(&y, size + 0x1a, sizeof(y));
    std::memcpy(&xScale, size + 0x1c, sizeof(xScale));
    std::memcpy(&yScale, size + 0x20, sizeof(yScale));
    const auto expected = ((static_cast<uint64_t>(height) << 22) + units / 2) / units;
    return owner == face && x == height && y == height && expected <= INT32_MAX &&
        xScale == static_cast<int32_t>(expected) && yScale == static_cast<int32_t>(expected);
}
template<class SetSize, class Allowed>
int setPixelSize(void* face, unsigned width, unsigned height, const void* caller,
                 const void* primaryCaller, const void* fallbackCaller,
                 SetSize invokeNative, Allowed allowed, bool* reused = nullptr) {
    if (reused) *reused = false;
    if (((primaryCaller && caller == primaryCaller) || (fallbackCaller && caller == fallbackCaller)) &&
        sameNominalPixelSize(face, width, height) && allowed(face)) {
        if (reused) *reused = true;
        return 0;
    }
    return invokeNative();
}
}

#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>

namespace JangaFXAtlas {
// Used only with the complete verified builder/packer pair. Cached lookups
// don't acquire this lock; all native glyph creation, including shaping, does.
inline SRWLOCK creationLock = SRWLOCK_INIT;
inline thread_local unsigned creationDepth = 0;
inline thread_local void* activeLibrary = nullptr;
inline constexpr unsigned pageSize = 1024;
struct State {
    void* library;
    void* previous;
    uint32_t width, height;
    bool resized;
};
inline uint32_t read(const void* object, size_t offset) noexcept {
    uint32_t result; std::memcpy(&result, static_cast<const unsigned char*>(object)+offset, 4); return result;
}
inline void write(void* object, size_t offset, uint32_t value) noexcept {
    std::memcpy(static_cast<unsigned char*>(object)+offset, &value, 4);
}
inline State enter(void* font, size_t sizeOffset) noexcept {
    State state{nullptr, activeLibrary, 0, 0, false};
    bool completed = false;
    if (creationDepth++ == 0) AcquireSRWLockExclusive(&creationLock);
    __try {
        std::memcpy(&state.library, font, sizeof(state.library));
        state.width = read(state.library, 0x48);
        state.height = read(state.library, 0x50);
        float size;
        std::memcpy(&size, static_cast<const unsigned char*>(font) + sizeOffset, sizeof(size));
        // Unknown native configurations and large display sizes keep their defaults.
        if (size >= 6 && size <= 96 && state.width == 4096 && state.height == 4096) {
            state.resized = true;
            write(state.library, 0x48, pageSize);
            write(state.library, 0x50, pageSize);
        }
        activeLibrary = state.resized || state.previous == state.library ? state.library : nullptr;
        completed = true;
    } __finally {
        // A native access exception can occur before the adapter obtains State.
        // Propagate it while releasing the lock, so a caught host exception does
        // not deadlock all subsequent glyph creation.
        if (!completed) {
            if (state.resized) {
                write(state.library, 0x48, state.width);
                write(state.library, 0x50, state.height);
            }
            activeLibrary = state.previous;
            if (--creationDepth == 0) ReleaseSRWLockExclusive(&creationLock);
        }
    }
    return state;
}
inline void leave(const State& state) noexcept {
    if (state.resized) { write(state.library,0x48,state.width); write(state.library,0x50,state.height); }
    activeLibrary = state.previous;
    if (--creationDepth == 0) ReleaseSRWLockExclusive(&creationLock);
}
inline uint32_t extent(uint32_t needed) noexcept {
    uint32_t value = pageSize;
    while (value < needed && value < 4096) value *= 2;
    return value;
}
inline void rendered(void* face,int flags,int status) noexcept {
    if (!activeLibrary || status != 0 || !(flags & 4)) return;
    // Complete verified FT load/render bodies and raster caller establish these
    // bitmap fields. Grow the next-page defaults before native allocation, even
    // when the library has no existing page for fits() to inspect.
    void* slot = nullptr; std::memcpy(&slot,static_cast<unsigned char*>(face)+0x78,sizeof(slot));
    if (!slot) return;
    const auto width = extent(read(slot,0x6c)+2), height = extent(read(slot,0x68)+2);
    if (width > read(activeLibrary,0x48)) write(activeLibrary,0x48,width);
    if (height > read(activeLibrary,0x50)) write(activeLibrary,0x50,height);
}
inline bool fits(void* page, int width, int height) noexcept {
    if (!page || width < 0 || height < 0) return true;
    const auto pageWidth = read(page,0x10), pageHeight = read(page,0x14);
    // Preserve original 4096-page handling. Smaller pages must not accept an
    // over-wide new shelf: the native shelf insertion checks only its height.
    if (pageWidth >= 4096 && pageHeight >= 4096) return true;
    const auto neededWidth = static_cast<uint32_t>(width)+1;
    const auto neededHeight = static_cast<uint32_t>(height)+1;
    if (neededWidth <= pageWidth && neededHeight <= pageHeight) return true;
    void* library = nullptr; std::memcpy(&library,page,sizeof(library));
    if (library && library == activeLibrary) {
        const auto enlargedWidth = extent(neededWidth), enlargedHeight = extent(neededHeight);
        if (enlargedWidth > read(library,0x48)) write(library,0x48,enlargedWidth);
        if (enlargedHeight > read(library,0x50)) write(library,0x50,enlargedHeight);
    }
    return false;
}
}

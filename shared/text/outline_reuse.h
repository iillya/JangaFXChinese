#pragma once
#include <cstdint>
#include <cstring>

namespace EmberGenChinese {
// Reuse only the two adjacent, fingerprinted calls for one newly drawn glyph.
// Nothing survives another load, font destruction, draw or thread. The native
// renderer still owns the outline, rasterization, atlas, metrics and bitmap.
class OutlineReuse {
    struct Pending { void* face = nullptr; void* slot = nullptr; unsigned glyph = 0; } pending;
    static void* glyphSlot(void* face) noexcept {
        void* slot = nullptr;
        if (face) std::memcpy(&slot, static_cast<const unsigned char*>(face) + 0x78, sizeof(slot));
        return slot;
    }
    static bool hasOutline(void* slot, unsigned glyph) noexcept {
        if (!slot) return false;
        unsigned index = 0, format = 0;
        const auto bytes = static_cast<const unsigned char*>(slot);
        std::memcpy(&index, bytes + 0x18, sizeof(index));
        std::memcpy(&format, bytes + 0x60, sizeof(format));
        return index == glyph && format == 0x6f75746c; // FT_GLYPH_FORMAT_OUTLINE
    }
public:
    template<class Load, class Render, class Allowed>
    int get(void* face, unsigned glyph, int flags, const void* caller,
            const void* measureCaller, const void* renderCaller,
            Load load, Render render, Allowed allowed, bool* reused = nullptr) {
        if (reused) *reused = false;
        const Pending before = pending;
        pending = {}; // Every unrelated load cancels the adjacent-call proof.
        if (renderCaller && caller == renderCaller && flags == 0x100004 && face &&
            face == before.face && glyph == before.glyph && before.slot == glyphSlot(face) &&
            hasOutline(before.slot, glyph)) {
            const int result = render(before.slot);
            if (!result) {
                if (reused) *reused = true;
                return 0;
            }
            // Rendering failure may have changed the slot. Reload exactly as
            // the host would; never retain a failed or partially rendered glyph.
            return load();
        }
        const int result = load();
        if (!result && measureCaller && caller == measureCaller && flags == 0 && face && allowed(face)) {
            const auto slot = glyphSlot(face);
            if (hasOutline(slot, glyph)) pending = {face, slot, glyph};
        }
        return result;
    }
};
// Public FreeType Win64 fields, additionally covered by the caller/callee
// fingerprints. Only our two process-lifetime memory fonts are eligible.
inline bool replacementOutlineFace(void* face, const char* regular, const char* bold) noexcept {
    if (!face || (!regular && !bold)) return false;
    const auto bytes = static_cast<const unsigned char*>(face);
    unsigned flags = 0;
    std::memcpy(&flags, bytes + 8, sizeof(flags));
    if (flags & ((1u << 14) | (1u << 17))) return false; // Color / sbix uses LOAD_COLOR semantics.
    const unsigned char* stream = nullptr;
    std::memcpy(&stream, bytes + 0xa0, sizeof(stream));
    if (!stream) return false;
    const char* data = nullptr;
    std::memcpy(&data, stream, sizeof(data));
    return data && (data == regular || data == bold);
}
}

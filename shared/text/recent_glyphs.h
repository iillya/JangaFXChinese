#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <sal.h>

namespace JangaFXText {
// A new zoom size otherwise dirties the whole native atlas once per label.
// Seed only a bounded, recently observed neighboring size before its first draw.
// Native glyphs, metrics, atlas ownership and rendering remain host-controlled.
class RecentGlyphs {
public:
    static constexpr size_t fontLimit = 32, glyphLimit = 128;
    static constexpr uint64_t activityLimit = 8192;
    struct Seed { std::array<uint32_t,glyphLimit> points{}; size_t count = 0; };
private:
    struct Font {
        const void* key = nullptr;
        const void* owner = nullptr;
        unsigned weight = 0, size = 0;
        uint64_t used = 0;
        std::array<uint32_t,glyphLimit> points{};
        std::array<uint32_t,256> membership{};
        size_t count = 0, cursor = 0;
        static uint8_t slot(uint32_t cp) noexcept { return static_cast<uint8_t>((cp * 2654435761u) >> 24); }
        bool contains(uint32_t cp) const noexcept {
            size_t i = slot(cp);
            while (membership[i]) { if (membership[i] == cp) return true; i = (i+1) & 255; }
            return false;
        }
        void insert(uint32_t cp) noexcept {
            size_t i = slot(cp);
            while (membership[i]) i = (i+1) & 255;
            // The initial hash and every probe wrap to eight bits. State that
            // loop invariant for MSVC's analyzer without adding a draw-time check.
            _Analysis_assume_(i < membership.size());
            membership[i] = cp;
        }
        void erase(uint32_t cp) noexcept {
            size_t i = slot(cp);
            while (membership[i] && membership[i] != cp) i = (i+1) & 255;
            _Analysis_assume_(i < membership.size());
            if (!membership[i]) return;
            membership[i] = 0;
            // Reinsert the following cluster; no tombstone buildup in a long session.
            for (i = (i+1) & 255; membership[i]; i = (i+1) & 255) {
                const auto value = membership[i]; membership[i] = 0; insert(value);
            }
        }
        void add(uint32_t cp) noexcept {
            if (contains(cp)) return;
            if (count == glyphLimit) erase(points[cursor]); else ++count;
            points[cursor] = cp; cursor = (cursor+1) % glyphLimit; insert(cp);
        }
    };
    // Allocate only on the UI thread that actually registers replacement fonts.
    // A large static TLS array would reserve this space on every simulation thread.
    std::unique_ptr<std::array<Font,fontLimit>> fonts;
    Font* last = nullptr;
    uint64_t serial = 0;
public:
    void forgotten(const void* key) noexcept {
        if (!fonts) return;
        for (auto& font : *fonts) if (font.key == key) {
            if (last == &font) last = nullptr;
            font = Font{};
            break;
        }
    }
    Seed registered(const void* key,const void* owner,unsigned weight,unsigned size) noexcept {
        Seed seed;
        if (!key || !owner || !weight || size < 6 || size > 96) { forgotten(key); return seed; }
        if (!fonts) {
            try { fonts = std::make_unique<std::array<Font,fontLimit>>(); } catch (...) { return seed; }
        }
        const Font* source = nullptr;
        unsigned closest = 0xffffffffu;
        Font* target = nullptr;
        for (auto& font : *fonts) {
            if (font.key == key) target = &font;
            if (!font.key || font.key == key || font.owner != owner || font.weight != weight ||
                !font.used || !font.count || serial - font.used > activityLimit) continue;
            const unsigned distance = size > font.size ? size-font.size : font.size-size;
            // Equal-size logical aliases are safe too; no speculative size range.
            if (distance > size/4 + 1) continue;
            if (distance < closest || (distance == closest && (!source || font.used > source->used))) {
                source = &font; closest = distance;
            }
        }
        if (source) {
            seed.count = source->count;
            const size_t first = source->count == glyphLimit ? source->cursor : 0;
            for (size_t i = 0; i < seed.count; ++i) seed.points[i] = source->points[(first+i) % glyphLimit];
        }
        if (!target) for (auto& font : *fonts) {
            if (!font.key) { target = &font; break; }
            if (!target || font.used < target->used) target = &font;
        }
        if (!target) return {};
        // Native address reuse is a new registration, never an old pointer hit.
        *target = Font{}; target->key = key; target->owner = owner; target->weight = weight; target->size = size;
        for (size_t i = 0; i < seed.count; ++i) target->add(seed.points[i]);
        last = target;
        return seed;
    }
    void observed(const void* key,int cp) noexcept {
        if (!fonts || cp < 32 || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) return;
        Font* font = last;
        if (!font || font->key != key) {
            font = nullptr;
            for (auto& item : *fonts) if (item.key == key) { font = &item; break; }
            if (!font) return;
            last = font;
        }
        font->used = ++serial;
        font->add(static_cast<uint32_t>(cp));
    }
    size_t storageBytes() const noexcept { return fonts ? sizeof(*fonts) : 0; }
};
}

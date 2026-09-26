#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

namespace EmberGenChinese {
enum class ReplacementFont { None, Regular, Bold };
// Both source families already use identical replacement bytes. Let the host
// share its own font/glyph cache for equal weight and size. Stable private names
// avoid colliding with an original font loaded before translation initialization.
// No native pointer cache, size rounding, rasterization or lifetime changes.
inline std::string_view replacementFontKey(ReplacementFont font) noexcept {
    switch (font) {
    case ReplacementFont::Regular: return "EmberGenChinese:YaHei:Regular";
    case ReplacementFont::Bold: return "EmberGenChinese:YaHei:Bold";
    default: return {};
    }
}
inline ReplacementFont replacementFont(std::string_view name) noexcept {
    // Zoom can request another size using the name stored on an existing font.
    // Recognize our own canonical keys too, or those requests lose both the
    // replacement-byte selection and the replacement-only prefill guard.
    if (name == "Roboto-Medium.ttf" || name == "RobotoMono-Medium.ttf" ||
        name == replacementFontKey(ReplacementFont::Regular)) return ReplacementFont::Regular;
    if (name == "Roboto-Bold.ttf" || name == "RobotoMono-Bold.ttf" ||
        name == replacementFontKey(ReplacementFont::Bold)) return ReplacementFont::Bold;
    return ReplacementFont::None;
}
// Own short source bytes: UI callers frequently reuse mutable string buffers.
// Direct-mapped entries have fixed storage; misses and collisions are harmless.
class TranslationCache {
    struct Entry {
        std::array<char, 256> source{};
        std::array<char, 384> generated{};
        const std::string* stable = nullptr;
        size_t sourceSize = 0, generatedSize = 0;
        bool occupied = false, translated = false;
    };
    std::array<Entry, 256> entries{};
    struct LongEntry {
        std::string source, generated;
        const std::string* stable = nullptr;
        size_t bytes = 0;
        bool translated = false;
    };
    std::array<LongEntry, 16> longEntries{};
    size_t longBytes = 0;
public:
    static constexpr size_t maxSourceBytes = 16384;
    static constexpr size_t maxLongBytes = 64 * 1024;
    struct Result {
        bool cached = false, translated = false;
        std::string_view text;
        const std::string* stable = nullptr;
    };
    static bool accepts(std::string_view source) noexcept { return !source.empty() && source.size() <= 256; }
    static size_t slot(std::string_view source) noexcept {
        return std::hash<std::string_view>{}(source) & 255;
    }
    Result find(std::string_view source) const noexcept {
        if (source.empty() || source.size() > maxSourceBytes) return {};
        if (!accepts(source)) {
            const auto& entry = longEntries[slot(source) & 15];
            if (source != entry.source) return {};
            return {true, entry.translated, entry.stable ? std::string_view(*entry.stable) :
                std::string_view(entry.generated), entry.stable};
        }
        const auto& entry = entries[slot(source)];
        if (!entry.occupied || entry.sourceSize != source.size() ||
            std::memcmp(entry.source.data(), source.data(), source.size()) != 0) return {};
        return {true, entry.translated, entry.stable ? std::string_view(*entry.stable) :
            std::string_view(entry.generated.data(), entry.generatedSize), entry.stable};
    }
    void remember(std::string_view source, const std::string* stable, const std::string* generated) noexcept {
        if (source.empty() || source.size() > maxSourceBytes) return;
        if (!accepts(source)) {
            // Own mutable UI buffers and cache long misses as well as hits.
            // Allocate only on a miss, with a fixed total storage budget.
            if (generated && generated->size() > maxSourceBytes) return;
            try {
                LongEntry next{std::string(source), generated ? *generated : std::string(),
                    stable, 0, stable || generated};
                next.bytes = next.source.capacity() + next.generated.capacity() + 2;
                if (next.bytes > maxLongBytes) return;
                auto& target = longEntries[slot(source) & 15];
                auto release = [](LongEntry& entry) noexcept {
                    LongEntry empty;
                    entry.source.swap(empty.source);
                    entry.generated.swap(empty.generated);
                    entry.stable = nullptr; entry.bytes = 0; entry.translated = false;
                };
                longBytes -= target.bytes;
                release(target);
                for (auto& entry : longEntries) {
                    if (longBytes + next.bytes <= maxLongBytes) break;
                    longBytes -= entry.bytes;
                    release(entry);
                }
                longBytes += next.bytes;
                target = std::move(next);
            } catch (...) { /* Cache allocation failure leaves native lookup available. */ }
            return;
        }
        if (generated && generated->size() > 384) return;
        auto& entry = entries[slot(source)];
        std::memcpy(entry.source.data(), source.data(), source.size());
        entry.sourceSize = source.size(); entry.stable = stable;
        entry.generatedSize = generated ? generated->size() : 0;
        if (generated) std::memcpy(entry.generated.data(), generated->data(), generated->size());
        entry.translated = stable || generated; entry.occupied = true;
    }
    size_t longStorageBytes() const noexcept { return longBytes; }
};

// Native conversion retains its returned glyph pointers for drawing. Reuse
// those same pointers only within that conversion's lifetime, never across
// draws, font destruction or an initialization call. No host state is written.
class ConversionGlyphCache {
    struct Entry { const void* font = nullptr; void* glyph = nullptr; int codepoint = 0; uint32_t generation = 0; };
    std::array<Entry, 256> entries{};
    uint32_t generation = 0;
    unsigned depth = 0;
public:
    void invalidate() noexcept {
        if (++generation == 0) { entries = {}; generation = 1; }
    }
    struct Scope {
        ConversionGlyphCache& cache;
        explicit Scope(ConversionGlyphCache& value) noexcept : cache(value) {
            if (!cache.depth++) cache.invalidate();
        }
        ~Scope() { --cache.depth; }
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;
    };
    template<class Lookup>
    void* get(const void* font, int codepoint, Lookup lookup, bool* hit = nullptr) {
        if (hit) *hit = false;
        if (!depth || !font || codepoint <= 0) return lookup();
        const size_t slot = ((reinterpret_cast<uintptr_t>(font) >> 4) ^
                            (static_cast<uint32_t>(codepoint) * 2654435761u)) & 255;
        const auto& entry = entries[slot];
        if (entry.generation == generation && entry.font == font && entry.codepoint == codepoint) {
            if (hit) *hit = true;
            return entry.glyph;
        }
        const auto before = generation;
        void* glyph = lookup();
        // Nulls may represent transient failures; never turn them into hits.
        if (glyph && generation == before) entries[slot] = {font, glyph, codepoint, generation};
        return glyph;
    }
};
}

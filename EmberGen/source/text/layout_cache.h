#pragma once
#include "wrapped_display.h"
#include <list>
#include <stdexcept>

namespace EmberGenChinese {
// Per-render-thread cache. Returned host slices still point into the dictionary,
// so eviction never invalidates rendered text. Bounded plan storage per thread.
class LayoutCache {
    struct Key {
        const void* font; uint32_t sizeBits; int width; const std::string* text;
        bool operator==(const Key& b) const noexcept {
            return font == b.font && sizeBits == b.sizeBits && width == b.width && text == b.text;
        }
    };
    struct Hash {
        size_t operator()(const Key& key) const noexcept {
            size_t value = std::hash<const void*>{}(key.font);
            auto mix = [&](size_t next) { value ^= next + size_t{0x9e3779b9} + (value << 6) + (value >> 2); };
            mix(key.sizeBits); mix(static_cast<unsigned>(key.width));
            mix(std::hash<const void*>{}(key.text)); return value;
        }
    };
    struct Entry { Key key; LinePlan plan; size_t bytes; };
    std::list<Entry> entries;
    std::unordered_map<Key, std::list<Entry>::iterator, Hash> index;
    size_t bytes = 0;
public:
    static constexpr size_t maxEntries = 256;
    static constexpr size_t maxBytes = 1024 * 1024;
    LayoutCache() = default;
    LayoutCache(const LayoutCache&) = delete;
    LayoutCache& operator=(const LayoutCache&) = delete;
    template<class Builder>
    const LinePlan& get(const void* font, uint32_t sizeBits, int width, const std::string& text, Builder builder) {
        const Key key{font, sizeBits, width, &text};
        if (!entries.empty() && entries.front().key == key) return entries.front().plan;
        const auto found = index.find(key);
        if (found != index.end()) {
            entries.splice(entries.begin(), entries, found->second);
            return entries.front().plan;
        }
        auto plan = builder();
        const size_t cost = plan.text.capacity() + plan.offsets.capacity() * sizeof(size_t) + sizeof(Entry) + sizeof(Key) + 5 * sizeof(void*);
        if (cost > maxBytes) throw std::length_error("layout cache item too large");
        while (!entries.empty() && (entries.size() >= maxEntries || bytes + cost > maxBytes)) {
            bytes -= entries.back().bytes; index.erase(entries.back().key); entries.pop_back();
        }
        entries.push_front({key, std::move(plan), cost});
        try { index.emplace(key, entries.begin()); }
        catch (...) { entries.pop_front(); throw; }
        bytes += cost;
        return entries.front().plan;
    }
    void invalidateFont(const void* font) {
        for (auto it = entries.begin(); it != entries.end();) {
            if (it->key.font != font) { ++it; continue; }
            bytes -= it->bytes; index.erase(it->key); it = entries.erase(it);
        }
    }
    void clear() { index.clear(); entries.clear(); bytes = 0; }
    size_t size() const { return entries.size(); }
    size_t storageBytes() const { return bytes; }
};
}

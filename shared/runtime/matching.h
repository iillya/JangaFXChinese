#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "unicode_casefold.h"

// Port of HoudiniChinese/source/translation/matching.h, without a Qt dependency.
// Translation pointers belong to the immutable, process-lifetime dictionary.
namespace JangaFXMatching {
struct Options { bool enabled = true; int threshold = 90, margin = 5; };
inline bool whitespace(uint32_t c) noexcept {
    return (c >= 9 && c <= 13) || c == 32 || c == 0x85 || c == 0xa0 ||
        c == 0x1680 || (c >= 0x2000 && c <= 0x200a) || c == 0x2028 ||
        c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
}
inline bool decode(std::string_view text, size_t& offset, uint32_t& cp) noexcept {
    const auto first = static_cast<unsigned char>(text[offset++]);
    if (first < 128) { cp = first; return true; }
    const unsigned count = first >= 0xc2 && first <= 0xdf ? 1 :
        first >= 0xe0 && first <= 0xef ? 2 : first >= 0xf0 && first <= 0xf4 ? 3 : 0;
    if (!count || count > text.size() - offset) return false;
    cp = first & ((1u << (6 - count)) - 1);
    for (unsigned i = 0; i < count; ++i) {
        const auto next = static_cast<unsigned char>(text[offset++]);
        if ((next & 0xc0) != 0x80) return false;
        cp = (cp << 6) | (next & 63);
    }
    return cp >= (count == 1 ? 0x80u : count == 2 ? 0x800u : 0x10000u) &&
        cp <= 0x10ffff && !(cp >= 0xd800 && cp <= 0xdfff);
}
inline void append(std::string& text, uint32_t cp) {
    if (cp < 128) text += static_cast<char>(cp);
    else if (cp < 0x800) { text += static_cast<char>(0xc0 | (cp >> 6)); text += static_cast<char>(0x80 | (cp & 63)); }
    else if (cp < 0x10000) {
        text += static_cast<char>(0xe0 | (cp >> 12)); text += static_cast<char>(0x80 | ((cp >> 6) & 63));
        text += static_cast<char>(0x80 | (cp & 63));
    } else {
        text += static_cast<char>(0xf0 | (cp >> 18)); text += static_cast<char>(0x80 | ((cp >> 12) & 63));
        text += static_cast<char>(0x80 | ((cp >> 6) & 63)); text += static_cast<char>(0x80 | (cp & 63));
    }
}
inline std::string normalize(std::string_view text) {
    std::string result; result.reserve(text.size());
    bool space = false;
    for (size_t offset = 0; offset < text.size();) {
        uint32_t cp = 0;
        if (!decode(text, offset, cp)) return {};
        if (whitespace(cp)) { space = !result.empty(); continue; }
        if (space) { result += ' '; space = false; }
        if ((cp >= 0xff10 && cp <= 0xff19) || (cp >= 0xff21 && cp <= 0xff3a) ||
            (cp >= 0xff41 && cp <= 0xff5a)) cp -= 0xfee0;
        if (cp < 128) { result += static_cast<char>(cp >= 'A' && cp <= 'Z' ? cp + 32 : cp); continue; }
        const auto it = std::lower_bound(std::begin(casefold), std::end(casefold), cp,
            [](const Fold& f, uint32_t value) { return f.source < value; });
        if (it == std::end(casefold) || it->source != cp) append(result, cp);
        else for (auto value : it->target) if (value) append(result, value);
    }
    return result;
}
inline std::string nameKey(std::string_view text) {
    if (text.size() > 64) return {};
    std::string result;
    for (char c : text) {
        if (c >= 'a' && c <= 'z') result += c;
        else if (c != ' ' && c != '_' && c != '-') return {};
    }
    return result.size() >= 3 ? result : std::string();
}
inline bool eligible(std::string_view text) noexcept {
    if (text.size() <= 5 || text.size() > 192) return false;
    unsigned letters = 0;
    for (char c : text) {
        if (c >= 'a' && c <= 'z') ++letters;
        else if (!(c >= '0' && c <= '9') && c != ' ' && c != '_' && c != '-') return false;
    }
    return letters > 5;
}
inline std::string signature(std::string_view text) {
    constexpr std::string_view critical[] = {"enable","enabled","disable","disabled","on","off","not",
        "no","with","without","true","false","input","output","minimum","maximum","min","max",
        "left","right","up","down","before","after","include","exclude","add","remove"};
    std::string result;
    for (size_t i = 0; i < text.size();) {
        const auto begin = i;
        while (i < text.size() && text[i] != ' ' && text[i] != '_' && text[i] != '-') ++i;
        const auto word = text.substr(begin, i - begin);
        if (std::find(std::begin(critical), std::end(critical), word) != std::end(critical)) {
            result.append(word); result += '|';
        }
        if (i < text.size()) ++i;
    }
    bool number = false;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c >= '0' && c <= '9') {
            if (!number) { result += '#'; if (i && text[i - 1] == '-') result += '-'; }
            result += c; number = true;
        } else number = false;
    }
    return result;
}
inline std::vector<uint32_t> grams(std::string_view text) {
    std::vector<uint32_t> result;
    for (size_t i = 2; i < text.size(); ++i)
        result.push_back((static_cast<uint32_t>(static_cast<unsigned char>(text[i - 2])) << 16) |
            (static_cast<uint32_t>(static_cast<unsigned char>(text[i - 1])) << 8) | static_cast<unsigned char>(text[i]));
    std::sort(result.begin(), result.end()); result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}
struct Result { bool decided = false; const std::string* translation = nullptr; };
class Catalog {
    struct Entry { std::string text, guard; const std::string* translation; };
    using Map = std::unordered_map<std::string, const std::string*>;
    Map normalized, names;
    std::unordered_map<uint32_t, std::vector<size_t>> postings;
    std::vector<Entry> entries;
    static void insert(Map& map, const std::string& key, const std::string* translation) {
        if (key.empty()) return;
        const auto value = map.emplace(key, translation);
        if (!value.second && value.first->second && *value.first->second != *translation)
            value.first->second = nullptr; // A collision remains ambiguous permanently.
    }
    static bool equal(const std::string* a, const std::string* b) noexcept {
        return a == b || (a && b && *a == *b);
    }
public:
    Options options;
    void clear() { normalized.clear(); names.clear(); postings.clear(); entries.clear(); }
    void add(std::string_view source, const std::string& translation) {
        if (source.empty() || translation.empty()) return;
        const auto key = normalize(source);
        insert(normalized, key, &translation); insert(names, nameKey(key), &translation);
    }
    void finalize() {
        postings.clear(); entries.clear();
        // Equivalent spellings remain available when fuzzy matching is off.
        // Only its candidate index is unnecessary in that mode.
        if (!options.enabled) return;
        std::vector<std::string> keys;
        for (const auto& item : normalized) if (eligible(item.first)) keys.push_back(item.first);
        std::sort(keys.begin(), keys.end());
        for (const auto& key : keys) {
            const auto id = entries.size();
            entries.push_back({key, signature(key), normalized.at(key)});
            for (auto gram : grams(key)) postings[gram].push_back(id);
        }
    }
    Result equivalentNormalized(const std::string& key) const {
        const auto exact = normalized.find(key);
        if (exact != normalized.end()) return {true, exact->second};
        const auto name = names.find(nameKey(key));
        return name == names.end() ? Result{} : Result{true, name->second};
    }
    Result equivalent(std::string_view source) const { return equivalentNormalized(normalize(source)); }
    size_t conflicts() const noexcept {
        size_t count = 0;
        for (const auto& item : normalized) if (!item.second) ++count;
        for (const auto& item : names) if (!item.second) ++count;
        return count;
    }
    const std::string* fuzzyNormalized(const std::string& key) const {
        if (!options.enabled) return nullptr;
        if (!eligible(key) || key.size() > 192) return nullptr;
        const int threshold = std::clamp(options.threshold, 90, 99), margin = std::clamp(options.margin, 1, 10);
        const int floor = threshold - margin, n = static_cast<int>(key.size());
        const auto guard = signature(key);
        const auto queryGrams = grams(key);
        std::vector<size_t> ids, candidates;
        size_t visited = 0;
        for (auto gram : queryGrams) {
            const auto it = postings.find(gram);
            if (it == postings.end()) continue;
            if ((visited += it->second.size()) > 200000) return nullptr;
            for (auto id : it->second) {
                const int m = static_cast<int>(entries[id].text.size());
                if (std::abs(n - m) <= (100 - floor) * std::max(n, m) / 100) ids.push_back(id);
            }
        }
        std::sort(ids.begin(), ids.end());
        for (size_t i = 0; i < ids.size();) {
            auto end = i + 1; while (end < ids.size() && ids[end] == ids[i]) ++end;
            const int maximum = std::max(n, static_cast<int>(entries[ids[i]].text.size()));
            const int required = std::max(1, static_cast<int>(queryGrams.size()) - 3 * ((100 - floor) * maximum / 100));
            if (end - i >= static_cast<size_t>(required)) candidates.push_back(ids[i]);
            i = end;
        }
        if (candidates.size() > 8192) return nullptr;
        double best = -1, second = -1; const std::string* winner = nullptr; int cells = 0;
        for (auto id : candidates) {
            const auto& entry = entries[id];
            if (entry.text.size() > 192) return nullptr;
            const int m = static_cast<int>(entry.text.size());
            const int maximum = std::max(n, m), limit = (100 - floor) * maximum / 100;
            if (std::abs(n - m) > limit || entry.guard != guard) continue;
            std::array<int, 193> previous{}, current{};
            for (int j = 0; j <= m; ++j) previous[j] = j;
            bool rejected = false;
            for (int i = 1; i <= n; ++i) {
                current.fill(limit + 1); current[0] = i; int minimum = limit + 1;
                for (int j = std::max(1, i - limit); j <= std::min(m, i + limit); ++j) {
                    if (++cells > 1000000) return nullptr;
                    current[j] = std::min({previous[j] + 1, current[j - 1] + 1,
                        previous[j - 1] + (key[i - 1] == entry.text[j - 1] ? 0 : 1)});
                    minimum = std::min(minimum, current[j]);
                }
                previous.swap(current); if (minimum > limit) { rejected = true; break; }
            }
            if (rejected) continue;
            const int edits = previous.at(static_cast<size_t>(m));
            if (edits > limit) continue;
            const double score = 100.0 * (maximum - edits) / maximum;
            if (score > best) {
                if (!equal(entry.translation, winner)) second = best;
                best = score; winner = entry.translation;
            } else if (!equal(entry.translation, winner)) second = std::max(second, score);
        }
        return best > threshold && (second < 0 || best - second >= margin) ? winner : nullptr;
    }
    const std::string* fuzzy(std::string_view source) const {
        return options.enabled ? fuzzyNormalized(normalize(source)) : nullptr;
    }
};
}

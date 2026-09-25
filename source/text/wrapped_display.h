#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>
#include <string_view>
#include <cmath>

namespace EmberGenChinese {
struct DisplayString { const char* data; intptr_t size; };
// Version-locked JUI wrap function: hidden slice result, font, text, width,
// allocator and Odin context. Returned slices reference the input text.
using WrapText = void* (*)(void*, void*, const DisplayString*, int, void*, void*);
struct DisplayLines { DisplayString* data; intptr_t count; };
struct LinePlan { std::string text; std::vector<size_t> offsets; };
// Preserve a byte-boundary map so host-owned line slices can be redirected to
// the immutable dictionary after temporary line-break insertion.
template<class Measure>
LinePlan planLines(const std::string& source, int width, Measure measure) {
    LinePlan plan;
    plan.text.reserve(source.size());
    plan.offsets.reserve(source.size() + 1);
    plan.offsets.push_back(0);
    size_t start = 0;
    auto append = [&](size_t end) {
        while (start < end) { plan.text += source[start++]; plan.offsets.push_back(start); }
    };
    while (start < source.size()) {
        size_t end = source.find('\n', start);
        if (end == std::string::npos) end = source.size();
        auto fits = [&](std::string_view value) {
            const auto measured = measure(value);
            return std::isfinite(measured) && measured >= 0 && std::floor(measured) <= width;
        };
        // Most node labels and short hints fit. One host measurement instead of
        // binary-searching prefixes (each prefix converts the text to glyphs).
        if (start < end && fits(std::string_view(source).substr(start, end - start))) append(end);
        std::vector<size_t> boundaries;
        if (start < end) {
            boundaries.reserve(end - start + 1);
            boundaries.push_back(start);
            for (size_t i = start + 1; i <= end; ++i)
                if (i == end || (static_cast<unsigned char>(source[i]) & 0xc0) != 0x80) boundaries.push_back(i);
        }
        size_t first = 0;
        while (start < end) {
            size_t low = first + 1, high = boundaries.size() - 1, fit = first + 1;
            while (low <= high) {
                const size_t mid = low + (high - low) / 2;
                // JUI compares cvttss2si(measured_width) with the integer box width.
                // Match that rule: an extra margin or float comparison can wrap a
                // short tooltip whose box was sized to that same integer width.
                if (fits(std::string_view(source).substr(start, boundaries[mid] - start))) {
                    fit = mid; low = mid + 1;
                } else high = mid - 1;
            }
            auto rune = [&](size_t index) {
                return std::string_view(source).substr(boundaries[index], boundaries[index + 1] - boundaries[index]);
            };
            // Keep closing punctuation off the next line and opening punctuation off the previous one.
            const std::string_view closing = "，。；：！？、）》】〕〉”’％%,.;:!?)]}";
            const std::string_view opening = "（《【〔〈“‘([{ ";
            while (fit > first + 1 && fit + 1 < boundaries.size() &&
                   (closing.find(rune(fit)) != std::string_view::npos ||
                    opening.find(rune(fit - 1)) != std::string_view::npos)) --fit;
            // Prefer a word boundary for Latin identifiers and numbers.
            auto asciiWord = [](unsigned char c) { return (c >= 'A' && c <= 'Z') ||
                (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; };
            if (boundaries[fit] < end && asciiWord(static_cast<unsigned char>(source[boundaries[fit]])) &&
                asciiWord(static_cast<unsigned char>(source[boundaries[fit] - 1]))) {
                size_t word = fit;
                while (word > first && asciiWord(static_cast<unsigned char>(source[boundaries[word] - 1]))) --word;
                if (word > first) fit = word;
            }
            append(boundaries[fit]);
            first = fit;
            if (start < end) { plan.text += '\n'; plan.offsets.push_back(start); }
        }
        if (start < source.size()) append(start + 1); // Existing newline.
    }
    return plan;
}
inline bool restoreLineSlices(DisplayLines* lines, const LinePlan& plan, const std::string& source) noexcept {
    if (!lines || lines->count < 0 || lines->count > 32768 || (lines->count && !lines->data)) return false;
    const auto base = reinterpret_cast<uintptr_t>(plan.text.data());
    // Validate every slice before mutating any. No unrelated-pointer subtraction
    // or throwing vector::at calls are allowed across the host ABI.
    for (intptr_t i = 0; i < lines->count; ++i) {
        const auto& line = lines->data[i];
        if (line.size == 0) continue;
        const auto address = reinterpret_cast<uintptr_t>(line.data);
        if (line.size < 0 || address < base || address - base > plan.text.size()) return false;
        const size_t begin = static_cast<size_t>(address - base);
        if (static_cast<size_t>(line.size) > plan.text.size() - begin) return false;
        const size_t end = begin + static_cast<size_t>(line.size);
        if (end >= plan.offsets.size() || plan.offsets[begin] > plan.offsets[end] ||
            plan.offsets[end] > source.size()) return false;
    }
    for (intptr_t i = 0; i < lines->count; ++i) {
        auto& line = lines->data[i];
        if (line.size == 0) { line.data = source.data(); continue; }
        const size_t begin = static_cast<size_t>(reinterpret_cast<uintptr_t>(line.data) - base);
        const size_t end = begin + static_cast<size_t>(line.size);
        line.data = source.data() + plan.offsets[begin];
        line.size = static_cast<intptr_t>(plan.offsets[end] - plan.offsets[begin]);
    }
    return true;
}
using TranslationIndex = std::unordered_map<std::string_view, const std::string*>;
inline const std::string* findWrappedTranslation(const DisplayString* source,
    const TranslationIndex& dictionary) {
    if (!source || !source->data || source->size <= 0 || source->size > 16384) return nullptr;
    const auto found = dictionary.find(std::string_view(source->data, static_cast<size_t>(source->size)));
    return found == dictionary.end() || !found->second || found->second->empty() ? nullptr : found->second;
}
}

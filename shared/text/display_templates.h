#pragma once
// Bounded full-string matching of reviewed printf/Odin format strings.
// Never formats user text as code and never changes the host string.
#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <vector>
#include <limits>

namespace EmberGenChinese {
struct Pattern {
    std::vector<std::string> literals;
    std::vector<std::string> tokens;
};

inline Pattern splitPattern(std::string_view text) {
    Pattern result;
    std::string literal;
    for (size_t i = 0; i < text.size();) {
        if (text[i] != '%') { literal += text[i++]; continue; }
        if (i > 0 && text[i - 1] >= '0' && text[i - 1] <= '9') {
            literal += text[i++]; continue; // Natural-language "100% is ...".
        }
        if (i + 1 < text.size() && text[i + 1] == '%') {
            literal += '%'; i += 2; continue;
        }
        size_t end = i + 1;
        while (end < text.size() && std::string_view("-+ #0.123456789").find(text[end]) != std::string_view::npos) ++end;
        const bool nextIsLetter = end + 1 < text.size() &&
            ((text[end + 1] >= 'A' && text[end + 1] <= 'Z') || (text[end + 1] >= 'a' && text[end + 1] <= 'z'));
        if (end < text.size() && !nextIsLetter && std::string_view("diuxXofFeEgGsqv").find(text[end]) != std::string_view::npos) {
            result.literals.push_back(literal);
            literal.clear();
            result.tokens.emplace_back(text.substr(i, end - i + 1));
            i = end + 1;
        } else {
            literal += text[i++];
        }
    }
    result.literals.push_back(literal);
    return result;
}

inline bool validCapture(std::string_view value, char kind) {
    if (value.size() > 4096) return false;
    if (kind == 's' || kind == 'q' || kind == 'v') return true;
    if (value.empty()) return false;
    while (!value.empty() && value.front() == ' ') value.remove_prefix(1);
    while (!value.empty() && value.back() == ' ') value.remove_suffix(1);
    if (value.empty()) return false;
    if (value.front() == '+' || value.front() == '-') value.remove_prefix(1);
    if (value.empty()) return false;
    const bool hex = kind == 'x' || kind == 'X';
    if (hex && value.size() > 2 && value[0] == '0' && (value[1] == 'x' || value[1] == 'X')) value.remove_prefix(2);
    const bool floating = std::string_view("fFeEgG").find(kind) != std::string_view::npos;
    size_t i = 0;
    auto digits = [&] {
        const size_t begin = i;
        while (i < value.size()) {
            const char c = value[i];
            if ((c >= '0' && c <= (kind == 'o' ? '7' : '9')) ||
                (hex && ((c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))) ++i;
            else break;
        }
        return i - begin;
    };
    size_t count = digits();
    if (floating && i < value.size() && value[i] == '.') { ++i; count += digits(); }
    if (!count) return false;
    if (floating && i < value.size() && (value[i] == 'e' || value[i] == 'E')) {
        ++i;
        if (i < value.size() && (value[i] == '+' || value[i] == '-')) ++i;
        if (!digits()) return false;
    }
    return i == value.size();
}

class DisplayTemplates {
    struct Entry { Pattern source, target; size_t fixedSize; };
    std::vector<Entry> entries;
    std::array<std::vector<size_t>, 256> byFirstByte;
    std::vector<size_t> withoutPrefix;
    std::array<size_t, 256> minimumSize{};
    size_t minimumUnprefixed = 0;

    static bool match(const Entry& entry, std::string_view text, size_t part, size_t pos,
                      std::array<std::string_view, 8>& captures, unsigned& budget) {
        if (!budget) return false;
        --budget;
        const auto& literal = entry.source.literals[part];
        if (text.substr(pos, literal.size()) != literal) return false;
        pos += literal.size();
        if (part == entry.source.tokens.size()) return pos == text.size();
        const auto& next = entry.source.literals[part + 1];
        // Adjacent placeholders are rejected when the table is built.
        if (next.empty()) {
            auto value = text.substr(pos);
            if (!validCapture(value, entry.source.tokens[part].back())) return false;
            captures[part] = value;
            return true;
        }
        size_t end = text.find(next, pos);
        while (end != std::string_view::npos && budget) {
            --budget;
            auto value = text.substr(pos, end - pos);
            if (validCapture(value, entry.source.tokens[part].back())) {
                captures[part] = value;
                if (match(entry, text, part + 1, end, captures, budget)) return true;
            }
            end = text.find(next, end + 1);
        }
        return false;
    }

    bool tryEntries(const std::vector<size_t>& candidates, std::string_view text, std::string& output) const {
        for (size_t index : candidates) {
            const auto& entry = entries[index];
            if (text.size() < entry.fixedSize) continue;
            const auto& suffix = entry.source.literals.back();
            if (!suffix.empty() && (text.size() < suffix.size() || text.substr(text.size() - suffix.size()) != suffix)) continue;
            std::array<std::string_view, 8> captures{};
            unsigned budget = 64;
            if (!match(entry, text, 0, 0, captures, budget)) continue;
            output = entry.target.literals[0];
            for (size_t i = 0; i < entry.target.tokens.size(); ++i) {
                output.append(captures[i]);
                output += entry.target.literals[i + 1];
            }
            return true;
        }
        return false;
    }
public:
    bool empty() const noexcept { return entries.empty(); }
    bool add(std::string_view source, std::string_view target) {
        auto a = splitPattern(source), b = splitPattern(target);
        if (a.tokens.empty() || a.tokens.size() > 8 || a.tokens != b.tokens) return false;
        size_t fixed = 0;
        for (const auto& literal : a.literals) fixed += literal.size();
        // Short numeric captions such as "Yaw: %.3f" are unambiguous, while
        // arbitrary string captures still need the longer literal guard.
        const bool numericCaption = !a.literals.front().empty() &&
            std::all_of(a.tokens.begin(), a.tokens.end(), [](const std::string& token) {
                return std::string_view("diuxXofFeEgG").find(token.back()) != std::string_view::npos;
            });
        if (fixed < (numericCaption ? 4u : 6u)) return false;
        for (size_t i = 1; i < a.tokens.size(); ++i) if (a.literals[i].empty()) return false;
        entries.push_back({std::move(a), std::move(b), fixed});
        return true;
    }
    void finish() {
        std::stable_sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.fixedSize > b.fixedSize; });
        for (auto& bucket : byFirstByte) bucket.clear();
        withoutPrefix.clear();
        minimumSize.fill((std::numeric_limits<size_t>::max)());
        minimumUnprefixed = (std::numeric_limits<size_t>::max)();
        for (size_t i = 0; i < entries.size(); ++i) {
            const auto& prefix = entries[i].source.literals[0];
            if (prefix.empty()) {
                withoutPrefix.push_back(i);
                minimumUnprefixed = (std::min)(minimumUnprefixed, entries[i].fixedSize);
            } else {
                const auto first = static_cast<unsigned char>(prefix[0]);
                byFirstByte[first].push_back(i);
                minimumSize[first] = (std::min)(minimumSize[first], entries[i].fixedSize);
            }
        }
    }
    bool translate(std::string_view text, std::string& output) const {
        if (text.empty() || text.size() > 16384) return false;
        const auto first = static_cast<unsigned char>(text[0]);
        return (text.size() >= minimumSize[first] && tryEntries(byFirstByte[first], text, output)) ||
               (text.size() >= minimumUnprefixed && tryEntries(withoutPrefix, text, output));
    }
};
}

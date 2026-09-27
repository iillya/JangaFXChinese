#pragma once
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include "../text/dictionary_parser.h"

namespace JangaFXDictionary {
struct LoadResult {
    EmberGenChineseJson::DictionaryDocument document;
    unsigned loaded = 0, rejected = 0;
    bool directoryAvailable = false;
};
inline bool dictionaryFilename(const std::wstring& name) noexcept {
    constexpr wchar_t suffix[] = L"_zh.json";
    if (name.size() < 8) return false;
    for (size_t i = 0; i < 8; ++i) {
        const auto c = name[name.size() - 8 + i];
        const auto lower = c >= L'A' && c <= L'Z' ? c + (L'a' - L'A') : c;
        if (lower != suffix[i]) return false;
    }
    return true; // Same ASCII case-insensitive suffix discovery as Windows glob.
}
// Read once at startup. Never poll dictionaries from the rendering path.
// Invalid/unreadable files are isolated, and blank translations retain English.
inline LoadResult load(const std::filesystem::path& directory, const std::string& product = {}) {
    LoadResult result;
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (std::filesystem::directory_iterator it(directory, error), end;
         !error && it != end; it.increment(error)) {
        const auto name = it->path().filename().wstring();
        if (!dictionaryFilename(name)) continue;
        std::error_code statusError;
        if (it->is_regular_file(statusError)) files.push_back(it->path());
        else if (statusError) ++result.rejected;
    }
    if (error) return result;
    result.directoryAvailable = true;
    std::sort(files.begin(), files.end());
    for (const auto& file : files) {
        std::ifstream stream(file, std::ios::binary | std::ios::ate);
        const auto size = stream.tellg();
        constexpr std::streamoff maxFileBytes = 64 * 1024 * 1024;
        if (!stream || size <= 0 || size > maxFileBytes) { ++result.rejected; continue; }
        std::string content(static_cast<size_t>(size), '\0');
        stream.seekg(0);
        if (!stream.read(content.data(), size)) { ++result.rejected; continue; }
        EmberGenChineseJson::DictionaryDocument next;
        if (!EmberGenChineseJson::Parser(std::move(content)).parseDictionaryDocument(next, product)) {
            ++result.rejected;
            continue;
        }
        EmberGenChineseJson::mergeDictionaryDocument(result.document, next);
        ++result.loaded;
    }
    return result;
}
} // namespace JangaFXDictionary

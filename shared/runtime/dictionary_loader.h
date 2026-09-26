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
// Read once at startup. Never poll dictionaries from the rendering path.
// Invalid/unreadable files are isolated, and blank translations retain English.
inline LoadResult load(const std::filesystem::path& directory) {
    LoadResult result;
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (std::filesystem::directory_iterator it(directory, error), end;
         !error && it != end; it.increment(error)) {
        const auto name = it->path().filename().wstring();
        if (name.size() < 8 || name.compare(name.size() - 8, 8, L"_zh.json") != 0) continue;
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
        if (!EmberGenChineseJson::Parser(std::move(content)).parseDictionaryDocument(next)) {
            ++result.rejected;
            continue;
        }
        EmberGenChineseJson::mergeDictionaryDocument(result.document, next);
        ++result.loaded;
    }
    return result;
}
} // namespace JangaFXDictionary

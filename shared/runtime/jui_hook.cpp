// Pure display translation for the separately fingerprinted GeoGen/IlluGen/LiquiGen JUI renderer.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#ifdef JANGAFX_DIAGNOSTIC_CAPTURE
#include <mutex>
#include <unordered_set>
#endif
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "font_assets.h"
#include "generated_text_profiles.h"
#include "../../EmberGen/source/text/dictionary_parser.h"
#include "../../EmberGen/source/text/display_templates.h"
#include "../../EmberGen/source/text/render_cache.h"
#include "../../EmberGen/source/third_party/detours/detours.h"

#ifdef JANGAFX_DIAGNOSTIC_CAPTURE
extern "C" __declspec(dllexport) const char* JangaFXChineseDiagnosticHook() {
    return "diagnostic";
}
#endif

namespace {
HMODULE self = nullptr;
struct NativeString { const char* data; intptr_t size; };
using Convert = void (*)(void*, const NativeString*, unsigned, void*);
Convert originalConvert = nullptr;
std::unordered_map<std::string, std::string> dictionary;
std::unordered_map<std::string_view, const std::string*> exactIndex;
EmberGenChinese::DisplayTemplates templates;
std::vector<char> regularFont, boldFont;
thread_local bool converting = false;
thread_local EmberGenChinese::TranslationCache translationCache;
#ifdef JANGAFX_DIAGNOSTIC_CAPTURE
std::mutex captureMutex;
std::unordered_set<std::string> captured;
#endif

void hookConvert(void* font, const NativeString* source, unsigned flags, void* context) {
    if (converting || !source || !source->data || source->size <= 0 || source->size > 16384) {
        originalConvert(font, source, flags, context);
        return;
    }
    try {
        const std::string_view key(source->data, static_cast<size_t>(source->size));
#ifdef JANGAFX_DIAGNOSTIC_CAPTURE
        if (key.size() <= 512) {
            std::lock_guard<std::mutex> lock(captureMutex);
            if (captured.size() < 10000) captured.emplace(key);
        }
#endif
        std::string generated;
        std::string_view translated;
        const auto cached = translationCache.find(key);
        if (cached.cached) {
            if (cached.translated) translated = cached.text;
        } else {
            auto found = exactIndex.find(key);
            if (found != exactIndex.end()) {
                translated = *found->second;
                translationCache.remember(key, found->second, nullptr);
            } else if (templates.translate(key, generated)) {
                translated = generated;
                translationCache.remember(key, nullptr, &generated);
            } else {
                translationCache.remember(key, nullptr, nullptr);
            }
        }
        if (!translated.empty()) {
            converting = true;
            const NativeString display{translated.data(), static_cast<intptr_t>(translated.size())};
            try { originalConvert(font, &display, flags, context); }
            catch (...) { converting = false; throw; }
            converting = false;
            return;
        }
    } catch (...) {
        // Never propagate a C++ exception through the host's renderer.
    }
    originalConvert(font, source, flags, context);
}

std::vector<char> readFont(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    const std::streamoff size = stream.tellg();
    if (!stream || size <= 0 || size > 128 * 1024 * 1024) return {};
    std::vector<char> data(static_cast<size_t>(size));
    stream.seekg(0);
    if (!stream.read(data.data(), size)) return {};
    return data;
}

bool loadTranslations(const std::filesystem::path& folder) {
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (std::filesystem::directory_iterator it(folder / L"translations", error), end;
         !error && it != end; it.increment(error)) {
        const auto name = it->path().filename().wstring();
        if (it->is_regular_file() && name.size() >= 8 &&
            name.compare(name.size() - 8, 8, L"_zh.json") == 0) files.push_back(it->path());
    }
    if (error) return false;
    std::sort(files.begin(), files.end());
    EmberGenChineseJson::DictionaryDocument loaded;
    for (const auto& file : files) {
        std::ifstream stream(file, std::ios::binary);
        std::string content((std::istreambuf_iterator<char>(stream)), {});
        EmberGenChineseJson::DictionaryDocument next;
        if (!EmberGenChineseJson::parseDictionaryDocument(content, next)) return false;
        EmberGenChineseJson::mergeDictionaryDocument(loaded, next);
    }
    dictionary = std::move(loaded.translations);
    std::vector<std::pair<std::string, std::string>> dynamic;
    dynamic.reserve(loaded.templates.size());
    for (const auto& item : dictionary)
        if (item.first.find('%') != std::string::npos &&
            loaded.templates.find(item.first) == loaded.templates.end()) dynamic.push_back(item);
    for (const auto& item : loaded.templates) dynamic.push_back(item);
    std::sort(dynamic.begin(), dynamic.end());
    for (const auto& item : dynamic) templates.add(item.first, item.second);
    templates.finish();
    exactIndex.reserve(dictionary.size());
    for (const auto& item : dictionary) exactIndex.emplace(item.first, &item.second);
    return !exactIndex.empty() || !templates.empty();
}

uint64_t fingerprint(const unsigned char* code, const JangaFXProfile::TextProfile& profile) {
    uint64_t value = 14695981039346656037ULL;
    size_t skip = 0;
    for (size_t i = 0; i < profile.size; ++i) {
        const bool masked = skip < profile.maskCount && profile.masked[skip] == i;
        if (masked) ++skip;
        value = (value ^ (masked ? 0 : code[i])) * 1099511628211ULL;
    }
    return value;
}

const unsigned char* findConvert(unsigned char* image, size_t imageSize,
                                  const JangaFXProfile::TextProfile& profile) {
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    if (imageSize < sizeof(IMAGE_NT_HEADERS64) || dos->e_magic != IMAGE_DOS_SIGNATURE ||
        dos->e_lfanew < 0 || static_cast<size_t>(dos->e_lfanew) > imageSize - sizeof(IMAGE_NT_HEADERS64)) return nullptr;
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt->FileHeader.SizeOfOptionalHeader != sizeof(IMAGE_OPTIONAL_HEADER64) ||
        nt->OptionalHeader.SizeOfImage != imageSize) return nullptr;
    const auto sections = IMAGE_FIRST_SECTION(nt);
    if (!JangaFXFontAssets::inImage(image, imageSize, reinterpret_cast<const unsigned char*>(sections),
         static_cast<size_t>(nt->FileHeader.NumberOfSections) * sizeof(IMAGE_SECTION_HEADER))) return nullptr;
    const unsigned char* match = nullptr;
    for (unsigned s = 0; s < nt->FileHeader.NumberOfSections; ++s) {
        const auto& section = sections[s];
        if (!(section.Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        const size_t start = section.VirtualAddress, size = section.Misc.VirtualSize;
        if (start > imageSize || size > imageSize - start) return nullptr;
        for (size_t offset = 0; offset + profile.size <= size; ++offset) {
            const unsigned char* candidate = image + start + offset;
            uint64_t prefix = 0;
            std::memcpy(&prefix, candidate, sizeof(prefix));
            if (prefix != profile.prefix || fingerprint(candidate, profile) != profile.fingerprint) continue;
            if (match) return nullptr; // Ambiguous code must never be detoured.
            match = candidate;
        }
    }
    return match;
}

const JangaFXProfile::TextProfile* currentProduct() {
    wchar_t path[32768]{};
    const DWORD length = GetModuleFileNameW(nullptr, path, 32768);
    if (!length || length >= 32768) return nullptr;
    const auto basename = std::filesystem::path(path).filename().wstring();
    for (const auto& profile : JangaFXProfile::profiles)
        if (_wcsicmp(basename.c_str(), (std::wstring(profile.product) + L".exe").c_str()) == 0)
            return &profile;
    return nullptr;
}

void signalResult(bool ready) {
    wchar_t name[96]{};
    swprintf_s(name, L"Local\\JangaFXChineseHook%s_%lu", ready ? L"Ready" : L"Failed",
               GetCurrentProcessId());
    HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, name);
    if (event) { SetEvent(event); CloseHandle(event); }
}

DWORD WINAPI worker(void*) {
    bool ready = false;
    try {
        const auto profile = currentProduct();
        wchar_t dllPath[32768]{}, windows[32768]{};
        const DWORD dllLength = GetModuleFileNameW(self, dllPath, 32768);
        const UINT windowsLength = GetWindowsDirectoryW(windows, 32768);
        if (profile && dllLength && dllLength < 32768 && windowsLength && windowsLength < 32768) {
            const auto folder = std::filesystem::path(dllPath).parent_path();
            const auto fontFolder = std::filesystem::path(windows) / L"Fonts";
            regularFont = readFont(fontFolder / L"msyh.ttc");
            boldFont = readFont(fontFolder / L"msyhbd.ttc");
            if (loadTranslations(folder) && !regularFont.empty() && !boldFont.empty()) {
                HMODULE module = GetModuleHandleW(nullptr);
                MODULEINFO moduleInfo{};
                const bool imageAvailable = module &&
                    K32GetModuleInformation(GetCurrentProcess(), module, &moduleInfo, sizeof(moduleInfo));
                auto* image = reinterpret_cast<unsigned char*>(module);
                const size_t imageSize = imageAvailable ? moduleInfo.SizeOfImage : 0;
                const auto address = imageAvailable ? findConvert(image, imageSize, *profile) : nullptr;
                std::vector<JangaFXFontAssets::Record> fonts;
                if (address && JangaFXFontAssets::locate(image, imageSize, fonts) &&
                    JangaFXFontAssets::replace(fonts, regularFont, boldFont)) {
                    originalConvert = reinterpret_cast<Convert>(const_cast<unsigned char*>(address));
                    LONG status = DetourTransactionBegin();
                    if (status == NO_ERROR) status = DetourUpdateThread(GetCurrentThread());
                    if (status == NO_ERROR)
                        status = DetourAttach(reinterpret_cast<PVOID*>(&originalConvert), hookConvert);
                    if (status == NO_ERROR) ready = DetourTransactionCommit() == NO_ERROR;
                    else DetourTransactionAbort();
                }
            }
        }
    } catch (...) { ready = false; }
    if (ready) {
        HMODULE pinned = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                           reinterpret_cast<LPCWSTR>(self), &pinned);
    }
    signalResult(ready);
#ifdef JANGAFX_DIAGNOSTIC_CAPTURE
    if (ready) {
        Sleep(7000);
        wchar_t path[32768]{};
        if (GetModuleFileNameW(self, path, 32768)) {
            std::ofstream output(std::filesystem::path(path).parent_path() / L"captured-ui-text.txt");
            std::lock_guard<std::mutex> lock(captureMutex);
            for (const auto& source : captured) output << source << '\n';
        }
    }
#endif
    return ready ? 0 : 1;
}
} // namespace

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        self = module;
        DisableThreadLibraryCalls(module);
        HANDLE thread = CreateThread(nullptr, 0, worker, nullptr, 0, nullptr);
        if (thread) CloseHandle(thread);
    }
    return TRUE;
}

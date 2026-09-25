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
#include "text_resolver.h"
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
    std::string generated;
    std::string_view translated;
    try {
        const std::string_view key(source->data, static_cast<size_t>(source->size));
#ifdef JANGAFX_DIAGNOSTIC_CAPTURE
        if (key.size() <= 512) {
            std::lock_guard<std::mutex> lock(captureMutex);
            if (captured.size() < 10000) captured.emplace(key);
        }
#endif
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
    } catch (...) {
        // Translation lookup is optional; preserve native rendering on failure.
        translated = {};
    }
    if (!translated.empty()) {
        converting = true;
        const NativeString display{translated.data(), static_cast<intptr_t>(translated.size())};
        try { originalConvert(font, &display, flags, context); }
        catch (...) { converting = false; throw; }
        converting = false;
        return;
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

void writeCompatibilityReport(const wchar_t* product, bool ready,
                              const JangaFXCompatibility::ScanResult& resolution,
                              unsigned fontRecords, bool fontsPatched,
                              bool translationsLoaded, LONG detourStatus,
                              bool modulePinned) noexcept {
    try {
        wchar_t localAppData[32768]{};
        const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, 32768);
        if (!length || length >= 32768) return;
        const auto folder = std::filesystem::path(localAppData) / L"JangaFXChinese" /
                            product / L"logs";
        std::error_code error;
        std::filesystem::create_directories(folder, error);
        if (error) return;
        std::ofstream out(folder / (L"compatibility-" +
                          std::to_wstring(GetCurrentProcessId()) + L".txt"));
        out << "ready=" << ready << " valid_image=" << resolution.validImage
            << " text_matches=" << resolution.matches
            << " font_records=" << fontRecords
            << " fonts_patched=" << fontsPatched
            << " translations_loaded=" << translationsLoaded
            << " detour_status=" << detourStatus
            << " module_pinned=" << modulePinned << '\n';
    } catch (...) {}
}

DWORD WINAPI worker(void*) {
    bool ready = false;
    const JangaFXProfile::TextProfile* profile = nullptr;
    JangaFXCompatibility::ScanResult resolution;
    unsigned fontRecords = 0;
    bool fontsPatched = false, translationsLoaded = false, modulePinned = false;
    LONG detourStatus = -1;
    try {
        profile = currentProduct();
        wchar_t dllPath[32768]{}, windows[32768]{};
        const DWORD dllLength = GetModuleFileNameW(self, dllPath, 32768);
        const UINT windowsLength = GetWindowsDirectoryW(windows, 32768);
        if (profile && dllLength && dllLength < 32768 && windowsLength && windowsLength < 32768) {
            const auto folder = std::filesystem::path(dllPath).parent_path();
            const auto fontFolder = std::filesystem::path(windows) / L"Fonts";
            regularFont = readFont(fontFolder / L"msyh.ttc");
            boldFont = readFont(fontFolder / L"msyhbd.ttc");
            translationsLoaded = loadTranslations(folder);
            if (translationsLoaded && !regularFont.empty() && !boldFont.empty()) {
                HMODULE module = GetModuleHandleW(nullptr);
                MODULEINFO moduleInfo{};
                const bool imageAvailable = module &&
                    K32GetModuleInformation(GetCurrentProcess(), module, &moduleInfo, sizeof(moduleInfo));
                auto* image = reinterpret_cast<unsigned char*>(module);
                const size_t imageSize = imageAvailable ? moduleInfo.SizeOfImage : 0;
                resolution = imageAvailable ? JangaFXCompatibility::scan(image, imageSize, *profile) :
                    JangaFXCompatibility::ScanResult{};
                const auto address = resolution.address;
                std::vector<JangaFXFontAssets::Record> fonts;
                if (address && JangaFXFontAssets::locate(image, imageSize, fonts)) {
                    fontRecords = static_cast<unsigned>(fonts.size());
                    fontsPatched = JangaFXFontAssets::replace(fonts, regularFont, boldFont);
                }
                if (fontsPatched) {
                    originalConvert = reinterpret_cast<Convert>(const_cast<unsigned char*>(address));
                    LONG status = DetourTransactionBegin();
                    if (status == NO_ERROR) status = DetourUpdateThread(GetCurrentThread());
                    if (status == NO_ERROR)
                        status = DetourAttach(reinterpret_cast<PVOID*>(&originalConvert), hookConvert);
                    if (status == NO_ERROR) {
                        status = DetourTransactionCommit();
                        ready = status == NO_ERROR;
                    }
                    else DetourTransactionAbort();
                    detourStatus = status;
                }
            }
        }
    } catch (...) { ready = false; }
    if (ready) {
        HMODULE pinned = nullptr;
        modulePinned = GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                          reinterpret_cast<LPCWSTR>(self), &pinned) != 0;
        ready = modulePinned;
    }
    writeCompatibilityReport(profile ? profile->product : L"Unknown", ready, resolution,
                             fontRecords, fontsPatched, translationsLoaded, detourStatus, modulePinned);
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
        if (!thread) return FALSE;
        CloseHandle(thread);
    }
    return TRUE;
}

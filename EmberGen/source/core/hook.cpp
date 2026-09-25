// Display-only translation. Host data stays unchanged.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include "../compatibility/hook_resolver.h"
#include "../compatibility/lazy_glyph.h"
#include <intrin.h>
#include "runtime_support.h"
#include "performance_profile.h"
#include "../text/layout_cache.h"
#include "../text/render_cache.h"
#include <algorithm>
#include <unordered_map>
#include "../text/dictionary_parser.h"
#include "../text/display_templates.h"
#include "../text/wrapped_display.h"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <set>
#include <string>
#include <vector>
#include "../third_party/detours/detours.h"
#include "../ui/native_menu.h"

namespace {
HMODULE self;
struct OdinString { const char* data; intptr_t size; };
using Convert = void (*)(void*, const OdinString*, void*);
Convert original;
EmberGenChinese::WrapText originalWrap;
using MeasureText = float (*)(void*, const EmberGenChinese::DisplayString*, void*);
MeasureText measureText;
std::atomic<unsigned long> wrapCalls{0}, wrapTranslated{0};
thread_local bool formatting = false;
using FontInit = unsigned char (*)(void*, const OdinString*, const OdinString*, intptr_t,
                                   const OdinString*, void**, void*);
FontInit originalFontInit;
using GlyphLookup = void* (*)(void*, int, void*);
GlyphLookup originalGlyph;
const void* prefillCaller = nullptr;
thread_local bool initializingReplacementFont = false;
std::vector<char> regularFont, boldFont;
bool shareReplacementFonts = true;
std::unordered_map<std::string, std::string> dictionary;
EmberGenChinese::TranslationIndex exactDictionary;
bool diagnosticsEnabled = false;
std::atomic<bool> capturing{false};
thread_local EmberGenChinese::LayoutCache layoutCache;
EmberGenChinese::DisplayTemplates displayTemplates;
std::atomic<unsigned long> translatedCalls{0}, replacedFonts{0}, missingGlyphs{0};
thread_local bool translating = false;
thread_local EmberGenChinese::TranslationCache translationCache;
thread_local EmberGenChinese::ConversionGlyphCache conversionGlyphCache;
#ifdef EMBERGEN_PROFILE_BUILD
using GlyphBuild = void* (*)(void*, int, int, void*);
GlyphBuild originalGlyphBuild;
void* hookGlyphBuild(void* font, int index, int codepoint, void* context) {
    EmberGenProfile::GlyphBuildScope profile(font);
    return originalGlyphBuild(font, index, codepoint, context);
}
#endif

__declspec(noinline) void* hookGlyph(void* font, int codepoint, void* context) {
    if (EmberGenCompatibility::deferAsciiPrefill(initializingReplacementFont, _ReturnAddress(), prefillCaller, codepoint)) {
        EmberGenProfile::asciiPrefillDeferred();
        return nullptr; // The verified prefill caller ignores this return value.
    }
    bool hit = false;
    void* result = conversionGlyphCache.get(font, codepoint, [&] {
        EmberGenProfile::Scope profile(EmberGenProfile::Glyph);
        return originalGlyph(font, codepoint, context);
    }, &hit);
    if (hit) EmberGenProfile::glyphCacheHit();
    return result;
}

unsigned char hookFontInit(void* renderer, const OdinString* path, const OdinString* name,
                          intptr_t size, const OdinString* bytes, void** output, void* context) {
    EmberGenProfile::Scope profile(EmberGenProfile::Font);
    // The validated font_init profile includes this renderer registry field.
    // Its return value also depends on GSUB loading, so it is not a creation flag.
    const auto beforeCount = *reinterpret_cast<const intptr_t*>(static_cast<const unsigned char*>(renderer) + 0xb0);
    const OdinString* selectedBytes = bytes;
    const OdinString* selectedName = name;
    OdinString replacement{};
    OdinString sharedName{};
    if (name && name->data && name->size > 0 && name->size < 512) {
        const std::string_view id(name->data, static_cast<size_t>(name->size));
        const auto family = EmberGenChinese::replacementFont(id);
        if (family != EmberGenChinese::ReplacementFont::None && !regularFont.empty() && !boldFont.empty()) {
            const auto& font = family == EmberGenChinese::ReplacementFont::Bold ? boldFont : regularFont;
            replacement = {font.data(), static_cast<intptr_t>(font.size())};
            selectedBytes = &replacement;
            if (shareReplacementFonts) {
                const auto key = EmberGenChinese::replacementFontKey(family);
                sharedName = {key.data(), static_cast<intptr_t>(key.size())};
                selectedName = &sharedName;
            }
        }
    }
    unsigned char result;
    { EmberGenChinese::ScopedFlag fontGuard(initializingReplacementFont, selectedBytes == &replacement);
      result = originalFontInit(renderer, path, selectedName, size, selectedBytes, output, context); }
    const auto afterCount = *reinterpret_cast<const intptr_t*>(static_cast<const unsigned char*>(renderer) + 0xb0);
    // The verified native cache-hit branch only returns an existing font.
    // Preserve conversion-local glyph hits across those frequent requests.
    // Registration can invoke nested glyph lookups, so invalidate after it.
    if (afterCount != beforeCount) conversionGlyphCache.invalidate();
    // New font registration invalidates only that font (including address reuse).
    // A request that simply returns an existing font preserves all cached plans.
    if (afterCount != beforeCount && output && *output) {
        layoutCache.invalidateFont(*output);
        EmberGenProfile::fontRegistered();
    }
    if (diagnosticsEnabled && capturing.load(std::memory_order_relaxed) &&
        selectedBytes == &replacement && output && *output)
        replacedFonts.fetch_add(1, std::memory_order_relaxed);
    return result;
}
std::mutex captureMutex;
std::set<std::string> texts;
std::atomic<unsigned long> calls{0};

void* hookWrap(void* output, void* font, const EmberGenChinese::DisplayString* text,
               int width, void* allocator, void* context) {
    const bool capture = diagnosticsEnabled && capturing.load(std::memory_order_relaxed);
    if (capture) wrapCalls.fetch_add(1, std::memory_order_relaxed);
    if (formatting || !EmberGenChineseMenu::enabled.load(std::memory_order_relaxed))
        return originalWrap(output, font, text, width, allocator, context);
    const auto translated = EmberGenChinese::findWrappedTranslation(text, exactDictionary);
    if (!translated) return originalWrap(output, font, text, width, allocator, context);
    const auto& match = *translated;
    EmberGenChinese::ScopedFlag translateGuard(translating), formatGuard(formatting);
    const EmberGenChinese::LinePlan* plan = nullptr;
    try {
        if (width > 0) {
            uint32_t sizeBits = 0;
            std::memcpy(&sizeBits, static_cast<unsigned char*>(font) + 0xb0, sizeof(sizeBits));
            plan = &layoutCache.get(font, sizeBits, width, match, [&] {
                EmberGenProfile::Scope profile(EmberGenProfile::Layout);
                return EmberGenChinese::planLines(match, width, [&](std::string_view value) {
                    const EmberGenChinese::DisplayString candidate{value.data(), static_cast<intptr_t>(value.size())};
                    return measureText(font, &candidate, context);
                });
            });
        }
    } catch (...) { /* Memory pressure falls back to native wrapping. */ }
    const auto& display = plan ? plan->text : match;
    const EmberGenChinese::DisplayString replacement{display.data(), static_cast<intptr_t>(display.size())};
    void* result;
    { EmberGenProfile::Scope profile(EmberGenProfile::Wrap);
      result = originalWrap(output, font, &replacement, width, allocator, context); }
    if (plan && !EmberGenChinese::restoreLineSlices(static_cast<EmberGenChinese::DisplayLines*>(output), *plan, match)) {
        const EmberGenChinese::DisplayString stable{match.data(), static_cast<intptr_t>(match.size())};
        result = originalWrap(output, font, &stable, width, allocator, context);
    }
    if (capture) wrapTranslated.fetch_add(1, std::memory_order_relaxed);
    return result;
}

std::filesystem::path modulePath(HMODULE module) {
    std::wstring path(32768, L'\0');
    DWORD length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
    if (!length || length >= path.size()) return {};
    path.resize(length);
    return path;
}

void hookConvert(void* font, const OdinString* text, void* context) {
    EmberGenChinese::ConversionGlyphCache::Scope glyphScope(conversionGlyphCache);
    const bool capture = diagnosticsEnabled && capturing.load(std::memory_order_relaxed);
    if (capture) calls.fetch_add(1, std::memory_order_relaxed);
    if (capture && text && text->data &&
        text->size > 0 && text->size <= 2048) {
        try {
            std::lock_guard<std::mutex> lock(captureMutex);
            if (capturing.load(std::memory_order_relaxed) && texts.size() < 4096)
                texts.emplace(text->data, static_cast<size_t>(text->size));
        } catch (...) {}
    }
    if (EmberGenChineseMenu::enabled.load(std::memory_order_relaxed) &&
        !translating && text && text->data && text->size > 0 && text->size <= 16384) {
        std::string generated;
        std::string_view display;
        bool translated = false;
        try {
            EmberGenProfile::Scope profile(EmberGenProfile::Lookup);
            const std::string_view source(text->data, static_cast<size_t>(text->size));
            const auto cached = translationCache.find(source);
            if (cached.cached) {
                EmberGenProfile::translationCacheHit();
                translated = cached.translated; display = cached.text;
            }
            else {
                const auto found = exactDictionary.find(source);
                if (found != exactDictionary.end()) {
                    display = *found->second; translated = true;
                    translationCache.remember(source, found->second, nullptr);
                } else if (displayTemplates.translate(source, generated)) {
                    display = generated; translated = true;
                    translationCache.remember(source, nullptr, &generated);
                } else translationCache.remember(source, nullptr, nullptr);
            }
        } catch (...) { /* Allocation failure must leave the original display intact. */ }
        if (translated && !display.empty()) {
            const OdinString replacement{display.data(), static_cast<intptr_t>(display.size())};
            EmberGenChinese::ScopedFlag guard(translating);
            { EmberGenProfile::Scope profile(EmberGenProfile::ChineseConvert); original(font, &replacement, context); }
            if (!capture) return;
            translatedCalls.fetch_add(1, std::memory_order_relaxed);
            const auto address = reinterpret_cast<unsigned char*>(font);
            auto glyphs = *reinterpret_cast<unsigned char***>(address + 0x140);
            const auto count = *reinterpret_cast<intptr_t*>(address + 0x148);
            for (intptr_t i = 0; glyphs && i < count && i < 2048; ++i)
                if (glyphs[i] && *reinterpret_cast<unsigned short*>(glyphs[i] + 4) == 0)
                    missingGlyphs.fetch_add(1, std::memory_order_relaxed);
            return;
        }
    }
    { EmberGenProfile::Scope profile(EmberGenProfile::Convert); original(font, text, context); }
}

std::string quote(const std::string& value) {
    std::string out = "\"";
    for (unsigned char c : value) {
        if (c == '"' || c == '\\') { out += '\\'; out += static_cast<char>(c); }
        else if (c < 32) {
            constexpr char hex[] = "0123456789abcdef";
            out += "\\u00"; out += hex[c >> 4]; out += hex[c & 15];
        } else out += static_cast<char>(c);
    }
    return out + '"';
}

DWORD WINAPI worker(void*) noexcept {
    EmberGenChinese::StartupResult startup;
    auto fail = [&](unsigned code) { if (startup.code != 0) startup.code = code; return code; };
    try {
        const auto folder = modulePath(self).parent_path();
        const auto logs = EmberGenChinese::logDirectory();
        EmberGenProfile::initialize();
        // Text capture would distort timing and is excluded from performance runs.
        diagnosticsEnabled = !logs.empty() && EmberGenProfile::captureAllowed() &&
            EmberGenChinese::environmentEnabled(L"EMBERGEN_CHINESE_DIAGNOSTICS");
        capturing.store(diagnosticsEnabled);
        HMODULE module = GetModuleHandleW(nullptr);
        MODULEINFO moduleInfo{};
        if (!module || !K32GetModuleInformation(GetCurrentProcess(), module,
                                                &moduleInfo, sizeof(moduleInfo))) return fail(1);
        const auto image = reinterpret_cast<const unsigned char*>(module);
        std::ofstream compatibilityLog;
        if (!logs.empty()) compatibilityLog.open(EmberGenChinese::processLogPath(logs, L"compatibility"));
        const auto resolved = EmberGenCompatibility::scan(image, moduleInfo.SizeOfImage, compatibilityLog);
        // The native 95-character prefill repeats at every zoom size. Real
        // captures with the CJK replacement showed a large increase in cold
        // glyph work. Generate only requested characters; retain explicit 0
        // for comparison with native prefill without changing dictionaries.
        wchar_t lazySetting[8]{};
        const bool lazyRequested = !(GetEnvironmentVariableW(L"EMBERGEN_CHINESE_LAZY_GLYPHS", lazySetting, 8) == 1 &&
                                     lazySetting[0] == L'0');
        const auto lazyGlyph = lazyRequested ?
            EmberGenCompatibility::resolveLazyGlyph(image, moduleInfo.SizeOfImage, resolved[1]) :
            EmberGenCompatibility::LazyGlyph{};
#ifdef EMBERGEN_PROFILE_BUILD
        const auto glyphBuildAddress = EmberGenProfile::enabled ? EmberGenCompatibility::resolveGlyphBuild(
            image, moduleInfo.SizeOfImage,
            EmberGenCompatibility::resolveLazyGlyph(image, moduleInfo.SizeOfImage, resolved[1])) : nullptr;
#endif
        if (!resolved[0] || !resolved[1]) {
            compatibilityLog << "core unavailable; no hooks installed\n";
            return fail(1);
        }
        wchar_t sharingSetting[8]{};
        shareReplacementFonts = !(GetEnvironmentVariableW(L"EMBERGEN_CHINESE_SHARE_FONTS", sharingSetting, 8) == 1 &&
                                   sharingSetting[0] == L'0');
        compatibilityLog << "shared_replacement_fonts=" << shareReplacementFonts << '\n';
        const bool wrapAvailable = resolved[2] && resolved[3];
        const bool menuAvailable = resolved[4] && resolved[5] && resolved[6] && resolved[7];
        compatibilityLog << "core=1 wrap=" << wrapAvailable << " menu=" << menuAvailable << '\n';
        compatibilityLog.flush();
        wchar_t windows[32768]{};
        if (!GetWindowsDirectoryW(windows, 32768)) return fail(7);
        auto readFont = [](const std::filesystem::path& path) {
            std::ifstream stream(path, std::ios::binary | std::ios::ate);
            const std::streamoff length = stream.tellg();
            if (!stream || length <= 0 || length > 128 * 1024 * 1024) return std::vector<char>{};
            std::vector<char> data(static_cast<size_t>(length));
            stream.seekg(0);
            if (!stream.read(data.data(), length)) return std::vector<char>{};
            return data;
        };
        regularFont = readFont(std::filesystem::path(windows) / "Fonts/msyh.ttc");
        boldFont = readFont(std::filesystem::path(windows) / "Fonts/msyhbd.ttc");
        if (regularFont.empty() || boldFont.empty()) return fail(8);
        std::vector<std::filesystem::path> files;
        for (const auto& item : std::filesystem::directory_iterator(folder / "translations")) {
            const auto name = item.path().filename().wstring();
            if (item.is_regular_file() && name.size() >= 8 && name.substr(name.size()-8) == L"_zh.json")
                files.push_back(item.path());
        }
        std::sort(files.begin(), files.end());
        {
            EmberGenChineseJson::DictionaryDocument loaded;
            for (const auto& file : files) {
                std::ifstream stream(file, std::ios::binary);
                std::string json((std::istreambuf_iterator<char>(stream)), {});
                EmberGenChineseJson::DictionaryDocument parsed;
                if (!EmberGenChineseJson::parseDictionaryDocument(json, parsed)) {
                    compatibilityLog << "dictionary rejected: " << file.filename().u8string() << '\n';
                    continue;
                }
                EmberGenChineseJson::mergeDictionaryDocument(loaded, parsed);
            }
            dictionary = std::move(loaded.translations);
            // Exact translations can also contain reviewed dynamic placeholders.
            std::vector<std::pair<std::string, std::string>> ordered;
            ordered.reserve(loaded.templates.size());
            for (const auto& item : dictionary)
                if (item.first.find('%') != std::string::npos &&
                    loaded.templates.find(item.first) == loaded.templates.end()) ordered.push_back(item);
            for (const auto& item : loaded.templates) ordered.push_back(item);
            std::sort(ordered.begin(), ordered.end());
            for (const auto& item : ordered) displayTemplates.add(item.first, item.second);
            displayTemplates.finish();
        } // Release all loading/ordering copies before rendering or diagnostics.
        if (dictionary.empty() && displayTemplates.empty()) return fail(9);
        exactDictionary.reserve(dictionary.size());
        for (const auto& item : dictionary) exactDictionary.emplace(item.first, &item.second);
        EmberGenChineseMenu::initialize(self, resolved[4], resolved[5], resolved[6], resolved[7]);
        original = reinterpret_cast<Convert>(const_cast<unsigned char*>(resolved[0]));
        originalFontInit = reinterpret_cast<FontInit>(const_cast<unsigned char*>(resolved[1]));
        originalWrap = reinterpret_cast<EmberGenChinese::WrapText>(const_cast<unsigned char*>(resolved[2]));
        measureText = reinterpret_cast<MeasureText>(const_cast<unsigned char*>(resolved[3]));
        LONG status = DetourTransactionBegin();
        if (status != NO_ERROR) return fail(3);
        status = DetourUpdateThread(GetCurrentThread());
        if (status == NO_ERROR) status = DetourAttach(reinterpret_cast<PVOID*>(&original), hookConvert);
        if (status == NO_ERROR) status = DetourAttach(reinterpret_cast<PVOID*>(&originalFontInit), hookFontInit);
        if (status == NO_ERROR && wrapAvailable) status = DetourAttach(reinterpret_cast<PVOID*>(&originalWrap), hookWrap);
        if (status == NO_ERROR && menuAvailable) status = DetourAttach(
            reinterpret_cast<PVOID*>(&EmberGenChineseMenu::original), EmberGenChineseMenu::hook);
        if (status != NO_ERROR) { DetourTransactionAbort(); return fail(4); }
        if (DetourTransactionCommit() != NO_ERROR) return fail(5);
        // Optional transaction: failure leaves the working translation intact.
        bool lazyInstalled = false;
        if (lazyGlyph.function) {
            originalGlyph = reinterpret_cast<GlyphLookup>(const_cast<unsigned char*>(lazyGlyph.function));
            prefillCaller = lazyGlyph.caller;
            if (DetourTransactionBegin() == NO_ERROR) {
                LONG optional = DetourUpdateThread(GetCurrentThread());
                if (optional == NO_ERROR) optional = DetourAttach(reinterpret_cast<PVOID*>(&originalGlyph), hookGlyph);
                if (optional == NO_ERROR) lazyInstalled = DetourTransactionCommit() == NO_ERROR;
                else DetourTransactionAbort();
            }
        }
        compatibilityLog << "lazy_ascii_requested=" << lazyRequested << " lazy_ascii_prefill=" << lazyInstalled << '\n';
#ifdef EMBERGEN_PROFILE_BUILD
        EmberGenProfile::glyphLookupAvailable = lazyInstalled;
        bool buildProfileInstalled = false;
        if (glyphBuildAddress) {
            originalGlyphBuild = reinterpret_cast<GlyphBuild>(const_cast<unsigned char*>(glyphBuildAddress));
            if (DetourTransactionBegin() == NO_ERROR) {
                LONG optional = DetourUpdateThread(GetCurrentThread());
                if (optional == NO_ERROR) optional = DetourAttach(reinterpret_cast<PVOID*>(&originalGlyphBuild), hookGlyphBuild);
                if (optional == NO_ERROR) buildProfileInstalled = DetourTransactionCommit() == NO_ERROR;
                else DetourTransactionAbort();
            }
        }
        compatibilityLog << "glyph_build_profile=" << buildProfileInstalled << '\n';
        EmberGenProfile::glyphBuildAvailable = buildProfileInstalled;
#endif
        compatibilityLog.flush();
        HMODULE pinned = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                reinterpret_cast<LPCWSTR>(self), &pinned)) return fail(10);
        startup.code = 0;
        startup.publish(); // Publish before optional, bounded diagnostics keep the worker alive.
        compatibilityLog.close();
        EmberGenProfile::record(logs, EmberGenChineseMenu::enabled);
        if (!diagnosticsEnabled) return 0;
        // GPU initialization may take longer than the initial capture window.
        for (unsigned attempt = 0; attempt < 240 && calls.load() == 0; ++attempt)
            Sleep(500);
        Sleep(15000);
        capturing.store(false, std::memory_order_relaxed);
        std::lock_guard<std::mutex> lock(captureMutex);
        std::ofstream out(logs / "display-captured.json", std::ios::binary);
        out << "{\"mode\":\"translation-preview\",\"calls\":" << calls.load()
            << ",\"translated_calls\":" << translatedCalls.load()
            << ",\"replaced_fonts\":" << replacedFonts.load()
            << ",\"wrap_calls\":" << wrapCalls.load()
            << ",\"wrap_translated\":" << wrapTranslated.load()
            << ",\"missing_glyphs\":" << missingGlyphs.load() << ",\"translations\":{";
        bool first = true;
        for (const auto& text : texts) {
            if (!first) out << ',';
            first = false;
            out << '\n' << quote(text) << ":\"\"";
        }
        out << "\n}}\n";
        std::ofstream(logs / "probe-status.txt") << "display probe completed; calls=" << calls.load() << '\n';
        texts.clear();
        return 0;
    } catch (...) {
        capturing.store(false, std::memory_order_relaxed);
        return fail(6);
    }
}
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        self = instance;
        DisableThreadLibraryCalls(instance);
        HANDLE thread = CreateThread(nullptr, 0, worker, nullptr, 0, nullptr);
        if (!thread) return FALSE;
        CloseHandle(thread);
    }
    return TRUE;
}

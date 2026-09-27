// Pure display translation for the separately fingerprinted GeoGen/IlluGen/LiquiGen JUI renderer.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include "generated_wrap_profiles.h"
#ifdef JANGAFX_DIAGNOSTIC_CAPTURE
#include <mutex>
#include <unordered_set>
#endif
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "font_assets.h"
#include "dictionary_loader.h"
#include "hook_transaction.h"
#include "scoped_state.h"
#include "windows_paths.h"
#include "exception_report.h"
#include "text_resolver.h"
#include "display_lookup.h"
#include "font_resolver.h"
#include "atlas_resolver.h"
#include "../text/atlas_pages.h"
#include "runtime_options.h"
#include "menu_resolver.h"
#include "../ui/native_menu.h"
#include "../text/outline_reuse.h"
#include "../text/pixel_size_reuse.h"
#include "../text/recent_glyphs.h"
#include <intrin.h>
#include "../text/display_templates.h"
#include "../text/layout_cache.h"
#include "../text/render_cache.h"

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
using WrapText = void* (*)(void*, void*, const NativeString*, int, void*, void*);
using MeasureText = float (*)(void*, const NativeString*, unsigned, void*);
using TextWidget = void* (*)(void*, const NativeString*, void*, void*);
WrapText originalWrap = nullptr;
MeasureText measureText = nullptr;
TextWidget originalTextWidget = nullptr;
std::unordered_map<std::string, std::string> dictionary;
std::unordered_map<std::string_view, const std::string*> exactIndex;
EmberGenChinese::DisplayTemplates templates;
JangaFXDisplay::Lookup displayLookup;
std::vector<char> regularFont, boldFont;
thread_local bool converting = false;
thread_local bool wrapping = false;
thread_local bool translatingWidget = false;
thread_local EmberGenChinese::TranslationCache translationCache;
thread_local EmberGenChinese::LayoutCache layoutCache;
thread_local EmberGenChinese::ConversionGlyphCache conversionGlyphCache;
thread_local EmberGenChinese::OutlineReuse outlineReuse;
thread_local bool initializingReplacementFont = false;
using GlyphLookup = void* (*)(void*, int, void*);
using FontInit = unsigned char (*)(void*, const NativeString*, const NativeString*, intptr_t,
                                  const NativeString*, void**, void*);
using LoadOutline = int (*)(void*, unsigned, int);
using RenderOutline = int (*)(void*, void*, unsigned);
using SetPixelSize = int (*)(void*, unsigned, unsigned);
GlyphLookup originalGlyph = nullptr;
FontInit originalFontInit = nullptr;
LoadOutline originalLoadOutline = nullptr;
RenderOutline renderOutline = nullptr;
SetPixelSize originalSetPixelSize = nullptr;
JangaFXCompatibility::FontAddresses fontAddresses;
bool fontHooksInstalled = false, outlineHookInstalled = false, sizeHookInstalled = false;
bool shareFonts = true, lazyAscii = true;
bool batchRecentGlyphs = true;
bool atlasPagesInstalled = false;
using GlyphBuild = void* (*)(void*,int,int,void*);
using AtlasPack = void* (*)(void*,int,int,void*);
GlyphBuild originalGlyphBuild = nullptr;
AtlasPack originalAtlasPack = nullptr;
void* hookGlyphBuild(void* font,int index,int cp,void* context) {
    const auto state = JangaFXAtlas::enter(font,0xc0);
    void* result;
    __try { result = originalGlyphBuild(font,index,cp,context); }
    __finally { JangaFXAtlas::leave(state); }
    return result;
}
void* hookAtlasPack(void* page,int width,int height,void* context) {
    return JangaFXAtlas::fits(page,width,height) ? originalAtlasPack(page,width,height,context) : nullptr;
}
thread_local JangaFXText::RecentGlyphs recentGlyphs;

__declspec(noinline) void* hookGlyph(void* font, int codepoint, void* context) {
    if (lazyAscii && initializingReplacementFont && fontAddresses.prefillCaller &&
        _ReturnAddress() == fontAddresses.prefillCaller && codepoint >= 32 && codepoint < 127)
        return nullptr; // Complete verified font_init body ignores this prefill return value.
    void* result = conversionGlyphCache.get(font, codepoint, [&] { return originalGlyph(font, codepoint, context); });
    if (batchRecentGlyphs && result && !initializingReplacementFont) recentGlyphs.observed(font,codepoint);
    return result;
}
unsigned char hookFontInit(void* renderer, const NativeString* path, const NativeString* name,
                           intptr_t size, const NativeString* bytes, void** output, void* context) {
    // The verified JUI body always registers a new logical font, while its face
    // cache uses both path and name. Equal replacement bytes share that face.
    const bool regular = bytes && bytes->data == regularFont.data() && bytes->size == static_cast<intptr_t>(regularFont.size());
    const bool bold = bytes && bytes->data == boldFont.data() && bytes->size == static_cast<intptr_t>(boldFont.size());
    const bool replacement = regular || bold;
    const bool sharing = replacement && shareFonts && path && name;
    const NativeString originalPath = path ? *path : NativeString{};
    const NativeString originalName = name ? *name : NativeString{};
    NativeString canonical{};
    if (sharing) {
        const auto key = EmberGenChinese::replacementFontKey(bold ? EmberGenChinese::ReplacementFont::Bold : EmberGenChinese::ReplacementFont::Regular);
        canonical = {key.data(), static_cast<intptr_t>(key.size())};
        path = &canonical; name = &canonical;
    }
    unsigned char result;
    {
        JangaFXState::ScopedFlag guard(initializingReplacementFont, replacement);
        result = originalFontInit(renderer, path, name, size, bytes, output, context);
    }
    if (sharing && output && *output) {
        // JUI's outer request cache compares the original logical name+size.
        // Share the native face-cache key during creation, then restore those
        // logical identifiers before returning. Otherwise every future request
        // for Roboto would miss the registry and keep creating another font.
        // The complete init profile verifies both 16-byte metadata stores.
        auto* font = static_cast<unsigned char*>(*output);
        std::memcpy(font + 0x28, &originalPath, sizeof(originalPath));
        std::memcpy(font + 0x38, &originalName, sizeof(originalName));
    }
    conversionGlyphCache.invalidate();
    if (output && *output) layoutCache.invalidateFont(*output);
    if (batchRecentGlyphs && output && *output) {
        recentGlyphs.forgotten(*output);
        if (replacement && originalGlyph && size >= 6 && size <= 96) {
            const auto seed = recentGlyphs.registered(*output,renderer,bold ? 2u : 1u,static_cast<unsigned>(size));
            if (JangaFXNativeMenu::enabled.load(std::memory_order_relaxed)) {
                JangaFXState::ScopedFlag guard(initializingReplacementFont,true);
                for (size_t i = 0; i < seed.count; ++i) originalGlyph(*output,static_cast<int>(seed.points[i]),context);
            }
        }
    }
    return result;
}
__declspec(noinline) int hookLoadOutline(void* face, unsigned glyph, int flags) {
    const auto result = outlineReuse.get(face, glyph, flags, _ReturnAddress(), fontAddresses.measureCaller, fontAddresses.renderCaller,
        [&] { return originalLoadOutline(face, glyph, flags); },
        [&](void* slot) {
            void* library = nullptr; std::memcpy(&library, slot, sizeof(library));
            return renderOutline(library, slot, 0);
        }, [](void* candidate) {
            return EmberGenChinese::replacementOutlineFace(candidate, regularFont.data(), boldFont.data());
        });
    JangaFXAtlas::rendered(face,flags,result);
    return result;
}
__declspec(noinline) int hookSetPixelSize(void* face, unsigned width, unsigned height) {
    const auto caller = _ReturnAddress();
    const bool known = caller == fontAddresses.sizeCallers[0] || caller == fontAddresses.sizeCallers[1] ||
        caller == fontAddresses.sizeCallers[2];
    return EmberGenChinese::setPixelSize(face, width, height, caller, known ? caller : nullptr, nullptr,
        [&] { return originalSetPixelSize(face, width, height); },
        [](void* candidate) {
            return EmberGenChinese::replacementOutlineFace(candidate, regularFont.data(), boldFont.data()) &&
                EmberGenChinese::usesSizeRequest(candidate, fontAddresses.request);
        });
}
#ifdef JANGAFX_DIAGNOSTIC_CAPTURE
std::mutex captureMutex;
std::unordered_set<std::string> captured;
std::unordered_set<std::string> translatedCaptured;
std::unordered_set<std::string> wrappedCaptured;
std::unordered_set<std::string> translatedWrappedCaptured;
std::unordered_set<std::string> layoutCaptured;
std::unordered_set<std::string> fragmentCallers;
std::unordered_set<std::string> fragmentStacks;
std::unordered_set<std::string> textWidgetCaptured;
std::unordered_set<std::string> translatedWidgetCaptured;
using LayoutText = void* (*)(void*, const NativeString*, const NativeString*, uint64_t,
                             void*, void*, void*);
LayoutText originalLayout = nullptr;
bool readableString(const NativeString* source) {
    if (!source || !source->data || source->size <= 0 || source->size > 16384) return false;
    MEMORY_BASIC_INFORMATION region{};
    if (!VirtualQuery(source->data, &region, sizeof(region)) || region.State != MEM_COMMIT ||
        (region.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
    const auto begin = reinterpret_cast<uintptr_t>(source->data);
    const auto end = reinterpret_cast<uintptr_t>(region.BaseAddress) + region.RegionSize;
    return begin <= end && static_cast<size_t>(source->size) <= end - begin;
}
void* hookLayout(void* arg1, const NativeString* arg2, const NativeString* arg3,
                 uint64_t arg4, void* arg5, void* arg6, void* arg7) {
    try {
        for (const auto* source : {arg2, arg3}) {
            if (!readableString(source)) continue;
            std::lock_guard<std::mutex> lock(captureMutex);
            if (layoutCaptured.size() < 10000)
                layoutCaptured.emplace(source->data, static_cast<size_t>(source->size));
        }
    } catch (...) { /* Diagnostics must never affect host rendering. */ }
    return originalLayout(arg1, arg2, arg3, arg4, arg5, arg6, arg7);
}
#endif

void* hookTextWidget(void* arg1, const NativeString* source, void* arg3, void* arg4) {
    if (!JangaFXNativeMenu::enabled.load(std::memory_order_relaxed) ||
        translatingWidget || !source || !source->data || source->size <= 0 || source->size > 16384)
        return originalTextWidget(arg1, source, arg3, arg4);
    const std::string* translation = nullptr;
    try {
        const std::string_view key(source->data, static_cast<size_t>(source->size));
#ifdef JANGAFX_DIAGNOSTIC_CAPTURE
        {
            std::lock_guard<std::mutex> lock(captureMutex);
            if (textWidgetCaptured.size() < 10000) textWidgetCaptured.emplace(key);
        }
#endif
        translation = displayLookup.stable(key, translationCache);
    } catch (...) { return originalTextWidget(arg1, source, arg3, arg4); }
    if (!translation) return originalTextWidget(arg1, source, arg3, arg4);
    JangaFXState::ScopedFlag widgetGuard(translatingWidget);
    const NativeString replacement{translation->data(), static_cast<intptr_t>(translation->size())};
    void* result = originalTextWidget(arg1, &replacement, arg3, arg4);
#ifdef JANGAFX_DIAGNOSTIC_CAPTURE
    try {
        std::lock_guard<std::mutex> lock(captureMutex);
        if (translatedWidgetCaptured.size() < 10000)
            translatedWidgetCaptured.emplace(source->data, static_cast<size_t>(source->size));
    } catch (...) {}
#endif
    return result;
}

void* hookWrap(void* output, void* font, const NativeString* source, int width,
               void* allocator, void* context) {
    if (!JangaFXNativeMenu::enabled.load(std::memory_order_relaxed) ||
        wrapping || !source || !source->data || source->size <= 0 || source->size > 16384)
        return originalWrap(output, font, source, width, allocator, context);
    const std::string* translated = nullptr;
    try {
        const std::string_view key(source->data, static_cast<size_t>(source->size));
#ifdef JANGAFX_DIAGNOSTIC_CAPTURE
        {
            std::lock_guard<std::mutex> lock(captureMutex);
            if (wrappedCaptured.size() < 10000) wrappedCaptured.emplace(key);
        }
#endif
        translated = displayLookup.stable(key, translationCache);
    } catch (...) { return originalWrap(output, font, source, width, allocator, context); }
    if (!translated) return originalWrap(output, font, source, width, allocator, context);
    JangaFXState::ScopedFlag wrapGuard(wrapping);
    const EmberGenChinese::LinePlan* plan = nullptr;
    try {
        if (width > 0 && font && measureText) {
            uint32_t sizeBits = 0;
            std::memcpy(&sizeBits, static_cast<const unsigned char*>(font) + 0xc0, sizeof(sizeBits));
            plan = &layoutCache.get(font, sizeBits, width, *translated, [&] {
                return EmberGenChinese::planLines(*translated, width, [&](std::string_view value) {
                    const NativeString candidate{value.data(), static_cast<intptr_t>(value.size())};
                    return measureText(font, &candidate, 0, context);
                });
            });
        }
    } catch (...) { plan = nullptr; }
    const std::string& display = plan ? plan->text : *translated;
    const NativeString replacement{display.data(), static_cast<intptr_t>(display.size())};
    void* result = nullptr;
    result = originalWrap(output, font, &replacement, width, allocator, context);
    if (plan && !EmberGenChinese::restoreLineSlices(
                    static_cast<EmberGenChinese::DisplayLines*>(output), *plan, *translated)) {
        const NativeString stable{translated->data(), static_cast<intptr_t>(translated->size())};
        result = originalWrap(output, font, &stable, width, allocator, context);
    }
#ifdef JANGAFX_DIAGNOSTIC_CAPTURE
    try {
        std::lock_guard<std::mutex> lock(captureMutex);
        if (translatedWrappedCaptured.size() < 10000)
            translatedWrappedCaptured.emplace(source->data, static_cast<size_t>(source->size));
    } catch (...) {}
#endif
    return result;
}

void hookConvert(void* font, const NativeString* source, unsigned flags, void* context) {
    EmberGenChinese::ConversionGlyphCache::Scope glyphScope(conversionGlyphCache);
    if (!JangaFXNativeMenu::enabled.load(std::memory_order_relaxed) ||
        converting || !source || !source->data || source->size <= 0 || source->size > 16384) {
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
            if (key.find("Optical") != std::string_view::npos ||
                key.find("flipbook") != std::string_view::npos ||
                key.find("stride") != std::string_view::npos) {
                auto* module = reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
                auto* caller = reinterpret_cast<unsigned char*>(_ReturnAddress());
                if (module && caller >= module && fragmentCallers.size() < 10000)
                    fragmentCallers.emplace(std::to_string(static_cast<size_t>(caller - module)) + "\t" + std::string(key));
                if (module && fragmentStacks.size() < 30) {
                    void* frames[20]{};
                    const WORD count = CaptureStackBackTrace(0, 20, frames, nullptr);
                    std::string stack(key);
                    for (WORD index = 0; index < count; ++index) {
                        auto* address = reinterpret_cast<unsigned char*>(frames[index]);
                        stack += "\t" + std::to_string(address >= module ?
                            static_cast<size_t>(address - module) : 0);
                    }
                    fragmentStacks.emplace(std::move(stack));
                }
            }
        }
#endif
        const auto result = displayLookup.find(key, translationCache, generated);
        if (result.translated) translated = result.text;
    } catch (...) {
        // Translation lookup is optional; preserve native rendering on failure.
        translated = {};
    }
#ifdef JANGAFX_DIAGNOSTIC_CAPTURE
    if (!translated.empty() && source->size <= 512) {
        try {
            std::lock_guard<std::mutex> lock(captureMutex);
            if (translatedCaptured.size() < 10000)
                translatedCaptured.emplace(source->data, static_cast<size_t>(source->size));
        } catch (...) {}
    }
#endif
    if (!translated.empty()) {
        JangaFXState::ScopedFlag convertGuard(converting);
        const NativeString display{translated.data(), static_cast<intptr_t>(translated.size())};
        originalConvert(font, &display, flags, context);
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

bool loadTranslations(const std::filesystem::path& folder, unsigned& rejected, const std::wstring& product) {
    // Product names come from the verified ASCII compatibility profiles.
    std::string name;
    for (const auto character : product) name.push_back(static_cast<char>(character));
    auto result = JangaFXDictionary::load(folder / L"translations", name);
    rejected = result.rejected;
    if (!result.directoryAvailable) return false;
    auto& loaded = result.document;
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
    displayLookup.matching.options.enabled = JangaFXOptions::enabled(L"JANGAFX_CHINESE_FUZZY");
    displayLookup.initialize(exactIndex, templates);
    return !exactIndex.empty() || !templates.empty();
}

const JangaFXProfile::TextProfile* currentProduct() {
    const auto path = JangaFXPaths::moduleFilename(nullptr);
    if (path.empty()) return nullptr;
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
                              bool translationsLoaded, unsigned rejectedDictionaries,
                              LONG detourStatus,
                              bool modulePinned, bool wrapInstalled,
                              bool widgetInstalled, bool menuInstalled, int fontRestoreStatus) noexcept {
    try {
        const auto localAppData = JangaFXPaths::environment(L"LOCALAPPDATA");
        if (localAppData.empty()) return;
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
            << " dictionaries_rejected=" << rejectedDictionaries
            << " detour_status=" << detourStatus
            << " module_pinned=" << modulePinned
            << " wrap_hook=" << wrapInstalled
            << " text_widget_hook=" << widgetInstalled
            << " menu_hook=" << menuInstalled
            << " chinese_enabled=" << JangaFXNativeMenu::enabled.load(std::memory_order_relaxed)
            << " font_hooks=" << fontHooksInstalled
            << " share_fonts=" << (fontHooksInstalled && shareFonts)
            << " lazy_ascii=" << (fontHooksInstalled && lazyAscii)
            << " batch_recent_glyphs=" << (fontHooksInstalled && batchRecentGlyphs)
            << " atlas_pages=" << atlasPagesInstalled
            << " glyph_cache=" << fontHooksInstalled
            << " reuse_outlines=" << outlineHookInstalled
            << " reuse_pixel_size=" << sizeHookInstalled
            << " fuzzy_enabled=" << displayLookup.matching.options.enabled
            << " matching_conflicts=" << displayLookup.matching.conflicts()
            << " font_restore=" << fontRestoreStatus << '\n';
    } catch (...) {}
}

DWORD WINAPI worker(void*) {
    bool ready = false;
    const JangaFXProfile::TextProfile* profile = nullptr;
    JangaFXCompatibility::ScanResult resolution;
    unsigned fontRecords = 0;
    bool fontsPatched = false, translationsLoaded = false, modulePinned = false;
    unsigned rejectedDictionaries = 0;
    bool wrapInstalled = false, widgetInstalled = false, menuInstalled = false;
    int fontRestoreStatus = -1; // Not needed; 0 means failed, 1 means restored.
    LONG detourStatus = -1;
    try {
        profile = currentProduct();
        const auto localData=JangaFXPaths::environment(L"LOCALAPPDATA");
        if (profile && !localData.empty())
            JangaFXExceptions::initialize(std::filesystem::path(localData) / L"JangaFXChinese" / profile->product / L"logs", self);
        const auto dllPath = JangaFXPaths::moduleFilename(self);
        const auto windows = JangaFXPaths::windowsDirectory();
        if (profile && !dllPath.empty() && !windows.empty()) {
            const auto folder = std::filesystem::path(dllPath).parent_path();
            const auto fontFolder = std::filesystem::path(windows) / L"Fonts";
            regularFont = readFont(fontFolder / L"msyh.ttc");
            boldFont = readFont(fontFolder / L"msyhbd.ttc");
            translationsLoaded = loadTranslations(folder, rejectedDictionaries, profile->product);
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
                if (address) {
                    HMODULE pinned = nullptr;
                    modulePinned = GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                        reinterpret_cast<LPCWSTR>(self), &pinned) != 0;
                }
                if (modulePinned && address && JangaFXFontAssets::locate(image, imageSize, fonts)) {
                    fontRecords = static_cast<unsigned>(fonts.size());
                    fontsPatched = JangaFXFontAssets::replace(fonts, regularFont, boldFont);
                }
                if (fontsPatched) {
                    // Resolve immutable native bodies before Detours rewrites
                    // any prologue; checking an already hooked converter must fail.
                    fontAddresses = JangaFXCompatibility::resolveFonts(image, imageSize, address);
                    const auto menuAddresses = JangaFXCompatibility::resolveMenu(image, imageSize, address);
                    if (menuAddresses[0])
                        JangaFXNativeMenu::initialize(self, profile->product, menuAddresses[0],
                            menuAddresses[1], menuAddresses[2], menuAddresses[4], false);
                    originalConvert = reinterpret_cast<Convert>(const_cast<unsigned char*>(address));
                    const auto wrapResolution = JangaFXCompatibility::scan(image, imageSize, JangaFXWrapProfile::wrap);
                    const auto measureResolution = JangaFXCompatibility::scan(image, imageSize, JangaFXWrapProfile::measure);
                    const auto widgetResolution = JangaFXCompatibility::scan(image, imageSize, JangaFXWrapProfile::text_widget);
                    if (wrapResolution.address && measureResolution.address) {
                        originalWrap = reinterpret_cast<WrapText>(const_cast<unsigned char*>(wrapResolution.address));
                        measureText = reinterpret_cast<MeasureText>(const_cast<unsigned char*>(measureResolution.address));
                    }
                    if (widgetResolution.address)
                        originalTextWidget = reinterpret_cast<TextWidget>(const_cast<unsigned char*>(widgetResolution.address));
#ifdef JANGAFX_DIAGNOSTIC_CAPTURE
                    const auto layoutResolution = JangaFXCompatibility::scan(image, imageSize, JangaFXWrapProfile::layout);
                    if (layoutResolution.address)
                        originalLayout = reinterpret_cast<LayoutText>(const_cast<unsigned char*>(layoutResolution.address));
#endif
                    detourStatus = JangaFXHooks::install({JangaFXHooks::bind(originalConvert, hookConvert)});
                    ready = detourStatus == NO_ERROR;
                    if (!ready && fontsPatched) {
                        fontRestoreStatus = JangaFXFontAssets::restore(fonts) ? 1 : 0;
                        if (fontRestoreStatus == 1) fontsPatched = false;
                    }
                    // The earlier wrap entry is optional on other host builds.
                    // Failure to attach it must not disable the verified glyph hook.
                    if (ready && originalWrap)
                        wrapInstalled = JangaFXHooks::install({JangaFXHooks::bind(originalWrap, hookWrap)}) == NO_ERROR;
                    if (ready && originalTextWidget)
                        widgetInstalled = JangaFXHooks::install({JangaFXHooks::bind(originalTextWidget, hookTextWidget)}) == NO_ERROR;
                    if (ready && menuAddresses[0])
                        menuInstalled = JangaFXHooks::install({JangaFXHooks::bind(
                            JangaFXNativeMenu::original, JangaFXNativeMenu::hook)}) == NO_ERROR;
                    if (ready) {
                        shareFonts = JangaFXOptions::enabled(L"JANGAFX_CHINESE_SHARE_FONTS");
                        lazyAscii = JangaFXOptions::enabled(L"JANGAFX_CHINESE_LAZY_ASCII");
                        batchRecentGlyphs = JangaFXOptions::enabled(L"JANGAFX_CHINESE_BATCH_GLYPHS");
                        if (fontAddresses.lookup && fontAddresses.init) {
                            originalGlyph = reinterpret_cast<GlyphLookup>(const_cast<unsigned char*>(fontAddresses.lookup));
                            originalFontInit = reinterpret_cast<FontInit>(const_cast<unsigned char*>(fontAddresses.init));
                            fontHooksInstalled = JangaFXHooks::install({JangaFXHooks::bind(originalGlyph, hookGlyph),
                                JangaFXHooks::bind(originalFontInit, hookFontInit)}) == NO_ERROR;
                        }
                        if (fontAddresses.load && JangaFXOptions::enabled(L"JANGAFX_CHINESE_REUSE_OUTLINES")) {
                            originalLoadOutline = reinterpret_cast<LoadOutline>(const_cast<unsigned char*>(fontAddresses.load));
                            renderOutline = reinterpret_cast<RenderOutline>(const_cast<unsigned char*>(fontAddresses.render));
                            outlineHookInstalled = JangaFXHooks::install({JangaFXHooks::bind(originalLoadOutline, hookLoadOutline)}) == NO_ERROR;
                        }
                        if (fontAddresses.setSize && JangaFXOptions::enabled(L"JANGAFX_CHINESE_REUSE_PIXEL_SIZE")) {
                            originalSetPixelSize = reinterpret_cast<SetPixelSize>(const_cast<unsigned char*>(fontAddresses.setSize));
                            sizeHookInstalled = JangaFXHooks::install({JangaFXHooks::bind(originalSetPixelSize, hookSetPixelSize)}) == NO_ERROR;
                        }
                        if (outlineHookInstalled && JangaFXOptions::enabled(L"JANGAFX_CHINESE_SMALL_ATLAS")) {
                            const auto builder = JangaFXCompatibility::callTarget(image,imageSize,fontAddresses.lookup,156);
                            const auto pages = JangaFXCompatibility::resolveAtlasPages(image,imageSize,builder,true);
                            if (pages.build && pages.pack) {
                                originalGlyphBuild = reinterpret_cast<GlyphBuild>(const_cast<unsigned char*>(pages.build));
                                originalAtlasPack = reinterpret_cast<AtlasPack>(const_cast<unsigned char*>(pages.pack));
                                atlasPagesInstalled = JangaFXHooks::install({JangaFXHooks::bind(originalGlyphBuild,hookGlyphBuild),
                                    JangaFXHooks::bind(originalAtlasPack,hookAtlasPack)}) == NO_ERROR;
                            }
                        }
                    }
#ifdef JANGAFX_DIAGNOSTIC_CAPTURE
                    if (ready && originalLayout)
                        JangaFXHooks::install({JangaFXHooks::bind(originalLayout, hookLayout)});
#endif
                }
            }
        }
    } catch (...) { ready = false; }
    writeCompatibilityReport(profile ? profile->product : L"Unknown", ready, resolution,
                             fontRecords, fontsPatched, translationsLoaded, rejectedDictionaries, detourStatus,
                             modulePinned, wrapInstalled, widgetInstalled, menuInstalled, fontRestoreStatus);
    signalResult(ready);
#ifdef JANGAFX_DIAGNOSTIC_CAPTURE
    if (ready) {
        Sleep(7000);
        const auto path = JangaFXPaths::moduleFilename(self);
        if (!path.empty()) {
            std::ofstream output(std::filesystem::path(path).parent_path() / L"captured-ui-text.txt");
            std::ofstream translatedOutput(std::filesystem::path(path).parent_path() / L"translated-ui-text.txt");
            std::ofstream wrappedOutput(std::filesystem::path(path).parent_path() / L"wrapped-ui-text.txt");
            std::ofstream wrappedTranslatedOutput(std::filesystem::path(path).parent_path() / L"wrapped-translated-ui-text.txt");
            std::ofstream layoutOutput(std::filesystem::path(path).parent_path() / L"layout-ui-text.txt");
            std::ofstream callersOutput(std::filesystem::path(path).parent_path() / L"fragment-callers.txt");
            std::ofstream stacksOutput(std::filesystem::path(path).parent_path() / L"fragment-stacks.txt");
            std::ofstream widgetOutput(std::filesystem::path(path).parent_path() / L"widget-ui-text.txt");
            std::ofstream widgetTranslatedOutput(std::filesystem::path(path).parent_path() / L"widget-translated-ui-text.txt");
            std::lock_guard<std::mutex> lock(captureMutex);
            for (const auto& source : captured) output << source << '\n';
            for (const auto& source : translatedCaptured) translatedOutput << source << '\n';
            for (const auto& source : wrappedCaptured) {
                for (const char character : source) {
                    if (character == '\n') wrappedOutput << "\\n";
                    else if (character == '\r') wrappedOutput << "\\r";
                    else wrappedOutput << character;
                }
                wrappedOutput << '\n';
            }
            for (const auto& source : translatedWrappedCaptured)
                wrappedTranslatedOutput << source << '\n';
            for (const auto& source : layoutCaptured) {
                for (const char character : source) {
                    if (character == '\n') layoutOutput << "\\n";
                    else if (character == '\r') layoutOutput << "\\r";
                    else layoutOutput << character;
                }
                layoutOutput << '\n';
            }
            for (const auto& entry : fragmentCallers) callersOutput << entry << '\n';
            for (const auto& entry : fragmentStacks) stacksOutput << entry << '\n';
            for (const auto& source : textWidgetCaptured) {
                for (const char character : source) {
                    if (character == '\n') widgetOutput << "\\n";
                    else if (character == '\r') widgetOutput << "\\r";
                    else widgetOutput << character;
                }
                widgetOutput << '\n';
            }
            for (const auto& source : translatedWidgetCaptured)
                widgetTranslatedOutput << source << '\n';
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

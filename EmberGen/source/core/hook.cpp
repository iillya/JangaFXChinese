// Display-only translation. Host data stays unchanged.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include "../compatibility/hook_resolver.h"
#include "../compatibility/lazy_glyph.h"
#include "../compatibility/outline_resolver.h"
#include "../compatibility/pixel_size_resolver.h"
#include <intrin.h>
#include "runtime_support.h"
#include "../../../shared/runtime/hook_transaction.h"
#include "../../../shared/runtime/dictionary_loader.h"
#include "../../../shared/runtime/display_lookup.h"
#include "../../../shared/runtime/exception_report.h"
#include "../../../shared/runtime/runtime_options.h"
#include "performance_profile.h"
#include "../../../shared/text/layout_cache.h"
#include "../../../shared/text/render_cache.h"
#include "../../../shared/text/outline_reuse.h"
#include "../../../shared/text/pixel_size_reuse.h"
#include "../../../shared/text/recent_glyphs.h"
#include "../../../shared/text/atlas_pages.h"
#include "../../../shared/runtime/atlas_resolver.h"
#include <algorithm>
#include <unordered_map>
#include "../../../shared/text/display_templates.h"
#include "../../../shared/text/wrapped_display.h"
#include "../../../shared/text/rich_display.h"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <string>
#include <vector>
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
bool batchRecentGlyphs = true;
thread_local JangaFXText::RecentGlyphs recentGlyphs;
std::unordered_map<std::string, std::string> dictionary;
EmberGenChinese::TranslationIndex exactDictionary;
bool diagnosticsEnabled = false;
std::atomic<bool> capturing{false};
thread_local EmberGenChinese::LayoutCache layoutCache;
EmberGenChinese::DisplayTemplates displayTemplates;
JangaFXDisplay::Lookup displayLookup;
std::atomic<unsigned long> translatedCalls{0}, replacedFonts{0}, missingGlyphs{0};
thread_local bool translating = false;
thread_local EmberGenChinese::TranslationCache translationCache;
thread_local EmberGenChinese::ConversionGlyphCache conversionGlyphCache;
using LoadOutline = int (*)(void*, unsigned, int);
using RenderOutline = int (*)(void*, void*, unsigned);
LoadOutline originalLoadOutline;
RenderOutline renderOutline;
const void* outlineMeasureCaller = nullptr;
const void* outlineRenderCaller = nullptr;
thread_local EmberGenChinese::OutlineReuse outlineReuse;
using SetPixelSize = int (*)(void*, unsigned, unsigned);
SetPixelSize originalSetPixelSize;
const void* sizeRequest = nullptr;
const void* primarySizeCaller = nullptr;
const void* fallbackSizeCaller = nullptr;

__declspec(noinline) int hookSetPixelSize(void* face, unsigned width, unsigned height) {
    bool reused = false;
    const int result = EmberGenChinese::setPixelSize(face, width, height, _ReturnAddress(),
        primarySizeCaller, fallbackSizeCaller,
        [&] { return originalSetPixelSize(face, width, height); },
        [](void* candidate) {
            return EmberGenChinese::replacementOutlineFace(candidate, regularFont.data(), boldFont.data()) &&
                EmberGenChinese::usesSizeRequest(candidate, sizeRequest);
        }, &reused);
    if (reused) EmberGenProfile::pixelSizeReused();
    return result;
}

__declspec(noinline) int hookLoadOutline(void* face, unsigned glyph, int flags) {
    bool reused = false;
    const int result = outlineReuse.get(face, glyph, flags, _ReturnAddress(),
        outlineMeasureCaller, outlineRenderCaller,
        [&] { return originalLoadOutline(face, glyph, flags); },
        [&](void* slot) {
            void* library = nullptr;
            std::memcpy(&library, slot, sizeof(library));
            return renderOutline(library, slot, 0);
        },
        [](void* candidate) {
            return EmberGenChinese::replacementOutlineFace(candidate, regularFont.data(), boldFont.data());
        }, &reused);
    JangaFXAtlas::rendered(face,flags,result);
    if (reused) EmberGenProfile::outlineReused();
    return result;
}
using GlyphBuild = void* (*)(void*, int, int, void*);
GlyphBuild originalGlyphBuild;
using AtlasPack = void* (*)(void*,int,int,void*);
AtlasPack originalAtlasPack = nullptr;
bool atlasPagesInstalled = false;
void* callPagedGlyphBuild(void* font,int index,int codepoint,void* context) {
    const auto state = JangaFXAtlas::enter(font,0xb0);
    void* result;
    __try { result = originalGlyphBuild(font,index,codepoint,context); }
    __finally { JangaFXAtlas::leave(state); }
    return result;
}
void* hookGlyphBuild(void* font, int index, int codepoint, void* context) {
#ifdef EMBERGEN_PROFILE_BUILD
    EmberGenProfile::GlyphBuildScope profile(font);
#endif
    return atlasPagesInstalled ? callPagedGlyphBuild(font,index,codepoint,context) : originalGlyphBuild(font,index,codepoint,context);
}
void* hookAtlasPack(void* page,int width,int height,void* context) {
    return JangaFXAtlas::fits(page,width,height) ? originalAtlasPack(page,width,height,context) : nullptr;
}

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
    if (batchRecentGlyphs && result && !initializingReplacementFont) recentGlyphs.observed(font,codepoint);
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
        if (batchRecentGlyphs) recentGlyphs.forgotten(*output);
        if (batchRecentGlyphs && originalGlyph && selectedBytes == &replacement && size >= 6 && size <= 96) {
            const unsigned weight = selectedBytes->data == boldFont.data() ? 2u : 1u;
            const auto seed = recentGlyphs.registered(*output,renderer,weight,static_cast<unsigned>(size));
            // Complete font_init has returned; its host-owned glyph/atlas state is ready.
            // Generate the last observed labels together, before any draw uploads it.
            if (EmberGenChineseMenu::enabled.load(std::memory_order_relaxed)) {
                EmberGenChinese::ScopedFlag fontGuard(initializingReplacementFont,true);
                for (size_t i = 0; i < seed.count; ++i) originalGlyph(*output,static_cast<int>(seed.points[i]),context);
            }
        }
    }
    if (diagnosticsEnabled && capturing.load(std::memory_order_relaxed) &&
        selectedBytes == &replacement && output && *output)
        replacedFonts.fetch_add(1, std::memory_order_relaxed);
    return result;
}
std::mutex captureMutex;
std::set<std::string> texts;
std::atomic<unsigned long> calls{0};
using ParseRichText = void (*)(void*, void*, void*);
ParseRichText originalParseRichText;
std::atomic<unsigned long> parserTranslations{0};
void hookParseRichText(void* renderer, void* parser, void* context) {
    if (parser && EmberGenChineseMenu::enabled.load(std::memory_order_relaxed)) {
        const auto bytes = static_cast<const unsigned char*>(parser);
        const auto data = *reinterpret_cast<const char* const*>(bytes + 0x28);
        const auto length = *reinterpret_cast<const intptr_t*>(bytes + 0x30);
        const auto cursor = *reinterpret_cast<const intptr_t*>(bytes + 0x38);
        if (data && length >= 80 && length <= 16384 && cursor == 0) {
            const std::string* found = nullptr;
            try { found = displayLookup.stable(std::string_view(data, static_cast<size_t>(length)), translationCache); }
            catch (...) {}
            if (found) {
                EmberGenChinese::parseTranslatedDisplay(parser, *found, [&](void* local) {
                    originalParseRichText(renderer, local, context);
                });
                if (diagnosticsEnabled && capturing.load(std::memory_order_relaxed))
                    parserTranslations.fetch_add(1, std::memory_order_relaxed);
                return;
            }
        }
    }
    originalParseRichText(renderer, parser, context);
}

void* hookWrap(void* output, void* font, const EmberGenChinese::DisplayString* text,
               int width, void* allocator, void* context) {
    const bool capture = diagnosticsEnabled && capturing.load(std::memory_order_relaxed);
    if (capture) wrapCalls.fetch_add(1, std::memory_order_relaxed);
    if (formatting || !EmberGenChineseMenu::enabled.load(std::memory_order_relaxed))
        return originalWrap(output, font, text, width, allocator, context);
    const std::string* translated = nullptr;
    try {
        if (text && text->data && text->size > 0 && text->size <= 16384)
            translated = displayLookup.stable(std::string_view(text->data, static_cast<size_t>(text->size)), translationCache);
    } catch (...) {}
    if (!translated) return originalWrap(output, font, text, width, allocator, context);
    const auto& match = *translated;
    EmberGenChinese::ScopedFlag translateGuard(translating), formatGuard(formatting);
    const EmberGenChinese::LinePlan* plan = nullptr;
    try {
        if (width > 0 && font && measureText) {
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
            const auto result = displayLookup.find(source, translationCache, generated);
            if (result.cached) EmberGenProfile::translationCacheHit();
            translated = result.translated; display = result.text;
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
        const auto exceptionData = JangaFXPaths::environment(L"LOCALAPPDATA");
        if (!exceptionData.empty())
            JangaFXExceptions::initialize(std::filesystem::path(exceptionData) / L"JangaFXChinese" / L"EmberGen" / L"logs", self);
        const auto folder = std::filesystem::path(JangaFXPaths::moduleFilename(self)).parent_path();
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
        const bool lazyRequested = JangaFXOptions::enabled(L"JANGAFX_CHINESE_LAZY_ASCII", L"EMBERGEN_CHINESE_LAZY_GLYPHS");
        const auto verifiedLookup = EmberGenCompatibility::resolveLazyGlyph(image, moduleInfo.SizeOfImage, resolved[1]);
        const auto glyphBody = EmberGenCompatibility::resolveGlyphBuild(image, moduleInfo.SizeOfImage, verifiedLookup);
        const auto outlineAddresses = EmberGenCompatibility::resolveOutlineReuse(image, moduleInfo.SizeOfImage, glyphBody);
        const auto sizeAddresses = EmberGenCompatibility::resolvePixelSizeReuse(image, moduleInfo.SizeOfImage,
            verifiedLookup.function, compatibilityLog);
        if (!resolved[0] || !resolved[1]) {
            compatibilityLog << "core unavailable; no hooks installed\n";
            return fail(1);
        }
        shareReplacementFonts = JangaFXOptions::enabled(L"JANGAFX_CHINESE_SHARE_FONTS", L"EMBERGEN_CHINESE_SHARE_FONTS");
        batchRecentGlyphs = JangaFXOptions::enabled(L"JANGAFX_CHINESE_BATCH_GLYPHS");
        compatibilityLog << "shared_replacement_fonts=" << shareReplacementFonts << '\n';
        compatibilityLog << "batch_recent_glyphs=" << batchRecentGlyphs << '\n';
        const bool wrapAvailable = resolved[2] && resolved[3];
        const bool menuAvailable = resolved[4] && resolved[5] && resolved[6] && resolved[7];
        compatibilityLog << "core=1 wrap=" << wrapAvailable << " menu=" << menuAvailable << '\n';
        compatibilityLog.flush();
        const auto windows = JangaFXPaths::windowsDirectory();
        if (windows.empty()) return fail(7);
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
        {
            auto result = JangaFXDictionary::load(folder / L"translations", "EmberGen");
            compatibilityLog << "dictionaries_loaded=" << result.loaded
                             << " dictionaries_rejected=" << result.rejected << '\n';
            if (!result.directoryAvailable) return fail(9);
            auto& loaded = result.document;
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
        displayLookup.matching.options.enabled = JangaFXOptions::enabled(L"JANGAFX_CHINESE_FUZZY");
        displayLookup.initialize(exactDictionary, displayTemplates);
        compatibilityLog << "fuzzy_enabled=" << displayLookup.matching.options.enabled
                         << " matching_conflicts=" << displayLookup.matching.conflicts() << '\n';
        EmberGenChineseMenu::initialize(self, resolved[4], resolved[5], resolved[6], resolved[7]);
        original = reinterpret_cast<Convert>(const_cast<unsigned char*>(resolved[0]));
        originalFontInit = reinterpret_cast<FontInit>(const_cast<unsigned char*>(resolved[1]));
        originalWrap = reinterpret_cast<EmberGenChinese::WrapText>(const_cast<unsigned char*>(resolved[2]));
        measureText = reinterpret_cast<MeasureText>(const_cast<unsigned char*>(resolved[3]));
        HMODULE pinned = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                reinterpret_cast<LPCWSTR>(self), &pinned)) return fail(10);
        const LONG status = JangaFXHooks::install({JangaFXHooks::bind(original, hookConvert),
                                                 JangaFXHooks::bind(originalFontInit, hookFontInit)});
        if (status != NO_ERROR) return fail(4);
        const bool wrapInstalled = wrapAvailable &&
            JangaFXHooks::install({JangaFXHooks::bind(originalWrap, hookWrap)}) == NO_ERROR;
        const bool menuInstalled = menuAvailable &&
            JangaFXHooks::install({JangaFXHooks::bind(EmberGenChineseMenu::original, EmberGenChineseMenu::hook)}) == NO_ERROR;
        compatibilityLog << "wrap_hook=" << wrapInstalled << " menu_hook=" << menuInstalled << '\n';
        const auto parserAddress = EmberGenCompatibility::scanParser(image, moduleInfo.SizeOfImage, compatibilityLog);
        bool parserInstalled = false;
        if (parserAddress) {
            originalParseRichText = reinterpret_cast<ParseRichText>(const_cast<unsigned char*>(parserAddress));
            parserInstalled = JangaFXHooks::install({JangaFXHooks::bind(originalParseRichText, hookParseRichText)}) == NO_ERROR;
        }
        compatibilityLog << "rich_text_parser_hook=" << parserInstalled << '\n';
        // Optional transaction: failure leaves the working translation intact.
        bool glyphInstalled = false;
        if (verifiedLookup.function) {
            originalGlyph = reinterpret_cast<GlyphLookup>(const_cast<unsigned char*>(verifiedLookup.function));
            prefillCaller = lazyRequested ? verifiedLookup.caller : nullptr;
            glyphInstalled = JangaFXHooks::install({JangaFXHooks::bind(originalGlyph, hookGlyph)}) == NO_ERROR;
        }
        compatibilityLog << "glyph_cache=" << glyphInstalled << " lazy_ascii_requested=" << lazyRequested
                         << " lazy_ascii_prefill=" << (glyphInstalled && prefillCaller) << '\n';
        bool outlineInstalled = false;
        const bool outlineRequested = JangaFXOptions::enabled(L"JANGAFX_CHINESE_REUSE_OUTLINES", L"EMBERGEN_CHINESE_REUSE_OUTLINES");
        if (outlineRequested && outlineAddresses.load) {
            originalLoadOutline = reinterpret_cast<LoadOutline>(const_cast<unsigned char*>(outlineAddresses.load));
            renderOutline = reinterpret_cast<RenderOutline>(const_cast<unsigned char*>(outlineAddresses.render));
            outlineMeasureCaller = outlineAddresses.measureCaller;
            outlineRenderCaller = outlineAddresses.renderCaller;
            outlineInstalled = JangaFXHooks::install({JangaFXHooks::bind(originalLoadOutline, hookLoadOutline)}) == NO_ERROR;
        }
        compatibilityLog << "reuse_outlines_requested=" << outlineRequested << " reuse_outlines_hook=" << outlineInstalled << '\n';
        bool sizeInstalled = false;
        const bool sizeRequested = JangaFXOptions::enabled(L"JANGAFX_CHINESE_REUSE_PIXEL_SIZE", L"EMBERGEN_CHINESE_REUSE_PIXEL_SIZE");
        if (sizeRequested && sizeAddresses.set && outlineAddresses.load) {
            originalSetPixelSize = reinterpret_cast<SetPixelSize>(const_cast<unsigned char*>(sizeAddresses.set));
            sizeRequest = sizeAddresses.request;
            primarySizeCaller = sizeAddresses.primaryCaller;
            fallbackSizeCaller = sizeAddresses.fallbackCaller;
            sizeInstalled = JangaFXHooks::install({JangaFXHooks::bind(originalSetPixelSize, hookSetPixelSize)}) == NO_ERROR;
        }
        compatibilityLog << "reuse_pixel_size_requested=" << sizeRequested << " reuse_pixel_size_hook=" << sizeInstalled << '\n';
        if (outlineInstalled && JangaFXOptions::enabled(L"JANGAFX_CHINESE_SMALL_ATLAS")) {
            const auto pages = JangaFXCompatibility::resolveAtlasPages(image,moduleInfo.SizeOfImage,glyphBody,false);
            if (pages.build && pages.pack) {
                originalGlyphBuild = reinterpret_cast<GlyphBuild>(const_cast<unsigned char*>(pages.build));
                originalAtlasPack = reinterpret_cast<AtlasPack>(const_cast<unsigned char*>(pages.pack));
                atlasPagesInstalled = JangaFXHooks::install({JangaFXHooks::bind(originalGlyphBuild,hookGlyphBuild),
                    JangaFXHooks::bind(originalAtlasPack,hookAtlasPack)}) == NO_ERROR;
            }
        }
        compatibilityLog << "atlas_pages=" << atlasPagesInstalled << '\n';
#ifdef EMBERGEN_PROFILE_BUILD
        EmberGenProfile::glyphLookupAvailable = glyphInstalled;
        bool buildProfileInstalled = atlasPagesInstalled;
        if (!buildProfileInstalled && EmberGenProfile::enabled && glyphBody) {
            originalGlyphBuild = reinterpret_cast<GlyphBuild>(const_cast<unsigned char*>(glyphBody));
            buildProfileInstalled = JangaFXHooks::install({JangaFXHooks::bind(originalGlyphBuild, hookGlyphBuild)}) == NO_ERROR;
        }
        compatibilityLog << "glyph_build_profile=" << buildProfileInstalled << '\n';
        EmberGenProfile::glyphBuildAvailable = buildProfileInstalled;
#endif
        compatibilityLog.flush();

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
            << ",\"missing_glyphs\":" << missingGlyphs.load()
            << ",\"parser_translations\":" << parserTranslations.load() << ",\"translations\":{";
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

#include "../runtime/display_lookup.h"
#include <cassert>
#include <chrono>
#include <iostream>
#include <fstream>
#include <filesystem>
#include "../text/dictionary_parser.h"

int main(int argc, char** argv) {
    using namespace JangaFXMatching;
    // Real generated labels from IlluGen menus and inherited enum choices.
    {
        Catalog displayNames;
        const std::string parent = "来自父级", graph = "来自节点图";
        const std::string outside = "切换视口范围外红色标记";
        displayNames.add("From Parent", parent);
        displayNames.add("From Graph", graph);
        displayNames.add("Toggle Viewport Red Outside", outside);
        displayNames.finalize();
        assert(displayNames.equivalent("_From_parent").translation == &parent);
        assert(displayNames.equivalent("_From_graph").translation == &graph);
        assert(displayNames.equivalent("toggle-viewport-red_outside").translation == &outside);
        assert(displayNames.equivalent("Toggle Viewport Red Outside").translation == &outside);
    }
    const std::string chinese = "湍流强度", second = "另一译文";
    Catalog catalog;
    catalog.add("Turbulence Intensity", chinese);
    catalog.add("Minimum Turbulence Intensity 10", chinese);
    catalog.add("Enable Turbulence Simulation", chinese);
    catalog.finalize();
    assert(catalog.equivalent("  TURBULENCE\tIntensity\n").translation == &chinese);
    assert(catalog.equivalent("Ｔｕｒｂｕｌｅｎｃｅ　Ｉｎｔｅｎｓｉｔｙ").translation == &chinese);
    assert(catalog.equivalent("turbulence_intensity").translation == &chinese);
    assert(catalog.fuzzy("Turbulence Intensitty") == &chinese);
    assert(!catalog.fuzzy("Maximum Turbulence Intensity 10"));
    assert(!catalog.fuzzy("Minimum Turbulence Intensity 11"));
    assert(!catalog.fuzzy("Minimum Turbulence Intensity -10"));
    assert(!catalog.fuzzy("Disable Turbulence Simulation"));
    assert(!catalog.fuzzy("C:/Turbulence Intensity"));
    assert(!catalog.fuzzy("Turbulence Intensity %s"));
    Catalog boundary;
    boundary.add("abcdefghij", chinese); boundary.finalize();
    assert(!boundary.fuzzy("abcdefghiX")); // Exactly 90% is rejected.
    boundary.clear(); boundary.add("abcdefghijk", chinese); boundary.finalize();
    assert(boundary.fuzzy("abcdefghijX") == &chinese); // Strictly over 90%.
    catalog.options.enabled = false;
    assert(!catalog.fuzzy("Turbulence Intensitty"));
    assert(catalog.equivalent("Turbulence_Intensity").translation == &chinese);
    Catalog disabled;
    disabled.options.enabled = false;
    disabled.add("Turbulence Intensity", chinese);
    disabled.finalize();
    assert(disabled.equivalent("TURBULENCE_INTENSITY").translation == &chinese);
    assert(!disabled.fuzzy("Turbulence Intensitty"));
    assert(normalize("Straße\u00a0Σ") == "strasse σ");
    assert(normalize(std::string("bad\xc0\x80",5)).empty());
    Catalog conflicting;
    conflicting.add("Turbulence Intensity", chinese);
    conflicting.add("TURBULENCE INTENSITY", second);
    conflicting.add("Turbulence_Intensity", second);
    conflicting.add("Turbulence Intensity", chinese);
    conflicting.finalize();
    const auto ambiguous = conflicting.equivalent("turbulence intensity");
    assert(ambiguous.decided && !ambiguous.translation && conflicting.conflicts() == 2);
    assert(!conflicting.fuzzy("Turbulence Intensitty"));
    Catalog tied;
    tied.add("Turbulence Intensity A", chinese);
    tied.add("Turbulence Intensity B", second);
    tied.finalize();
    assert(!tied.fuzzy("Turbulence Intensity C"));
    EmberGenChinese::TranslationIndex index;
    index.emplace("Turbulence Intensity", &chinese);
    EmberGenChinese::DisplayTemplates templates;
    assert(templates.add("Frame: %d", "帧：%d")); templates.finish();
    JangaFXDisplay::Lookup lookup; lookup.initialize(index, templates);
    EmberGenChinese::TranslationCache cache;
    std::string generated;
    assert(lookup.find("Turbulence Intensitty", cache, generated).stable == &chinese);
    assert(lookup.find("Turbulence Intensitty", cache, generated).cached);
    auto dynamic = lookup.find("Frame: 123", cache, generated);
    assert(dynamic.translated && dynamic.text == "帧：123" && !dynamic.stable);
    assert(!lookup.stable("Frame: 123", cache)); // Retained native slices cannot use mutable cache/local strings.
    assert(!lookup.find("unrelated unknown text", cache, generated).translated);
    assert(lookup.find("unrelated unknown text", cache, generated).cached);
    // Generated display must survive a nested lookup evicting the same slot.
    generated.clear();
    dynamic = lookup.find("Frame: 123", cache, generated);
    assert(dynamic.cached && dynamic.text.data() == generated.data());
    std::string collision;
    for (unsigned i = 0; collision.empty(); ++i) {
        auto key = "different " + std::to_string(i);
        if (cache.slot(key) == cache.slot("Frame: 123")) collision = std::move(key);
    }
    cache.remember(collision, nullptr, nullptr);
    assert(dynamic.text == "帧：123");
    // Long mutable tips own their source, including untranslated misses.
    std::string longTip(800, 'a'); longTip += " help";
    cache.remember(longTip, &chinese, nullptr);
    assert(cache.find(longTip).cached && cache.find(longTip).stable == &chinese);
    longTip.back() = 'X';
    assert(!cache.find(longTip).cached);
    cache.remember(longTip, nullptr, nullptr);
    assert(cache.find(longTip).cached && !cache.find(longTip).translated);
    for (unsigned i = 0; i < 100; ++i) {
        std::string text(16380, 'a'); text += std::to_string(i);
        cache.remember(text, &chinese, nullptr);
        assert(cache.longStorageBytes() <= cache.maxLongBytes);
        assert(cache.find(text).cached && cache.find(text).stable == &chinese);
    }
    const std::string largeSource(300, 's'), largeGenerated(16000, 'z');
    cache.remember(largeSource, nullptr, &largeGenerated);
    assert(cache.find(largeSource).text == largeGenerated);
    assert(!lookup.stable(largeSource, cache));
    const std::string overLimit(16385, 'a');
    cache.remember(overLimit, &chinese, nullptr);
    assert(!cache.find(overLimit).cached);
    {
        // Model the old >256-byte path: every repeated untranslated tooltip
        // did equivalent matching, templates, then fuzzy matching again.
        const std::string tip = "The relative scale of the noise force. " + std::string(700, 'x');
        constexpr unsigned iterations = 20000;
        size_t unchanged = 0;
        const auto begin = std::chrono::steady_clock::now();
        for (unsigned i = 0; i < iterations; ++i) {
            auto equivalent = lookup.matching.equivalent(tip);
            if (!equivalent.decided && !templates.translate(tip, generated) && !lookup.matching.fuzzy(tip))
                ++unchanged;
        }
        const double uncached = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
        assert(unchanged == iterations);
        EmberGenChinese::TranslationCache tips;
        const auto cachedBegin = std::chrono::steady_clock::now();
        size_t cachedHits = 0;
        for (unsigned i = 0; i < iterations; ++i) {
            const auto result = lookup.find(tip, tips, generated);
            assert(!result.translated);
            cachedHits += result.cached ? 1 : 0;
        }
        assert(cachedHits == iterations - 1);
        const double cachedMs = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-cachedBegin).count();
        std::cout << "Long tooltip x20000: uncached=" << uncached << "ms cached=" << cachedMs
                  << "ms hits=" << cachedHits << " (lookup component only)\n";
    }
    size_t exact = 0, aliases = 0;
    assert(argc == 2);
    for (const auto* product : {"EmberGen", "GeoGen", "IlluGen", "LiquiGen"}) {
        cache = {};
        std::unordered_map<std::string, std::string> dictionary;
        for (const auto& file : std::filesystem::directory_iterator(argv[1])) {
            if (file.path().filename() != "dictionary_zh.json") continue;
            std::ifstream in(file.path(), std::ios::binary);
            std::string json((std::istreambuf_iterator<char>(in)), {});
            EmberGenChineseJson::DictionaryDocument doc;
            assert(EmberGenChineseJson::Parser(std::move(json)).parseDictionaryDocument(doc, product));
            for (auto& item : doc.translations) if (!item.second.empty()) dictionary.insert(std::move(item));
        }
        EmberGenChinese::TranslationIndex realIndex;
        for (const auto& item : dictionary) realIndex.emplace(item.first, &item.second);
        const auto initBegin = std::chrono::steady_clock::now();
        JangaFXDisplay::Lookup real; real.initialize(realIndex, templates);
        const double initMs = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-initBegin).count();
        assert(dictionary.size() >= 12000);
        for (const auto& item : dictionary) {
            const auto r = real.find(item.first, cache, generated);
            assert(r.translated && r.text == item.second); ++exact;
            // Case and separators are actual UI variations. Never invent a
            // different Chinese value when this key collides with another label.
            auto alias = normalize(item.first);
            const auto e = real.matching.equivalent(alias);
            if (e.decided && e.translation) { assert(*e.translation == item.second); ++aliases; }
        }
        // The same thread cache must be scoped to one immutable dictionary.
        cache = {};
        const auto start = std::chrono::steady_clock::now();
        size_t hits = 0;
        for (size_t i = 0; i < 100000; ++i)
            hits += real.find("Turbulence Intensitty", cache, generated).cached ? 1 : 0;
        assert(hits == 99999);
        const double ms = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        std::cout << product << ": keys=" << dictionary.size() << " startup index=" << initMs
                  << "ms cached lookup x100000=" << ms << "ms conflicts=" << real.matching.conflicts() << '\n';
        cache = {};
    }
    std::cout << "PASS: Houdini matching guards, ambiguity, cache lifetime; exact=" << exact << " aliases=" << aliases << '\n';
}

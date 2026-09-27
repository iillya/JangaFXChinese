#include "../../../shared/text/display_templates.h"
#include "../../../shared/text/dictionary_parser.h"
#include "../../../shared/text/wrapped_display.h"
#include "../../../shared/text/layout_cache.h"
#include "../../../shared/text/render_cache.h"
#include "../../../shared/text/outline_reuse.h"
#include "../../../shared/text/pixel_size_reuse.h"
#include <cassert>
#include "../../../shared/text/rich_display.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <chrono>
#include <list>

namespace {
void testPixelSizeReuse() {
    using namespace EmberGenChinese;
    std::array<unsigned char,0xa8> face{};
    std::array<unsigned char,0x40> active{};
    void* facePtr = face.data(); void* sizePtr = active.data();
    unsigned flags = 1; unsigned short units = 2048, ppem = 18;
    int32_t scale = 36864;
    std::memcpy(face.data()+8,&flags,4);
    std::memcpy(face.data()+0x68,&units,2);
    std::memcpy(face.data()+0x80,&sizePtr,sizeof(sizePtr));
    std::memcpy(active.data(),&facePtr,sizeof(facePtr));
    std::memcpy(active.data()+0x18,&ppem,2); std::memcpy(active.data()+0x1a,&ppem,2);
    std::memcpy(active.data()+0x1c,&scale,4); std::memcpy(active.data()+0x20,&scale,4);
    int primary = 0, fallback = 0, unrelated = 0;
    bool hit = false, allowed = true; unsigned calls = 0;
    auto run = [&](const void* caller, unsigned width=0, unsigned height=18) {
        return setPixelSize(face.data(),width,height,caller,&primary,&fallback,
            [&] { ++calls; return 7; },[&](void*) { return allowed; },&hit);
    };
    assert(run(&primary)==0 && hit && calls==0);
    assert(run(&fallback)==0 && hit && calls==0);
    assert(run(&unrelated)==7 && !hit && calls==1);
    assert(run(&primary,0,19)==7 && !hit); // A real size change reaches native code.
    assert(run(&primary,18,18)==0 && hit);
    assert(run(&primary,19,18)==7 && !hit);
    assert(run(&primary,0,0)==7 && !hit);
    assert(run(&primary,0,65536)==7 && !hit);
    allowed=false; assert(run(&primary)==7 && !hit); allowed=true;
    for (unsigned excluded : {0u,3u,257u,16385u,131073u}) {
        std::memcpy(face.data()+8,&excluded,4); assert(run(&primary)==7 && !hit);
    }
    std::memcpy(face.data()+8,&flags,4);
    scale=40000; std::memcpy(active.data()+0x20,&scale,4);
    assert(run(&primary)==7 && !hit); // Equal ppem is insufficient: nominal scale must also match.
    scale=36864; std::memcpy(active.data()+0x20,&scale,4);
    void* otherOwner=&unrelated; std::memcpy(active.data(),&otherOwner,sizeof(otherOwner));
    assert(run(&primary)==7 && !hit);
    assert(!sameNominalPixelSize(nullptr,0,18));
    std::cout << "PASS: pixel size reuse checks live size/scales; actual changes, fonts and unrelated calls preserve native behavior\n";
}
void testOutlineReuse() {
    using namespace EmberGenChinese;
    std::array<unsigned char, 0xa8> face{};
    std::array<unsigned char, 0x68> slot{};
    std::array<unsigned char, 8> stream{};
    const char font[] = "fixture";
    const char* data = font;
    void* slotAddress = slot.data(); void* streamAddress = stream.data();
    std::memcpy(face.data() + 0x78, &slotAddress, sizeof(slotAddress));
    std::memcpy(face.data() + 0xa0, &streamAddress, sizeof(streamAddress));
    std::memcpy(stream.data(), &data, sizeof(data));
    const unsigned index = 23, outline = 0x6f75746c;
    std::memcpy(slot.data() + 0x18, &index, 4);
    std::memcpy(slot.data() + 0x60, &outline, 4);
    OutlineReuse cache;
    int first = 0, second = 0, other = 0;
    unsigned loads = 0, renders = 0;
    int loadError = 0, renderError = 0;
    bool hit = false;
    auto invoke = [&](const void* caller, unsigned glyph = 23, int flags = 0) {
        return cache.get(face.data(), glyph, flags, caller, &first, &second,
            [&] { ++loads; return loadError; },
            [&](void* value) { assert(value == slot.data()); ++renders; return renderError; },
            [&](void* value) { return replacementOutlineFace(value, font, nullptr); }, &hit);
    };
    assert(invoke(&first) == 0 && loads == 1 && !hit);
    assert(invoke(&second, index, 0x100004) == 0 && loads == 1 && renders == 1 && hit);
    assert(invoke(&second, index, 0x100004) == 0 && loads == 2 && !hit); // Consume once.
    invoke(&first); invoke(&other); invoke(&second,index,0x100004);
    assert(loads == 5 && renders == 1 && !hit); // Intervening load cancels it.
    invoke(&first); invoke(&second,index+1,0x100004);
    assert(loads == 7 && renders == 1 && !hit);
    invoke(&first); invoke(&second,index,4);
    assert(loads == 9 && renders == 1 && !hit); // Exact host flag contract.
    loadError = 7; invoke(&first); loadError = 0; invoke(&second,index,0x100004);
    assert(loads == 11 && renders == 1 && !hit);
    renderError = 7; invoke(&first); invoke(&second,index,0x100004);
    assert(loads == 13 && renders == 2 && !hit); // Native load fallback on render error.
    renderError = 0;
    for (unsigned flags : {1u << 14,1u << 17}) {
        std::memcpy(face.data() + 8, &flags, 4);
        assert(!replacementOutlineFace(face.data(),font,nullptr));
        invoke(&first); invoke(&second,index,0x100004); assert(!hit);
    }
    const unsigned flags = 0; std::memcpy(face.data()+8,&flags,4);
    assert(!replacementOutlineFace(face.data(),"other font",nullptr));
    invoke(&first);
    const unsigned bitmap = 0x62697473; std::memcpy(slot.data()+0x60,&bitmap,4);
    invoke(&second,index,0x100004); assert(!hit);
    assert(!replacementOutlineFace(nullptr,font,nullptr));
    std::cout << "PASS: adjacent outline reuse; unrelated calls, flags, missing outlines, color fonts and native failures fall back\n";
}
void testRenderCaches() {
    using namespace EmberGenChinese;
    TranslationCache cache;
    std::string source = "Frame: 123", result = "帧：123";
    cache.remember(source, nullptr, &result);
    source.back() = '4'; result = "changed";
    assert(!cache.find(source).cached);
    assert(cache.find("Frame: 123").text == "帧：123");
    cache.remember("unknown", nullptr, nullptr);
    assert(cache.find("unknown").cached && !cache.find("unknown").translated);
    const std::string stable = "形状";
    cache.remember("Shape", &stable, nullptr);
    assert(cache.find("Shape").text == stable);
    std::string collision;
    for (unsigned i = 0; collision.empty(); ++i) {
        const auto candidate = std::to_string(i);
        if (TranslationCache::slot(candidate) == TranslationCache::slot("Shape")) collision = candidate;
    }
    cache.remember(collision, nullptr, nullptr);
    assert(!cache.find("Shape").cached); // Hash collisions must not translate another key.
    assert(!cache.find(std::string(257, 'x')).cached);
    assert(EmberGenChinese::TranslationCache::accepts(std::string(256, 'x')));
    const std::string tooLong(385, 'x');
    cache.remember("large generated", nullptr, &tooLong);
    assert(!cache.find("large generated").cached);

    ConversionGlyphCache glyphs;
    int fontA = 0, fontB = 0, first = 1, second = 2;
    unsigned calls = 0;
    auto native = [&]() -> void* { ++calls; return &first; };
    glyphs.get(&fontA, 65, native); glyphs.get(&fontA, 65, native);
    assert(calls == 2); // No cache outside conversion.
    {
        ConversionGlyphCache::Scope scope(glyphs);
        for (unsigned i = 0; i < 100; ++i) assert(glyphs.get(&fontA, 65, native) == &first);
        assert(calls == 3);
        assert(glyphs.get(&fontB, 65, native) == &first && calls == 4);
        {
            ConversionGlyphCache::Scope nested(glyphs);
            assert(glyphs.get(&fontA, 65, native) == &first && calls == 4);
        }
        glyphs.invalidate();
        assert(glyphs.get(&fontA, 65, [&]() -> void* { return &second; }) == &second);
        for (unsigned i = 0; i < 2; ++i)
            assert(!glyphs.get(&fontA, 66, [&]() -> void* { ++calls; return nullptr; }));
        assert(calls == 6);
    }
    {
        ConversionGlyphCache::Scope nextDraw(glyphs);
        assert(glyphs.get(&fontA, 65, native) == &first && calls == 7);
    }
    // A representative repeated-character workload: callback count is evidence
    // of avoided work, not a claimed change in real EmberGen frame rate.
    unsigned nativeCalls = 0;
    for (unsigned frame = 0; frame < 1000; ++frame) {
        ConversionGlyphCache::Scope scope(glyphs);
        for (int cp : {0x4f4d,0x7f6e,32,88,32,48,46,48,48,48,32,89,32,48,46,48,48,48,32,90,32,48,46,48,48,48})
            glyphs.get(&fontA, cp, [&]() -> void* { ++nativeCalls; return &first; });
    }
    assert(nativeCalls == 8000);
    std::cout << "PASS: owned translation keys/results, collisions, misses; glyph lifetime/nesting/font reset/null handling; repeated-label lookups 26000 -> " << nativeCalls << '\n';
}
void testDictionaryParser() {
    using namespace EmberGenChineseJson;
    DictionaryDocument document;
    const std::string valid = R"({"meta":{"nested":[true,false,null,1.25e2]},"translations":{"Shape":"形状","Help":"帮助\n说明","Emoji":"\ud83d\udd25"}})";
    Parser parser(valid);
    assert(parser.parseDictionaryDocument(document));
    assert(document.translations.at("Shape") == "形状");
    assert(document.translations.at("Help") == "帮助\n说明");
    assert(document.translations.at("Emoji") == "🔥");
    assert(parser.parseDictionaryDocument(document)); // Parser reuse resets its position.
    for (size_t end = 0; end < valid.size(); ++end)
        assert(!parseDictionaryDocument(valid.substr(0, end), document));
    assert(document.translations.at("Shape") == "形状"); // Failed reads are transactional.
    for (const auto bad : {
        R"({"translations":{"a":"x","a":"y"}})",
        R"({"translations":{},"translations":{}})",
        R"({"translations":{"a":null}})",
        R"({"translations":{"a":"\ud800"}})",
        R"({"translations":{"a":"\udc00"}})",
        R"({"translations":{},"n":01})",
        R"({"translations":{},"n":1e})",
        R"({"translations":{},})",
        R"({"translations":{}} trailing)"}) assert(!parseDictionaryDocument(bad, document));
    const std::string badUtf8 = std::string("{\"translations\":{\"a\":\"") + "\xc0\xaf" + "\"}}";
    assert(!parseDictionaryDocument(badUtf8, document));
    assert(parseDictionaryDocument("\xef\xbb\xbf" + valid, document));
    DictionaryDocument merged, incoming;
    assert(parseDictionaryDocument(R"({"templates":{"Frame: %d":"帧：%d"}})", incoming));
    mergeDictionaryDocument(merged, incoming);
    EmberGenChinese::DisplayTemplates dynamic;
    assert(dynamic.empty());
    for (const auto& item : merged.templates) assert(dynamic.add(item.first, item.second));
    dynamic.finish();
    std::string translated;
    assert(dynamic.translate("Frame: 42", translated) && translated == "帧：42");
    assert(parseDictionaryDocument(R"({"translations":{"Frame: %d":""}})", incoming));
    mergeDictionaryDocument(merged, incoming);
    assert(merged.templates.at("Frame: %d") == "帧：%d");
    assert(parseDictionaryDocument(R"({"translations":{"Frame: %d":"当前帧：%d"}})", incoming));
    mergeDictionaryDocument(merged, incoming);
    assert(merged.templates.empty() && merged.translations.at("Frame: %d") == "当前帧：%d");
    assert(parseDictionaryDocument(R"({"translations":{"Frame: %d":"帧：%d"},"templates":{"Frame: %d":"时间轴帧：%d"}})", incoming));
    mergeDictionaryDocument(merged, incoming);
    assert(merged.translations.at("Frame: %d") == "帧：%d" && merged.templates.at("Frame: %d") == "时间轴帧：%d");
    std::cout << "PASS: standalone templates, dynamic matching, empty overrides, deterministic cross-file precedence\n";
    std::cout << "PASS: JSON UTF-8/surrogates, truncation, duplicate keys, parser reuse and atomic failure\n";
}

float measuredWidth(std::string_view text) {
    float width = 0;
    for (unsigned char c : text) {
        if ((c & 0xc0) == 0x80) continue;
        width += c < 128 ? 8.0f : 16.0f;
    }
    return width;
}
void verifyText(const std::string& text) {
    using namespace EmberGenChinese;
    for (const int width : {32, 160, 317}) {
        const auto plan = planLines(text, width, measuredWidth);
        assert(plan.offsets.size() == plan.text.size() + 1);
        assert(plan.offsets.back() == text.size());
        size_t start = 0;
        while (start < plan.text.size()) {
            size_t end = plan.text.find('\n', start);
            if (end == std::string::npos) end = plan.text.size();
            assert(measuredWidth(std::string_view(plan.text).substr(start, end - start)) <= width);
            DisplayString fragment{plan.text.data() + start, static_cast<intptr_t>(end - start)};
            DisplayLines lines{&fragment, 1};
            assert(restoreLineSlices(&lines, plan, text));
            assert(std::string_view(fragment.data, static_cast<size_t>(fragment.size)) ==
                   std::string_view(plan.text).substr(start, end - start));
            start = end + 1;
        }
        std::string retained;
        for (size_t i = 0; i < plan.text.size(); ++i)
            if (plan.offsets[i + 1] != plan.offsets[i]) retained += plan.text[i];
        assert(retained == text); // No omitted characters, paragraphs or punctuation.
    }
}
void benchmarkGraphLayouts() {
    using namespace EmberGenChinese;
    std::vector<std::string> labels;
    for (int i = 0; i < 128; ++i) labels.push_back("节点说明：烟雾湍流与粒子速度 " + std::to_string(i));
    LayoutCache cache;
    size_t builds = 0, measurements = 0;
    const auto begin = std::chrono::steady_clock::now();
    for (uint32_t zoom = 0; zoom < 8; ++zoom)
        for (int frame = 0; frame < 16; ++frame)
            for (const auto& text : labels)
                cache.get(nullptr, 12 + zoom, 280, text, [&] {
                    ++builds;
                    return planLines(text, 280, [&](std::string_view value) {
                        ++measurements; return measuredWidth(value) * (0.6f + zoom * 0.02f);
                    });
                });
    assert(builds == 128 * 8);
    assert(measurements == builds); // Fitting labels require exactly one measurement on a miss.
    assert(cache.size() <= LayoutCache::maxEntries && cache.storageBytes() <= LayoutCache::maxBytes);
    const auto optimizedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now()-begin).count();
    // Previous cache model: 64-item sequential LRU. Replaying 128 labels evicts
    // every prior label even with an unchanged font. Measurements emulate the
    // previous prefix binary search for one fitting line (not host rendering).
    std::list<std::pair<uint32_t, const std::string*>> oldCache;
    size_t oldBuilds = 0, oldMeasurements = 0;
    for (uint32_t zoom = 0; zoom < 8; ++zoom)
        for (int frame = 0; frame < 16; ++frame)
            for (const auto& text : labels) {
                auto found = std::find(oldCache.begin(), oldCache.end(), std::make_pair(zoom, &text));
                if (found != oldCache.end()) { oldCache.splice(oldCache.begin(), oldCache, found); continue; }
                ++oldBuilds;
                std::vector<size_t> boundaries{0};
                for (size_t i = 1; i <= text.size(); ++i)
                    if (i == text.size() || (static_cast<unsigned char>(text[i]) & 0xc0) != 0x80) boundaries.push_back(i);
                size_t low = 1, high = boundaries.size() - 1;
                while (low <= high) {
                    const size_t middle = low + (high - low) / 2;
                    ++oldMeasurements;
                    if (std::floor(measuredWidth(std::string_view(text).substr(0, boundaries[middle])) * (0.6f + zoom * 0.02f)) <= 280)
                        low = middle + 1;
                    else high = middle - 1;
                }
                if (oldCache.size() == 64) oldCache.pop_back();
                oldCache.push_front({zoom, &text});
            }
    assert(oldBuilds == 128 * 8 * 16);
    std::cout << "PASS: synthetic graph replay (128 labels, 8 sizes, 16 frames/size): builds " << oldBuilds << " -> " << builds
              << "; measure calls " << oldMeasurements << " -> " << measurements << "; optimized ms=" << optimizedMs << '\n';
}
void testWrapped() {
    using namespace EmberGenChinese;
    const std::string shortTip = "关闭时忽略此形状。";
    const auto exactFit = planLines(shortTip, 162, [](std::string_view text) {
        return static_cast<float>(text.size() / 3) * 18.05f;
    });
    assert(exactFit.text == shortTip); // 162.45px fits a host-sized 162px box.
    const std::string sentence = "中文提示，换行正常。\n第二段测试。";
    const auto plan = planLines(sentence, 5, [](std::string_view text) {
        size_t count = 0;
        for (unsigned char c : text) if ((c & 0xc0) != 0x80) ++count;
        return static_cast<float>(count);
    });
    assert(plan.text == "中文提示，\n换行正常。\n第二段测\n试。");
    std::vector<DisplayString> fragments;
    size_t start = 0;
    while (start < plan.text.size()) {
        size_t end = plan.text.find('\n', start);
        if (end == std::string::npos) end = plan.text.size();
        fragments.push_back({plan.text.data() + start, static_cast<intptr_t>(end - start)});
        start = end + 1;
    }
    DisplayLines lines{fragments.data(), static_cast<intptr_t>(fragments.size())};
    assert(restoreLineSlices(&lines, plan, sentence));
    assert(std::string(lines.data[1].data, static_cast<size_t>(lines.data[1].size)) == "换行正常。");
    DisplayString foreign{"unrelated", 9};
    DisplayLines invalidLines{&foreign, 1};
    assert(!restoreLineSlices(&invalidLines, plan, sentence));
    assert(foreign.size == 9); // Reject before mutating host output.
    LayoutCache cache;
    int builds = 0;
    auto build = [&] { ++builds; return plan; };
    const auto begin = std::chrono::steady_clock::now();
    for (int i = 0; i < 100000; ++i) cache.get(nullptr, 18, 160, sentence, build);
    assert(builds == 1);
    cache.get(nullptr, 18, 200, sentence, build);
    cache.get(nullptr, 24, 200, sentence, build);
    assert(builds == 3); // Width and font-size changes invalidate a cached layout.
    for (int i = 0; i < 300; ++i) cache.get(nullptr, 24, 201 + i, sentence, build);
    assert(cache.size() == LayoutCache::maxEntries);
    assert(cache.storageBytes() <= LayoutCache::maxBytes);
    cache.get(&sentence, 24, 160, sentence, build);
    cache.invalidateFont(nullptr);
    assert(cache.size() == 1); // Creating one font must preserve another font's layouts.
    const auto previousBuilds = builds;
    cache.get(&sentence, 24, 160, sentence, build);
    assert(builds == previousBuilds);
    cache.clear();
    assert(cache.size() == 0);
    std::cout << "PASS: 100000 repeated layouts, one build; cache replay ms="
        << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now()-begin).count() << '\n';
}
}

void testRichDisplay() {
    using EmberGenChinese::DisplayString;
    alignas(16) unsigned char parser[0x50]{};
    const std::string english = "First paragraph.\nSecond paragraph.";
    const std::string chinese = "第一段。\n第二段。";
    const DisplayString source{english.data(), static_cast<intptr_t>(english.size())};
    std::memcpy(parser + 0x28, &source, sizeof(source));
    unsigned calls = 0;
    EmberGenChinese::parseTranslatedDisplay(parser, chinese, [&](void* local) {
        ++calls;
        auto bytes = static_cast<unsigned char*>(local);
        DisplayString input{};
        std::memcpy(&input, bytes + 0x28, sizeof(input));
        assert(std::string_view(input.data, static_cast<size_t>(input.size)) == chinese);
        const intptr_t cursor = input.size;
        const uint64_t style = 123;
        std::memcpy(bytes + 0x38, &cursor, sizeof(cursor));
        std::memcpy(bytes + 0x40, &style, sizeof(style));
    });
    DisplayString input{};
    intptr_t cursor = 0;
    uint64_t style = 0;
    std::memcpy(&input, parser + 0x28, sizeof(input));
    std::memcpy(&cursor, parser + 0x38, sizeof(cursor));
    std::memcpy(&style, parser + 0x40, sizeof(style));
    assert(calls == 1 && input.data == chinese.data() && cursor == input.size && style == 123);
    assert(english == "First paragraph.\nSecond paragraph.");
    std::cout << "PASS: rich display keeps input, cursor and styles consistent; source string unchanged\n";
}
int main(int argc, char** argv) {
    testPixelSizeReuse();
    testOutlineReuse();
    testRichDisplay();
    testRenderCaches();
    testDictionaryParser();
    testWrapped();
    benchmarkGraphLayouts();
    using EmberGenChinese::DisplayTemplates;
    DisplayTemplates matcher;
    assert(matcher.add("Frame: %d", "帧：%d"));
    assert(matcher.add("Yaw: %.3f", "偏航角：%.3f"));
    assert(!matcher.add("ID: %s", "编号：%s"));
    assert(!matcher.add("X: %f", "X：%f"));
    assert(matcher.add("Position: %.3f m, %.3f m, %.3f m", "位置：%.3f m, %.3f m, %.3f m"));
    assert(matcher.add("The project \"%v\" was unable to load.\n\nError: %v", "无法加载工程“%v”。\n\n错误：%v"));
    assert(!matcher.add("%s", "%s"));
    assert(!matcher.add("Frame: %d", "帧：%s"));
    assert(!matcher.add("Value: %s%s", "值：%s%s"));
    assert(!matcher.add("100% is the default", "默认值为 100%"));
    matcher.finish();
    std::string result;
    assert(matcher.translate("Frame: 123", result) && result == "帧：123");
    assert(!matcher.translate("Frame: abc", result));
    assert(matcher.translate("Yaw: -12.500", result) && result == "偏航角：-12.500");
    assert(!matcher.translate("Yaw: user text", result));
    assert(!matcher.translate("Frame: 1-2", result));
    assert(!EmberGenChinese::validCapture("1e+", 'f'));
    assert(EmberGenChinese::validCapture(" -1.2e+3 ", 'f'));
    assert(!EmberGenChinese::validCapture("0x", 'x'));
    assert(!EmberGenChinese::validCapture("89", 'o'));
    assert(!matcher.translate("prefix Frame: 123", result));
    assert(!matcher.translate("Frame: 123 trailing", result));
    assert(matcher.translate("Position: -1.250 m, 2.000 m, 0.125 m", result) && result == "位置：-1.250 m, 2.000 m, 0.125 m");
    assert(matcher.translate("The project \"测试.ember\" was unable to load.\n\nError: disk full", result));
    assert(result == "无法加载工程“测试.ember”。\n\n错误：disk full");
    assert(!matcher.translate(std::string(20000, 'a'), result));
    size_t total = 0, templates = 0;
    if (argc > 1) {
        for (const auto& item : std::filesystem::directory_iterator(argv[1])) {
            if (item.path().filename() != "dictionary_zh.json") continue;
            std::ifstream in(item.path(), std::ios::binary);
            std::string json((std::istreambuf_iterator<char>(in)), {});
            EmberGenChineseJson::DictionaryDocument parsed;
            assert(EmberGenChineseJson::Parser(std::move(json)).parseDictionaryDocument(parsed, "EmberGen"));
            total += parsed.translations.size();
            for (const auto* entries : {&parsed.translations, &parsed.templates}) for (const auto& pair : *entries) {
                verifyText(pair.second);
                DisplayTemplates single;
                if (!single.add(pair.first, pair.second)) continue;
                ++templates;
                single.finish();
                auto a = EmberGenChinese::splitPattern(pair.first);
                auto b = EmberGenChinese::splitPattern(pair.second);
                std::string input = a.literals[0], expected = b.literals[0];
                for (size_t i = 0; i < a.tokens.size(); ++i) {
                    const char kind = a.tokens[i].back();
                    const std::string value = kind == 's' || kind == 'q' || kind == 'v' ? "sample" : "123";
                    input += value + a.literals[i + 1];
                    expected += value + b.literals[i + 1];
                }
                if (!single.translate(input, result) || result != expected) {
                    std::cerr << "Template failed: " << pair.first << '\n';
                    return 1;
                }
            }
        }
    }
    assert(argc == 2 && total > 0 && templates >= 18);
    std::cout << "PASS: dictionary entries=" << total << ", dynamic templates=" << templates << '\n';
}

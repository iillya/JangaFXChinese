#include "../runtime/jui_hook.cpp"
#include <cassert>
#include <chrono>
#include <iostream>
#include <stdexcept>

namespace {
unsigned nativeCalls = 0;
bool throwNative = false;
std::string lastText;
std::array<unsigned char, 0x180> createdFont{};
unsigned fontCreations = 0;
unsigned char nativeInit(void*, const NativeString* path, const NativeString* name, intptr_t,
                         const NativeString*, void** output, void*) {
    ++fontCreations;
    assert(std::string_view(path->data, static_cast<size_t>(path->size)) ==
           EmberGenChinese::replacementFontKey(EmberGenChinese::ReplacementFont::Regular));
    assert(path->data == name->data && initializingReplacementFont);
    std::memcpy(createdFont.data()+0x28, path, sizeof(*path));
    std::memcpy(createdFont.data()+0x38, name, sizeof(*name));
    *output = createdFont.data();
    return 1;
}

void nativeConvert(void*, const NativeString* text, unsigned, void*) {
    ++nativeCalls;
    if (throwNative) throw std::runtime_error("native failure");
    lastText.assign(text->data, static_cast<size_t>(text->size));
}
void* nativeWidget(void* output, const NativeString* text, void*, void*) {
    nativeConvert(nullptr, text, 0, nullptr);
    return output;
}
void* nativeWrap(void* output, void*, const NativeString* text, int, void*, void*) {
    nativeConvert(nullptr, text, 0, nullptr);
    return output;
}
}

int main() {
    originalFontInit = nativeInit;
    regularFont.assign(4, 'x'); boldFont.assign(5, 'y');
    const NativeString originalPath{"Roboto-Medium.ttf",17}, originalName{"Roboto-Medium.ttf",17};
    const NativeString bytes{regularFont.data(), static_cast<intptr_t>(regularFont.size())};
    void* font = nullptr;
    assert(hookFontInit(nullptr, &originalPath, &originalName, 18, &bytes, &font, nullptr) == 1);
    NativeString storedPath{}, storedName{};
    std::memcpy(&storedPath, static_cast<unsigned char*>(font)+0x28, sizeof(storedPath));
    std::memcpy(&storedName, static_cast<unsigned char*>(font)+0x38, sizeof(storedName));
    assert(storedPath.data == originalPath.data && storedPath.size == originalPath.size);
    assert(storedName.data == originalName.data && storedName.size == originalName.size);
    // Replay the verified native outer cache's name comparison. A repeated
    // request must find this logical font, without invoking init again.
    assert(std::string_view(storedName.data, static_cast<size_t>(storedName.size)) ==
           std::string_view(originalName.data, static_cast<size_t>(originalName.size)));
    assert(fontCreations == 1 && !initializingReplacementFont);
    std::cout << "PASS: shared face key preserves native logical font lookup identity\n";
    originalConvert = nativeConvert;
    dictionary.emplace("Node", "节点");
    const auto entry = dictionary.find("Node");
    exactIndex.emplace(entry->first, &entry->second);
    displayLookup.initialize(exactIndex, templates);
    const NativeString source{"Node", 4};
    const auto started = std::chrono::steady_clock::now();
    for (unsigned i = 0; i < 100000; ++i)
        hookConvert(nullptr, &source, 0, nullptr);
    const auto elapsed = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - started).count();
    assert(nativeCalls == 100000 && lastText == "节点");
    JangaFXNativeMenu::enabled.store(false);
    hookConvert(nullptr, &source, 0, nullptr);
    assert(lastText == "Node");
    JangaFXNativeMenu::enabled.store(true);
    hookConvert(nullptr, &source, 0, nullptr);
    assert(lastText == "节点");

    originalTextWidget = nativeWidget;
    originalWrap = nativeWrap;
    for (bool chinese : {false, true}) {
        JangaFXNativeMenu::enabled.store(chinese);
        const auto expected = chinese ? "节点" : "Node";
        unsigned calls = nativeCalls;
        assert(hookTextWidget(&calls, &source, nullptr, nullptr) == &calls);
        assert(lastText == expected && nativeCalls == calls + 1);
        calls = nativeCalls;
        assert(hookWrap(&calls, nullptr, &source, 0, nullptr, nullptr) == &calls);
        assert(lastText == expected && nativeCalls == calls + 1);
    }
    std::cout << "PASS: language toggle gates convert, text widget and wrapped tooltip paths\n";

    nativeCalls = 0;
    throwNative = true;
    try {
        hookConvert(nullptr, &source, 0, nullptr);
        assert(false);
    } catch (const std::runtime_error&) {}
    assert(nativeCalls == 1);
    throwNative = false;
    hookConvert(nullptr, &source, 0, nullptr);
    assert(nativeCalls == 2 && lastText == "节点");
    std::cout << "PASS: 100000 cached translations, one native call per render; elapsed_ms="
              << elapsed << "\n";
    std::cout << "PASS: native exception is never rendered a second time\n";
}

#include "../runtime/jui_hook.cpp"
#include <cassert>
#include <chrono>
#include <iostream>
#include <stdexcept>

namespace {
unsigned nativeCalls = 0;
bool throwNative = false;
std::string lastText;

void nativeConvert(void*, const NativeString* text, unsigned, void*) {
    ++nativeCalls;
    if (throwNative) throw std::runtime_error("native failure");
    lastText.assign(text->data, static_cast<size_t>(text->size));
}
}

int main() {
    originalConvert = nativeConvert;
    dictionary.emplace("Node", "节点");
    const auto entry = dictionary.find("Node");
    exactIndex.emplace(entry->first, &entry->second);
    const NativeString source{"Node", 4};
    const auto started = std::chrono::steady_clock::now();
    for (unsigned i = 0; i < 100000; ++i)
        hookConvert(nullptr, &source, 0, nullptr);
    const auto elapsed = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - started).count();
    assert(nativeCalls == 100000 && lastText == "节点");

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

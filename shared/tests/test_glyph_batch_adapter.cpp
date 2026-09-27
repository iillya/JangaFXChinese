// Exercise the actual adapter callbacks with native registration/glyph stubs.
#ifdef TEST_EMBERGEN_ADAPTER
#include "../../EmberGen/source/core/hook.cpp"
using TestString = OdinString;
#else
#include "../runtime/jui_hook.cpp"
using TestString = NativeString;
#endif
#include <cassert>
#include <iostream>

namespace {
std::array<std::array<unsigned char,0x200>,8> nativeFonts{};
std::array<unsigned char,0x200> ownerA{}, ownerB{};
unsigned created = 0, warmed = 0;
bool cacheHit = false;
void* expectedContext = reinterpret_cast<void*>(1);
void* buildPaged(void* font,int index,int cp,void* context) {
    assert(index == 7 && cp == 0x5f62 && context == expectedContext);
    void* library = nullptr; std::memcpy(&library,font,sizeof(library));
    assert(JangaFXAtlas::read(library,0x48) == 1024 && JangaFXAtlas::read(library,0x50) == 1024);
    return font;
}
void* packPaged(void* page,int width,int height,void* context) {
    assert(width == 20 && height == 20 && context == expectedContext); return page;
}
void* previousFont = nullptr;
std::array<int,128> points{};
unsigned char initialize(void* renderer,const TestString*,const TestString*,intptr_t,
                         const TestString*,void** output,void*) {
    if (cacheHit) { *output = previousFont; return 1; }
    assert(created < nativeFonts.size());
    *output = nativeFonts[created++].data(); previousFont = *output;
#ifdef TEST_EMBERGEN_ADAPTER
    intptr_t count = 0; std::memcpy(&count,static_cast<unsigned char*>(renderer)+0xb0,sizeof(count));
    ++count; std::memcpy(static_cast<unsigned char*>(renderer)+0xb0,&count,sizeof(count));
#else
    (void)renderer;
#endif
    return 1;
}
void* lookup(void* font,int cp,void* context) {
    assert(context == expectedContext);
    if (initializingReplacementFont) { assert(warmed < points.size()); points[warmed++] = cp; }
    return font;
}
void* request(void* owner,int size) {
    const TestString path{"Roboto-Medium.ttf",17}, name{"Roboto-Medium.ttf",17};
#ifdef TEST_EMBERGEN_ADAPTER
    const TestString bytes{"embedded-original",17};
#else
    const TestString bytes{regularFont.data(),static_cast<intptr_t>(regularFont.size())};
#endif
    void* output = nullptr;
    assert(hookFontInit(owner,&path,&name,size,&bytes,&output,expectedContext) == 1);
    assert(!initializingReplacementFont && output);
    return output;
}
}
int main() {
    originalFontInit = initialize; originalGlyph = lookup;
    regularFont.assign(4,'r'); boldFont.assign(5,'b');
    JangaFXNativeMenu::enabled.store(true);
    const auto source = request(ownerA.data(),20);
    assert(warmed == 0);
    hookGlyph(source,0x5f62,expectedContext); hookGlyph(source,0x72b6,expectedContext); hookGlyph(source,'N',expectedContext);
    const auto target = request(ownerA.data(),21);
    assert(warmed == 3 && points[0] == 0x5f62 && points[1] == 0x72b6 && points[2] == 'N');
    hookGlyph(target,0x753b,expectedContext);
#ifdef TEST_EMBERGEN_ADAPTER
    cacheHit = true; request(ownerA.data(),21); cacheHit = false;
    assert(warmed == 3); // An ordinary native registry hit never warms again.
#endif
    request(ownerB.data(),21);
    assert(warmed == 3); // Owner isolation: no native renderer pointers cross over.
    JangaFXNativeMenu::enabled.store(false);
    request(ownerA.data(),22);
    assert(warmed == 3); // English mode avoids prewarming unused Chinese glyphs.
    JangaFXNativeMenu::enabled.store(true);
    batchRecentGlyphs = false;
    request(ownerA.data(),23);
    assert(warmed == 3);
    batchRecentGlyphs = true;
    originalGlyph = nullptr;
    request(ownerA.data(),24); // An unavailable optional glyph entry preserves initialization.
    assert(warmed == 3);
    std::cout << "PASS: actual adapter batches neighboring observed glyphs before draw, native context preserved, English/disabled/unavailable bypass\n";
    std::array<unsigned char,0x200> pageFont{},library{},page{};
    void* libraryPointer = library.data();
    std::memcpy(pageFont.data(),&libraryPointer,sizeof(libraryPointer));
    std::memcpy(page.data(),&libraryPointer,sizeof(libraryPointer));
    const float size = 20;
#ifdef TEST_EMBERGEN_ADAPTER
    std::memcpy(pageFont.data()+0xb0,&size,4);
#else
    std::memcpy(pageFont.data()+0xc0,&size,4);
#endif
    JangaFXAtlas::write(library.data(),0x48,4096); JangaFXAtlas::write(library.data(),0x50,4096);
    JangaFXAtlas::write(page.data(),0x10,1024); JangaFXAtlas::write(page.data(),0x14,1024);
    originalGlyphBuild = buildPaged; originalAtlasPack = packPaged; atlasPagesInstalled = true;
    assert(hookGlyphBuild(pageFont.data(),7,0x5f62,expectedContext) == pageFont.data());
    assert(JangaFXAtlas::read(library.data(),0x48) == 4096 && JangaFXAtlas::read(library.data(),0x50) == 4096);
    assert(hookAtlasPack(page.data(),20,20,expectedContext) == page.data());
    assert(!hookAtlasPack(page.data(),2048,20,expectedContext));
    std::cout << "PASS: actual adapter creates bounded native pages, restores library defaults and rejects over-wide existing shelves\n";
}

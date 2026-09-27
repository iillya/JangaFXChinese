#include "../text/atlas_pages.h"
#include "../runtime/atlas_resolver.h"
#include "../../EmberGen/source/compatibility/lazy_glyph.h"
#include <array>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <vector>

using Bytes = std::array<unsigned char,256>;
void* throwingBuilder(void* font) {
    const auto state = JangaFXAtlas::enter(font,0xc0);
    __try { RaiseException(0xe0424242,0,0,nullptr); return nullptr; }
    __finally { JangaFXAtlas::leave(state); }
}
bool caught(void* font) {
    __try { throwingBuilder(font); }
    __except (GetExceptionCode() == 0xe0424242 ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) { return true; }
    return false;
}
bool caughtDuringEntry(void* font) {
    __try { const auto state = JangaFXAtlas::enter(font,0xc0); JangaFXAtlas::leave(state); }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) { return true; }
    return false;
}
void setFont(Bytes& font,Bytes& library,float size) {
    void* pointer = library.data(); std::memcpy(font.data(),&pointer,sizeof(pointer));
    std::memcpy(font.data()+0xc0,&size,4);
}
int main() {
    Bytes library{},font{},page{},face{},slot{};
    JangaFXAtlas::write(library.data(),0x48,4096); JangaFXAtlas::write(library.data(),0x50,4096);
    setFont(font,library,20);
    auto state = JangaFXAtlas::enter(font.data(),0xc0);
    assert(state.resized && JangaFXAtlas::read(library.data(),0x48) == 1024);
    auto nested = JangaFXAtlas::enter(font.data(),0xc0);
    assert(!nested.resized); JangaFXAtlas::leave(nested);
    assert(JangaFXAtlas::activeLibrary == library.data());
    void* pointer = slot.data(); std::memcpy(face.data()+0x78,&pointer,sizeof(pointer));
    JangaFXAtlas::write(slot.data(),0x6c,1600); JangaFXAtlas::write(slot.data(),0x68,2050);
    JangaFXAtlas::rendered(face.data(),4,1); assert(JangaFXAtlas::read(library.data(),0x48) == 1024);
    JangaFXAtlas::rendered(face.data(),0,0); assert(JangaFXAtlas::read(library.data(),0x48) == 1024);
    JangaFXAtlas::rendered(face.data(),4,0);
    assert(JangaFXAtlas::read(library.data(),0x48) == 2048 && JangaFXAtlas::read(library.data(),0x50) == 4096);
    pointer = library.data(); std::memcpy(page.data(),&pointer,sizeof(pointer));
    JangaFXAtlas::write(page.data(),0x10,1024); JangaFXAtlas::write(page.data(),0x14,1024);
    assert(JangaFXAtlas::fits(page.data(),1023,1023));
    assert(!JangaFXAtlas::fits(page.data(),1024,16));
    assert(!JangaFXAtlas::fits(page.data(),16,1024));
    JangaFXAtlas::leave(state);
    assert(JangaFXAtlas::read(library.data(),0x48) == 4096 && JangaFXAtlas::read(library.data(),0x50) == 4096);
    assert(JangaFXAtlas::creationDepth == 0 && !JangaFXAtlas::activeLibrary);
    assert(caughtDuringEntry(nullptr));
    assert(JangaFXAtlas::creationDepth == 0 && !JangaFXAtlas::activeLibrary);
    Bytes invalidFont{};
    assert(caughtDuringEntry(invalidFont.data()));
    assert(JangaFXAtlas::creationDepth == 0 && !JangaFXAtlas::activeLibrary);
    state = JangaFXAtlas::enter(font.data(),0xc0);
    assert(caughtDuringEntry(nullptr));
    assert(JangaFXAtlas::creationDepth == 1 && JangaFXAtlas::activeLibrary == library.data());
    JangaFXAtlas::leave(state);
    assert(caught(font.data()));
    assert(JangaFXAtlas::read(library.data(),0x48) == 4096 && JangaFXAtlas::creationDepth == 0);
    for (float size : {0.f,5.f,97.f,1536.f}) {
        setFont(font,library,size); state = JangaFXAtlas::enter(font.data(),0xc0); assert(!state.resized); JangaFXAtlas::leave(state);
    }
    setFont(font,library,20);
    std::vector<std::thread> workers;
    for (int t=0;t<4;++t) workers.emplace_back([&] {
        for (int n=0;n<10000;++n) { const auto value=JangaFXAtlas::enter(font.data(),0xc0);
            assert(JangaFXAtlas::read(library.data(),0x48) == 1024); JangaFXAtlas::leave(value); }
    });
    for (auto& worker : workers) worker.join();
    assert(JangaFXAtlas::read(library.data(),0x48) == 4096);
    std::cout << "PASS: bounded native pages, oversized bitmap growth, shelf bounds, nested/SEH restoration, native-size fallback and shared-library concurrency\n";
    for (const auto* product : {L"EmberGen",L"GeoGen",L"IlluGen",L"LiquiGen"}) {
        const auto path = std::filesystem::path(L"C:/Program Files/JangaFX")/product/(std::wstring(product)+L".exe");
        std::ifstream stream(path,std::ios::binary); std::vector<unsigned char> file((std::istreambuf_iterator<char>(stream)),{});
        assert(file.size() > 64);
        auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(file.data());
        auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(file.data()+dos->e_lfanew);
        std::vector<unsigned char> image(nt->OptionalHeader.SizeOfImage);
        std::memcpy(image.data(),file.data(),nt->OptionalHeader.SizeOfHeaders);
        const auto* sections = IMAGE_FIRST_SECTION(nt);
        for (unsigned i=0;i<nt->FileHeader.NumberOfSections;++i) {
            const auto& s = sections[i]; std::memcpy(image.data()+s.VirtualAddress,file.data()+s.PointerToRawData,s.SizeOfRawData);
        }
        const bool modern = std::wstring(product) != L"EmberGen";
        const unsigned char* builder = nullptr;
        if (modern) {
            const auto converter = JangaFXCompatibility::scan(image.data(),image.size(),JangaFXProfile::profiles[0]).address;
            const auto fonts = JangaFXCompatibility::resolveFonts(image.data(),image.size(),converter);
            builder = JangaFXCompatibility::callTarget(image.data(),image.size(),fonts.lookup,156);
        } else {
            const auto initializer = EmberGenCompatibility::scanBody(image.data(),image.size(),EmberGenCompatibility::profiles[1],std::cout);
            builder = EmberGenCompatibility::resolveGlyphBuild(image.data(),image.size(),
                EmberGenCompatibility::resolveLazyGlyph(image.data(),image.size(),initializer));
        }
        const auto result = JangaFXCompatibility::resolveAtlasPages(image.data(),image.size(),builder,modern);
        assert(result.build && result.pack);
        const auto offset = result.pack-image.data();
        image[static_cast<size_t>(offset)+24] ^= 1;
        assert(!JangaFXCompatibility::resolveAtlasPages(image.data(),image.size(),builder,modern).pack);
        image[static_cast<size_t>(offset)+24] ^= 1;
        assert(!JangaFXCompatibility::resolveAtlasPages(image.data(),static_cast<size_t>(offset)+25,builder,modern).pack);
        std::wcout << L"PASS: " << product << L" complete atlas dependency chain; mutation/truncation rejected\n";
    }
}

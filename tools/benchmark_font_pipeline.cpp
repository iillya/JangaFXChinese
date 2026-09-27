// Diagnostic fixture only: run on the font caller's own thread in a test child.
// Measures native font creation and complete glyph lookup/build, not frame rate.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include <intrin.h>
#include <array>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>
#include "../shared/runtime/hook_transaction.h"
#include "../shared/runtime/windows_paths.h"
#include "../shared/runtime/font_resolver.h"
#include "../shared/text/outline_reuse.h"
#include "../shared/text/pixel_size_reuse.h"
#include "../shared/text/recent_glyphs.h"
#include "../shared/text/atlas_pages.h"
#include "../shared/runtime/atlas_resolver.h"
#include <bcrypt.h>
#pragma comment(lib,"bcrypt.lib")
#include "../EmberGen/source/compatibility/pixel_size_resolver.h"

extern "C" __declspec(dllexport) const char* EmberGenChineseProfileBuild() { return "font pipeline fixture"; }
namespace {
HMODULE self;
struct String { const char* data; intptr_t size; };
using FontInit = unsigned char (*)(void*, const String*, const String*, intptr_t, const String*, void**, void*);
using Glyph = void* (*)(void*, int, void*);
using Load = int (*)(void*, unsigned, int);
using Render = int (*)(void*, void*, unsigned);
using Size = int (*)(void*, unsigned, unsigned);
FontInit init;
Glyph glyph;
Load load;
Render render;
Size setSize;
using Build = void* (*)(void*,int,int,void*);
using Pack = void* (*)(void*,int,int,void*);
Build nativeBuild;
Pack nativePack;
bool smallPages = false;
void* hookBuild(void* font,int index,int cp,void* context) {
    if (!smallPages) return nativeBuild(font,index,cp,context);
#ifdef TEST_JUI_PIPELINE
    const auto state = JangaFXAtlas::enter(font,0xc0);
#else
    const auto state = JangaFXAtlas::enter(font,0xb0);
#endif
    __try { return nativeBuild(font,index,cp,context); }
    __finally { JangaFXAtlas::leave(state); }
}
void* hookPack(void* page,int width,int height,void* context) {
    return smallPages && !JangaFXAtlas::fits(page,width,height) ? nullptr : nativePack(page,width,height,context);
}
using Writer = uintptr_t (*)(void*,void*,void*,void*);
Writer writerEntry;
double now();
thread_local unsigned atlasWrites = 0;
thread_local uint64_t atlasBytes = 0;
thread_local double atlasWriteMs = 0;
uintptr_t hookWriter(void* device,void* texture,void* image,void* context) {
    const auto start = now();
    const auto result = writerEntry(device,texture,image,context);
    const auto* bytes = static_cast<const unsigned char*>(image);
    unsigned width = 0, height = 0; std::memcpy(&width,bytes,4); std::memcpy(&height,bytes+4,4);
    ++atlasWrites; atlasBytes += uint64_t(width) * height * 4; atlasWriteMs += now() - start;
    return result;
}
const void* prefill;
const void* measureCaller;
const void* renderCaller;
const void* sizeCallers[3]{};
const void* sizeRequest;
std::vector<char> chinese;
std::atomic<bool> started{false};
std::atomic<bool> complete{false};
using TexImage = void (WINAPI*)(unsigned,int,int,int,int,int,unsigned,unsigned,const void*);
using TexSub = void (WINAPI*)(unsigned,int,int,int,int,int,unsigned,unsigned,const void*);
using TextureSub = void (WINAPI*)(unsigned,int,int,int,int,int,unsigned,unsigned,const void*);
using GLProc = PROC (WINAPI*)(LPCSTR);
TexImage texImage;
TexSub texSub;
TextureSub textureSub;
GLProc glProc;
struct Upload { const char* operation; unsigned target; int x,y,width,height; unsigned format,type; const void* pixels; const void* caller; double ms; };
std::vector<Upload> uploads;
std::mutex uploadsMutex;
thread_local bool optimized = false, initializing = false, timing = false;
thread_local EmberGenChinese::OutlineReuse outlines;
thread_local double loadMs = 0, sizeMs = 0;
thread_local unsigned loads = 0, sizeRequests = 0, sizeHits = 0;
thread_local JangaFXText::RecentGlyphs recent;
double now() { LARGE_INTEGER v{}, f{}; QueryPerformanceCounter(&v); QueryPerformanceFrequency(&f); return double(v.QuadPart) * 1000 / double(f.QuadPart); }
void recordUpload(const Upload& value) { std::lock_guard<std::mutex> lock(uploadsMutex); if (uploads.size() < 10000) uploads.push_back(value); }
__declspec(noinline) void WINAPI hookTexImage(unsigned target,int level,int internal,int width,int height,int border,unsigned format,unsigned type,const void* pixels) {
    const auto start = now(); texImage(target,level,internal,width,height,border,format,type,pixels);
    recordUpload({"image",target,0,0,width,height,format,type,pixels,_ReturnAddress(),now()-start});
}
__declspec(noinline) void WINAPI hookTexSub(unsigned target,int level,int x,int y,int width,int height,unsigned format,unsigned type,const void* pixels) {
    const auto start = now(); texSub(target,level,x,y,width,height,format,type,pixels);
    recordUpload({"sub",target,x,y,width,height,format,type,pixels,_ReturnAddress(),now()-start});
}
__declspec(noinline) void WINAPI hookTextureSub(unsigned target,int level,int x,int y,int width,int height,unsigned format,unsigned type,const void* pixels) {
    const auto start = now(); textureSub(target,level,x,y,width,height,format,type,pixels);
    recordUpload({"dsa_sub",target,x,y,width,height,format,type,pixels,_ReturnAddress(),now()-start});
}
PROC WINAPI hookGLProc(LPCSTR name) {
    const auto result = glProc(name);
    if (!result || !name) return result;
    if (std::strcmp(name,"glTextureSubImage2D") == 0) { textureSub = reinterpret_cast<TextureSub>(result); return reinterpret_cast<PROC>(hookTextureSub); }
    // 1.1 calls may be retrieved from the ICD rather than opengl32 exports.
    if (std::strcmp(name,"glTexImage2D") == 0 && result != reinterpret_cast<PROC>(hookTexImage)) { texImage = reinterpret_cast<TexImage>(result); return reinterpret_cast<PROC>(hookTexImage); }
    if (std::strcmp(name,"glTexSubImage2D") == 0 && result != reinterpret_cast<PROC>(hookTexSub)) { texSub = reinterpret_cast<TexSub>(result); return reinterpret_cast<PROC>(hookTexSub); }
    return result;
}
__declspec(noinline) void* hookGlyph(void* font, int cp, void* context) {
    if (optimized && initializing && _ReturnAddress() == prefill && cp >= 32 && cp < 127) return nullptr;
    auto* result = glyph(font, cp, context);
    if (result && !initializing) recent.observed(font,cp);
    return result;
}
__declspec(noinline) int hookLoad(void* face, unsigned index, int flags) {
    const auto caller = _ReturnAddress();
    const auto start = timing ? now() : 0;
    const int result = optimized ? outlines.get(face,index,flags,caller,measureCaller,renderCaller,
        [&] { return load(face,index,flags); }, [&](void* slot) {
            void* library = nullptr; std::memcpy(&library,slot,sizeof(library)); return render(library,slot,0);
        }, [](void* f) { return EmberGenChinese::replacementOutlineFace(f,chinese.data(),nullptr); }) : load(face,index,flags);
    JangaFXAtlas::rendered(face,flags,result);
    if (timing) { loadMs += now() - start; ++loads; }
    return result;
}
__declspec(noinline) int hookSize(void* face, unsigned width, unsigned height) {
    const auto caller = _ReturnAddress();
    const bool known = caller == sizeCallers[0] || caller == sizeCallers[1] || caller == sizeCallers[2];
    const auto start = timing ? now() : 0;
    bool reused = false;
    const int result = optimized ? EmberGenChinese::setPixelSize(face,width,height,caller,known ? caller : nullptr,nullptr,
        [&] { return setSize(face,width,height); }, [](void* f) {
            return EmberGenChinese::replacementOutlineFace(f,chinese.data(),nullptr) && EmberGenChinese::usesSizeRequest(f,sizeRequest);
        }, &reused) : setSize(face,width,height);
    if (timing) { sizeMs += now() - start; ++sizeRequests; sizeHits += reused; }
    return result;
}
void signal(const wchar_t* kind) {
    wchar_t name[100]{}; swprintf_s(name,L"Local\\FontPipeline%s_%lu",kind,GetCurrentProcessId());
    if (HANDLE event = OpenEventW(EVENT_MODIFY_STATE,FALSE,name)) { SetEvent(event); CloseHandle(event); }
}
std::vector<unsigned char> glyphPixels(void* value) {
    const auto* g = static_cast<const unsigned char*>(value);
    const auto* atlas = *reinterpret_cast<const unsigned char* const*>(g+0x38);
    if (!atlas) throw std::runtime_error("atlas unavailable");
    int atlasWidth = 0, atlasHeight = 0; std::memcpy(&atlasWidth,atlas+0x10,4); std::memcpy(&atlasHeight,atlas+0x14,4);
    std::array<float,4> rect{}; std::memcpy(rect.data(),g+8,sizeof(rect));
    const int x = static_cast<int>(rect[0]), y = static_cast<int>(rect[1]);
    const int width = static_cast<int>(std::ceil(rect[2])), height = static_cast<int>(std::ceil(rect[3]));
    if (x < 0 || y < 0 || width < 0 || height < 0 || x+width > atlasWidth || y+height > atlasHeight) throw std::runtime_error("atlas rectangle");
    const auto* pixels = *reinterpret_cast<const unsigned char* const*>(atlas+0x20);
    if (!pixels) throw std::runtime_error("atlas pixels");
    std::vector<unsigned char> result(g+0x10,g+0x18); // Width/height metrics, exclude UV placement.
    result.insert(result.end(),g+0x28,g+0x34); // Bearings and horizontal advance.
    for (int row = 0; row < height; ++row) {
        const auto* begin = pixels + (size_t(y+row)*size_t(atlasWidth)+size_t(x))*4;
        result.insert(result.end(),begin,begin+size_t(width)*4);
    }
    return result;
}
std::string pixelDigest(const std::vector<unsigned char>& pixels) {
    static BCRYPT_ALG_HANDLE algorithm = [] { BCRYPT_ALG_HANDLE value = nullptr;
        if (BCryptOpenAlgorithmProvider(&value,BCRYPT_SHA256_ALGORITHM,nullptr,0) != 0) throw std::runtime_error("hash algorithm");
        return value; }();
    unsigned char digest[32]{};
    if (BCryptHash(algorithm,nullptr,0,const_cast<unsigned char*>(pixels.data()),static_cast<ULONG>(pixels.size()),digest,32) != 0)
        throw std::runtime_error("pixel hash");
    constexpr char hex[] = "0123456789abcdef"; std::string text;
    for (auto byte : digest) { text += hex[byte >> 4]; text += hex[byte & 15]; }
    return text;
}
unsigned char hookInit(void* renderer,const String* path,const String* name,intptr_t size,const String* bytes,void** output,void* context) {
    const auto result = init(renderer,path,name,size,bytes,output,context);
    if (!bytes || !bytes->data || bytes->size < 1000 || !output || !*output || !name || !name->data ||
        std::string_view(name->data,static_cast<size_t>(name->size)) != "Roboto-Medium.ttf" || started.exchange(true)) return result;
    try {
        const auto folder = std::filesystem::path(JangaFXPaths::moduleFilename(self)).parent_path();
        const auto* library = *reinterpret_cast<const unsigned char**>(*output);
        const auto* device = *reinterpret_cast<const unsigned char* const*>(library);
#ifdef TEST_JUI_PIPELINE
        constexpr size_t apiOffset = 0x10;
#else
        constexpr size_t apiOffset = 0x18;
#endif
        const auto* api = *reinterpret_cast<const unsigned char* const*>(device + apiOffset);
        const auto writer = *reinterpret_cast<const unsigned char* const*>(api + 0x30);
        std::ofstream(folder / L"writer-rva.txt") << std::hex << (writer - reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr))) << '\n';
        writerEntry = reinterpret_cast<Writer>(const_cast<unsigned char*>(writer));
        if (JangaFXHooks::install({JangaFXHooks::bind(writerEntry,hookWriter)}) != NO_ERROR) throw std::runtime_error("writer fixture");
#ifdef TEST_JUI_PIPELINE
        auto draw = reinterpret_cast<float(*)(void*,void*,const String*,uint64_t,uint32_t,void*)>(reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr)) + TEST_DRAW_RVA);
        auto convert = reinterpret_cast<void(*)(void*,const String*,unsigned,void*)>(const_cast<unsigned char*>(JangaFXCompatibility::scan(
            reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr)), reinterpret_cast<const IMAGE_NT_HEADERS64*>(
                reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr)) + reinterpret_cast<const IMAGE_DOS_HEADER*>(GetModuleHandleW(nullptr))->e_lfanew)->OptionalHeader.SizeOfImage,
                JangaFXProfile::profiles[0]).address));
#else
        auto draw = reinterpret_cast<float(*)(void*,void*,const String*,uint64_t,uint32_t,void*)>(reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr)) + 0xe1030);
#endif
        const wchar_t* labels[] = {L"形状：基础形状",L"力场：噪声",L"粒子发射器",L"模拟：体积",L"变换位置旋转",L"密度温度燃料",L"碰撞遮罩网格",L"速度重力方向",L"输出渲染材质",L"频率偏置随机"};
        std::vector<std::string> texts;
        for (const auto* label : labels) {
            std::string text;
            for (size_t i = 0; label[i]; ++i) { const auto cp = unsigned(label[i]); text += char(0xe0 | (cp >> 12)); text += char(0x80 | ((cp >> 6) & 63)); text += char(0x80 | (cp & 63)); }
            texts.push_back(text);
        }
        std::ofstream batches(folder / L"atlas-batches.csv");
        std::ofstream golden(folder / L"glyph-pixels.csv");
        golden << "group,size,codepoint,sha256\n";
        batches << "batched,size,total_ms,uploads,upload_bytes,writer_ms,seed_count\n";
        const std::array<const char*,2> batchNames{{"Pipeline:Unbatched","Pipeline:Batched"}};
        std::unordered_map<uint64_t,std::vector<unsigned char>> referencePixels;
        size_t comparedGlyphs = 0;
        optimized = true;
#ifdef TEST_JUI_PIPELINE
        // The command renderer retains staging data until submission. Keep this
        // fixture below 1 GiB instead of queuing many full-atlas cold uploads.
        constexpr std::array<intptr_t,1> batchSizes{{20}};
#else
        constexpr std::array<intptr_t,5> batchSizes{{12,16,20,24,32}};
#endif
        for (size_t batched = 0; batched < 2; ++batched) for (intptr_t fontSize : batchSizes) {
            const String id{batchNames[batched],static_cast<intptr_t>(std::strlen(batchNames[batched]))};
            const String fontBytes{chinese.data(),static_cast<intptr_t>(chinese.size())}; void* font = nullptr;
            const auto begin = now(); initializing = true; init(renderer,&id,&id,fontSize,&fontBytes,&font,context); initializing = false;
            if (!font) throw std::runtime_error("batch font");
            const auto seed = recent.registered(font,renderer,1,static_cast<unsigned>(fontSize));
            atlasWrites = 0; atlasBytes = 0; atlasWriteMs = 0;
            if (batched) for (size_t i = 0; i < seed.count; ++i) glyph(font,static_cast<int>(seed.points[i]),context);
            for (const auto& text : texts) {
                const String label{text.data(),static_cast<intptr_t>(text.size())};
#ifdef TEST_JUI_PIPELINE
                convert(font,&label,0,context);
                draw(const_cast<unsigned char*>(device),font,&label,0,0,context);
#else
                draw(const_cast<unsigned char*>(device),font,&label,0,0x1000000,context);
#endif
            }
            batches << batched << ',' << fontSize << ',' << now()-begin << ',' << atlasWrites << ',' << atlasBytes << ',' << atlasWriteMs << ',' << seed.count << '\n';
            for (const auto* label : labels) for (size_t i = 0; label[i]; ++i) {
                const uint64_t key = (uint64_t(fontSize) << 32) | unsigned(label[i]);
                auto sample = glyphPixels(glyph(font,label[i],context));
                if (!batched) golden << "labels," << fontSize << ',' << unsigned(label[i]) << ',' << pixelDigest(sample) << '\n';
                if (!batched) referencePixels.emplace(key,std::move(sample));
                else {
                    if (referencePixels.at(key) != sample) throw std::runtime_error("batched metrics/pixels changed");
                    ++comparedGlyphs;
                }
            }
        }
        batches.flush();
        std::ifstream pointsFile(folder / L"stress-points.bin",std::ios::binary);
        std::vector<uint32_t> points;
        uint32_t point = 0;
        while (pointsFile.read(reinterpret_cast<char*>(&point),4)) points.push_back(point);
        if (!points.empty()) {
            std::ofstream stress(folder / L"page-stress.csv");
            stress << "size,glyphs,pages,atlas_bytes,milliseconds\n";
            const String id{"Pipeline:PageStress",19};
            const String fontBytes{chinese.data(),static_cast<intptr_t>(chinese.size())};
            for (int fontSize : {6,12,24,48,96,1536}) {
                void* font = nullptr; initializing = true; init(renderer,&id,&id,fontSize,&fontBytes,&font,context); initializing = false;
                if (!font) throw std::runtime_error("stress font");
                std::unordered_map<const void*,uint64_t> pages;
                const auto begin = now(); size_t count = 0;
                for (uint32_t cp : points) {
                    if (fontSize == 1536 && count >= 2) break;
                    auto* g = static_cast<unsigned char*>(glyph(font,static_cast<int>(cp),context));
                    if (!g) throw std::runtime_error("stress glyph");
                    golden << "stress," << fontSize << ',' << cp << ',' << pixelDigest(glyphPixels(g)) << '\n';
                    const auto* page = *reinterpret_cast<const unsigned char* const*>(g+0x38);
                    if (page) pages[page] = uint64_t(JangaFXAtlas::read(page,0x10))*JangaFXAtlas::read(page,0x14)*4;
                    ++count;
                }
                uint64_t bytesCount = 0; for (const auto& p : pages) bytesCount += p.second;
                stress << fontSize << ',' << count << ',' << pages.size() << ',' << bytesCount << ',' << now()-begin << '\n';
            }
        }
        golden.flush();
        std::ofstream(folder / L"atlas-pixels.json") << "{\"compared\":" << comparedGlyphs << ",\"mismatches\":0}\n";
        std::ofstream report(folder / L"pipeline.csv");
        report << "mode,size,pass,font_ms,glyph_ms,load_ms,size_ms,load_calls,size_calls,size_hits,characters\n";
        constexpr std::array<unsigned,20> sizes{{8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,24,28,32,40,48}};
        // Equal codepoint counts, representative ASCII and Chinese node labels.
        constexpr char ascii[] = "Shape:PrimitiveForceNoiseSimulationParticlesTransformPositionRotationScaleVelocity";
        constexpr wchar_t cjk[] = L"形状基础形状力场噪声模拟粒子变换位置旋转缩放速度发射器碰撞遮罩体积密度燃料温度压力重力曲线网格属性输出颜色材质光照渲染图像贴图选择混合随机方向偏置频率八度层数时间动画";
        const std::array<const char*,3> ids{{"Pipeline:Original","Pipeline:YaHeiASCII","Pipeline:YaHeiCJK"}};
        for (size_t mode = 0; mode < ids.size(); ++mode) {
            optimized = mode != 0;
            const String id{ids[mode],static_cast<intptr_t>(std::strlen(ids[mode]))};
            const String fontBytes = optimized ? String{chinese.data(),static_cast<intptr_t>(chinese.size())} : *bytes;
            std::array<void*,sizes.size()> fonts{};
            for (size_t i = 0; i < sizes.size(); ++i) {
                initializing = true; timing = true; loadMs = sizeMs = 0; loads = sizeRequests = sizeHits = 0;
                const auto begin = now(); init(renderer,&id,&id,sizes[i],&fontBytes,&fonts[i],context); const auto elapsed = now() - begin;
                initializing = false; timing = false;
                if (!fonts[i]) throw std::runtime_error("font initialization failed");
                report << mode << ',' << sizes[i] << ",init," << elapsed << ",0," << loadMs << ',' << sizeMs << ',' << loads << ',' << sizeRequests << ',' << sizeHits << ",0\n";
            }
            for (unsigned pass = 0; pass < 2; ++pass) for (size_t i = 0; i < sizes.size(); ++i) {
                timing = true; loadMs = sizeMs = 0; loads = sizeRequests = sizeHits = 0;
                const auto begin = now(); unsigned count = 0;
                for (size_t j = 0; j < std::size(ascii) - 1; ++j) {
                    const int cp = mode == 2 ? static_cast<int>(cjk[j % (std::size(cjk) - 1)]) : static_cast<int>(ascii[j]);
                    if (!glyph(fonts[i],cp,context)) throw std::runtime_error("glyph lookup failed");
                    ++count;
                }
                const auto elapsed = now() - begin; timing = false;
                report << mode << ',' << sizes[i] << ',' << pass << ",0," << elapsed << ',' << loadMs << ',' << sizeMs << ',' << loads << ',' << sizeRequests << ',' << sizeHits << ',' << count << '\n';
            }
        }
        optimized = initializing = timing = false;
        report.flush(); complete.store(true);
    } catch (...) { optimized = initializing = timing = false; signal(L"Failed"); }
    return result;
}
DWORD WINAPI worker(void*) {
    try {
        auto image = reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr)); MODULEINFO module{};
        if (!K32GetModuleInformation(GetCurrentProcess(),reinterpret_cast<HMODULE>(image),&module,sizeof(module))) throw std::runtime_error("image");
#ifdef TEST_JUI_PIPELINE
        const auto converter = JangaFXCompatibility::scan(image,module.SizeOfImage,JangaFXProfile::profiles[0]).address;
        const auto addresses = JangaFXCompatibility::resolveFonts(image,module.SizeOfImage,converter);
        init = reinterpret_cast<FontInit>(const_cast<unsigned char*>(addresses.init)); glyph = reinterpret_cast<Glyph>(const_cast<unsigned char*>(addresses.lookup));
        load = reinterpret_cast<Load>(const_cast<unsigned char*>(addresses.load)); render = reinterpret_cast<Render>(const_cast<unsigned char*>(addresses.render));
        setSize = reinterpret_cast<Size>(const_cast<unsigned char*>(addresses.setSize)); sizeRequest = addresses.request;
        prefill = addresses.prefillCaller; measureCaller = addresses.measureCaller; renderCaller = addresses.renderCaller;
        std::copy(std::begin(addresses.sizeCallers),std::end(addresses.sizeCallers),std::begin(sizeCallers));
#else
        std::ostringstream diagnostics;
        const auto addresses = EmberGenCompatibility::scan(image,module.SizeOfImage,diagnostics);
        const auto lazy = EmberGenCompatibility::resolveLazyGlyph(image,module.SizeOfImage,addresses[1]);
        const auto builder = EmberGenCompatibility::resolveGlyphBuild(image,module.SizeOfImage,lazy);
        const auto outline = EmberGenCompatibility::resolveOutlineReuse(image,module.SizeOfImage,builder);
        const auto pixels = EmberGenCompatibility::resolvePixelSizeReuse(image,module.SizeOfImage,lazy.function,diagnostics);
        init = reinterpret_cast<FontInit>(const_cast<unsigned char*>(addresses[1])); glyph = reinterpret_cast<Glyph>(const_cast<unsigned char*>(lazy.function));
        load = reinterpret_cast<Load>(const_cast<unsigned char*>(outline.load)); render = reinterpret_cast<Render>(const_cast<unsigned char*>(outline.render));
        setSize = reinterpret_cast<Size>(const_cast<unsigned char*>(pixels.set)); sizeRequest = pixels.request;
        prefill = lazy.caller; measureCaller = outline.measureCaller; renderCaller = outline.renderCaller;
        sizeCallers[0] = pixels.primaryCaller; sizeCallers[1] = pixels.fallbackCaller;
#endif
        wchar_t pageOption[8]{};
        smallPages = GetEnvironmentVariableW(L"JANGAFX_TEST_SMALL_PAGES",pageOption,8) == 1 && pageOption[0] == L'1';
#ifdef TEST_JUI_PIPELINE
        const auto buildAddress = JangaFXCompatibility::callTarget(image,module.SizeOfImage,addresses.lookup,156);
        const auto pageAddresses = JangaFXCompatibility::resolveAtlasPages(image,module.SizeOfImage,buildAddress,true);
#else
        const auto buildAddress = builder;
        const auto pageAddresses = JangaFXCompatibility::resolveAtlasPages(image,module.SizeOfImage,buildAddress,false);
#endif
        nativeBuild = reinterpret_cast<Build>(const_cast<unsigned char*>(pageAddresses.build));
        nativePack = reinterpret_cast<Pack>(const_cast<unsigned char*>(pageAddresses.pack));
        if (!nativeBuild || !nativePack || JangaFXHooks::install({JangaFXHooks::bind(nativeBuild,hookBuild),JangaFXHooks::bind(nativePack,hookPack)}) != NO_ERROR)
            throw std::runtime_error("page fixture");
        if (!init || !glyph || !load || !render || !setSize || !sizeRequest || !prefill) throw std::runtime_error("profiles");
        std::ifstream font(std::filesystem::path(JangaFXPaths::windowsDirectory()) / L"Fonts/msyh.ttc",std::ios::binary);
        chinese.assign(std::istreambuf_iterator<char>(font),std::istreambuf_iterator<char>());
        if (chinese.empty() || JangaFXHooks::install({JangaFXHooks::bind(init,hookInit),JangaFXHooks::bind(glyph,hookGlyph),
            JangaFXHooks::bind(load,hookLoad),JangaFXHooks::bind(setSize,hookSize)}) != NO_ERROR) throw std::runtime_error("hooks");
        const auto gl = LoadLibraryW(L"opengl32.dll");
        glProc = reinterpret_cast<GLProc>(GetProcAddress(gl,"wglGetProcAddress"));
        texImage = reinterpret_cast<TexImage>(GetProcAddress(gl,"glTexImage2D"));
        texSub = reinterpret_cast<TexSub>(GetProcAddress(gl,"glTexSubImage2D"));
        if (!glProc || !texImage || !texSub || JangaFXHooks::install({JangaFXHooks::bind(glProc,hookGLProc),
            JangaFXHooks::bind(texImage,hookTexImage),JangaFXHooks::bind(texSub,hookTexSub)}) != NO_ERROR) throw std::runtime_error("gl hooks");
        signal(L"Ready");
        for (unsigned i = 0; i < 600 && !complete.load(); ++i) Sleep(50);
        if (!complete.load()) throw std::runtime_error("font benchmark timeout");
        Sleep(3000); // Own child only; observe deferred native atlas uploads.
        const auto folder = std::filesystem::path(JangaFXPaths::moduleFilename(self)).parent_path();
        std::ofstream report(folder / L"uploads.csv");
        report << "operation,target,x,y,width,height,format,type,pixels,caller_rva,ms\n";
        {
            std::lock_guard<std::mutex> lock(uploadsMutex);
            for (const auto& u : uploads) report << u.operation << ',' << u.target << ',' << u.x << ',' << u.y << ',' << u.width << ',' << u.height << ','
                << u.format << ',' << u.type << ',' << u.pixels << ',' << (reinterpret_cast<uintptr_t>(u.caller)-reinterpret_cast<uintptr_t>(image)) << ',' << u.ms << '\n';
        }
        report.flush(); signal(L"Done");
    } catch (...) { signal(L"Failed"); }
    return 0;
}
}
BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) { self = instance; DisableThreadLibraryCalls(instance); if (HANDLE thread = CreateThread(nullptr,0,worker,nullptr,0,nullptr)) CloseHandle(thread); }
    return TRUE;
}

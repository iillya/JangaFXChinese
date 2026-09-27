#include "../text/recent_glyphs.h"
#include <cassert>
#include <chrono>
#include <iostream>
#include <set>

using Cache = JangaFXText::RecentGlyphs;
namespace {
const void* pointer(size_t value) { return reinterpret_cast<const void*>(value); }
std::set<uint32_t> points(const Cache::Seed& seed) { return {seed.points.begin(),seed.points.begin()+seed.count}; }
}
int main() {
    Cache cache;
    const auto owner = pointer(1), otherOwner = pointer(2);
    const auto first = pointer(10), neighbor = pointer(11), bold = pointer(12);
    assert(cache.storageBytes() == 0);
    assert(cache.registered(first,owner,1,20).count == 0);
    assert(cache.storageBytes() > 0 && cache.storageBytes() < 64 * 1024);
    for (int cp : std::array<int,6>{{0x5f62,0x72b6,0x5f62,0x1f680,32,'N'}}) cache.observed(first,cp);
    cache.observed(first,0xd800); cache.observed(first,-1); cache.observed(first,0x110000); cache.observed(first,10);
    const auto seed = cache.registered(neighbor,owner,1,21);
    assert(points(seed) == std::set<uint32_t>({0x5f62,0x72b6,0x1f680,32,'N'}));
    assert(cache.registered(bold,owner,2,21).count == 0);
    assert(cache.registered(pointer(13),otherOwner,1,21).count == 0);
    assert(cache.registered(pointer(14),owner,1,60).count == 0);
    // Registrations are not actual use; inherited characters don't make a font active.
    cache.forgotten(first);
    assert(cache.registered(pointer(15),owner,1,21).count == 0);
    cache.observed(neighbor,0x753b);
    assert(cache.registered(pointer(16),owner,1,22).count == 6);

    Cache rolling;
    const auto tracked = pointer(20);
    rolling.registered(tracked,owner,1,16);
    for (uint32_t i = 0; i < 10000; ++i) rolling.observed(tracked,static_cast<int>(0x4e00 + i));
    auto last = rolling.registered(pointer(21),owner,1,17);
    assert(last.count == Cache::glyphLimit);
    const auto retained = points(last);
    for (uint32_t i = 10000 - Cache::glyphLimit; i < 10000; ++i) assert(retained.count(0x4e00+i) == 1);
    assert(retained.count(0x4e00) == 0);
    // Re-registering the same native address discards its old identity and text.
    rolling.registered(tracked,otherOwner,2,18);
    rolling.observed(tracked,'X');
    assert(points(rolling.registered(pointer(22),otherOwner,2,19)) == std::set<uint32_t>({'X'}));
    rolling.registered(tracked,otherOwner,2,100);
    rolling.observed(tracked,'Y');
    assert(rolling.registered(pointer(23),otherOwner,2,18).count == 0);

    Cache bounded;
    for (size_t i = 0; i < 1000; ++i) {
        bounded.registered(pointer(1000+i),owner,1,20);
        bounded.observed(pointer(1000+i),'A');
    }
    assert(bounded.storageBytes() == cache.storageBytes());
    Cache inactive;
    inactive.registered(first,owner,1,20); inactive.observed(first,0x5b57);
    inactive.registered(bold,owner,2,20);
    for (size_t i = 0; i <= Cache::activityLimit; ++i) inactive.observed(bold,'B');
    assert(inactive.registered(neighbor,owner,1,21).count == 0);
    const auto start = std::chrono::steady_clock::now();
    for (unsigned i = 0; i < 1000000; ++i) inactive.observed(bold,'B');
    const auto elapsed = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    std::cout << "PASS: observed neighboring size only, weight/owner isolation, Unicode, rolling bounds, stale/font-address retirement; one million repeated glyph observations " << elapsed << " ms\n";
}

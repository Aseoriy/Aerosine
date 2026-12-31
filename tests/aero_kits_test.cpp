// Aerosine - the outfit covers' hook (src/aero_filter_kits.cpp), the real code over a made-up game image: on an untouched
// kit lookup, in front of another mod's hook of it (ExtendedShops hooks it first), and with Kerosene's own hook for
// Passers-by's Clothes (SafetyHook, src/npcclothes/kit_hook.cpp), which has to go in first.
//
//   cl /std:c++17 /EHsc /MT /utf-8 /D_CRT_SECURE_NO_WARNINGS /Isrc /Isdk\vicehook\inc tests\aero_kits_test.cpp /link /FORCE:UNRESOLVED user32.lib
// (what the menu page needs isn't here, and isn't called)
#define NOMINMAX
#define VICEHOOK_BUILDING
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include "../src/aero_filter_kits.cpp"

static uint8_t* g_image;
void* getGameBase() { return g_image; }
namespace util {
std::string fmt(const char* f, ...) { char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return b; }
void log(const char*, ...) {}
std::wstring dataDir() { return L""; }
bool fileExists(const std::wstring&) { return false; }
}  // namespace util
static bool g_wantPassersBy = true, g_ready, g_failed;
namespace clothingRoom { bool passersBy() { return g_wantPassersBy; } }
namespace npcClothes { bool ready() { return g_ready; } bool failed() { return g_failed; } }
namespace aerofilter { bool enabled() { return true; } }

using namespace aerofilterkits;
static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) { ok ? ++g_pass : ++g_fail; if (!ok) printf("FAIL  %s\n", what); }

constexpr uint32_t kMapRva = 0x9000000, kTargetRva = 0x70000, kRelayRva = 0x71000, kFnRva = 0x72000;
constexpr uint32_t kSrc = 0x1111, kDst = 0x2222, kGone = 0x3333, kGoneDst = 0x4444;
static uintptr_t g_map;           // what [base] holds
static uintptr_t g_sawMap;        // the last lookup the game's own code got
static int g_otherCalls;          // lookups that went through the other mod

static uintptr_t gameTarget(uintptr_t map, uint64_t hash) {
    g_sawMap = map;
    return uint32_t(hash) == kGoneDst ? 0 : 0x10000 + uint32_t(hash);
}
static uintptr_t otherMod(uint64_t kind, uint64_t hash) {  // then the lookup's own work, as a trampoline does it
    ++g_otherCalls;
    return gameTarget(g_map + uintptr_t(uint8_t(kind)) * 48, hash);
}
static uint8_t* at(uint32_t rva, size_t n = 0x100) {
    return static_cast<uint8_t*>(VirtualAlloc(g_image + rva, n, MEM_COMMIT, PAGE_EXECUTE_READWRITE)), g_image + rva;
}
static void absJump(uint8_t* p, void* to) { p[0] = 0x48, p[1] = 0xB8, memcpy(p + 2, &to, 8), p[10] = 0xFF, p[11] = 0xE0; }
static void rel(uint8_t* p, uint8_t op, uint32_t from, uint32_t to) { const int32_t r = int32_t(to - from - 5); p[0] = op, memcpy(p + 1, &r, 4); }

static void freshLookup() {
    uint8_t* p = at(kLookupRva);
    memset(p, 0xCC, 0x40);
    memcpy(p, kHead, sizeof kHead);
    const int32_t r = int32_t(kMapRva - (kLookupRva + 17));
    memcpy(p + 13, &r, 4);
    rel(p + 17, 0xE9, kLookupRva + 17, kTargetRva);
    g_at = 0, g_stub = nullptr, g_patched = g_toHook = false, g_next = 0, g_state = 1, g_why.clear();
    g_otherCalls = 0;
}
static uintptr_t lookup(uint64_t kind, uint64_t hash) { return reinterpret_cast<Lookup>(g_image + kLookupRva)(kind, hash); }

static void covered(const char* name, int others) {
    g_mask.store(kNudity);
    setSlot(true);
    const std::string n = name;
    check(lookup(0, kSrc) == 0x10000 + kDst, (n + ": a flagged kit is swapped").c_str());
    check(lookup(0, 5) == 0x10005 && g_sawMap == g_map, (n + ": another kit is left alone").c_str());
    check(lookup(2, kSrc) == 0x10000 + kSrc && g_sawMap == g_map + 96, (n + ": another kind is left alone").c_str());
    check(lookup(0, kGone) == 0x10000 + kGone, (n + ": a replacement that isn't there falls back").c_str());
    g_mask.store(0);
    check(lookup(0, kSrc) == 0x10000 + kSrc, (n + ": no cover on, no swap").c_str());
    g_mask.store(kNudity);
    setSlot(false);
    check(lookup(0, kSrc) == 0x10000 + kSrc, (n + ": slot off, the game's own way").c_str());
    check(g_otherCalls == others, (n + ": the other mod gets every lookup").c_str());
}

int main() {
    g_image = static_cast<uint8_t*>(VirtualAlloc(nullptr, kImageSize, MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    g_base = reinterpret_cast<uintptr_t>(g_image);
    g_map = 0x500000;
    memcpy(at(kMapRva), &g_map, 8);
    absJump(at(kTargetRva), reinterpret_cast<void*>(&gameTarget));
    absJump(at(kRelayRva), reinterpret_cast<void*>(&otherMod));
    uint8_t* h = at(kHandlerRva);
    memset(h, 0x90, 0x80);
    rel(h + 8, 0xE8, kHandlerRva + 8, kFnRva);
    h[0x40] = 0x48, h[0x41] = 0xB9, memcpy(h + 0x42, &kGetKitCategory, 8);
    uint8_t* f = at(kFnRva);
    memset(f, 0x90, 0x40);
    rel(f + 4, 0xE8, kFnRva + 4, kLookupRva);
    static const Swap table[] = {{kSrc, kDst, kNudity}, {kGone, kGoneDst, kNudity}};
    g_count = 2;
    g_table.store(table);

    // the game's own lookup
    freshLookup();
    uint8_t before[32], now[32];
    memcpy(before, g_image + kLookupRva, 32);
    check(findLookup() && g_at == g_base + kLookupRva && !g_next, "untouched: found");
    check(install(), "untouched: hooked");
    covered("untouched", 0);
    uninstall();
    check(memcmp(before, g_image + kLookupRva, kLen) == 0, "untouched: its bytes are back");
    check(lookup(0, kSrc) == 0x10000 + kSrc, "untouched: works after");

    // another mod was there first
    freshLookup();
    rel(g_image + kLookupRva, 0xE9, kLookupRva, kRelayRva);
    memcpy(before, g_image + kLookupRva, 32);
    check(findLookup() && g_next == g_base + kRelayRva, "hooked: found, with the other mod's hook");
    check(install(), "hooked: covers in front");
    covered("hooked", 7);  // the 6 lookups, and the fallback's second
    uninstall();
    memcpy(now, g_image + kLookupRva, 32);
    check(memcmp(before, now, 32) == 0, "hooked: the other mod's jump is back");
    check(lookup(0, kSrc) == 0x10000 + kSrc && g_otherCalls == 8, "hooked: the other mod still works");

    // SafetyHook's jump: the instruction it cut in two is nops to its end
    freshLookup();
    rel(g_image + kLookupRva, 0xE9, kLookupRva, kRelayRva);
    g_image[kLookupRva + 5] = g_image[kLookupRva + 6] = 0x90;
    memcpy(before, g_image + kLookupRva, 32);
    check(findLookup() && g_next == g_base + kRelayRva, "nops: found, with the other hook");
    check(install(), "nops: covers in front");
    covered("nops", 7);
    uninstall();
    check(memcmp(before, g_image + kLookupRva, 32) == 0, "nops: the jump and its nops are back");
    // one nop only, or nops without a jump: not that
    g_image[kLookupRva + 6] = 0x40;
    uintptr_t b1, t1, n1;
    check(!isLookup(g_base + kLookupRva, &b1, &t1, &n1), "a single nop is turned down");
    freshLookup();
    g_image[kLookupRva + 5] = g_image[kLookupRva + 6] = 0x90;
    check(!isLookup(g_base + kLookupRva, &b1, &t1, &n1), "nops without a jump are turned down");

    // Passers-by's Clothes on: the covers wait for its hook, or for word that there won't be one
    freshLookup();
    g_tableState = 1;
    g_covers[0].mode = kAlways;
    tick(1);
    check(!g_at && !g_patched, "the covers wait for the passers-by's clothes");
    g_ready = true;
    tick(2);
    check(g_at && g_patched, "and go on once those are in");
    reset();
    freshLookup();
    g_ready = false, g_failed = true;
    tick(3);
    check(g_patched, "or once they couldn't be put in");
    reset();
    g_covers[0].mode = kOff;

    // it hooks between the search and the install
    freshLookup();
    check(findLookup() && !g_next, "late hook: found untouched");
    rel(g_image + kLookupRva, 0xE9, kLookupRva, kRelayRva);
    check(install() && g_next == g_base + kRelayRva, "late hook: goes in front of it");
    covered("late hook", 7);
    // and a third one over ours: left alone on the way out
    rel(g_image + kLookupRva, 0xE9, kLookupRva, kTargetRva);
    memcpy(before, g_image + kLookupRva, 32);
    uninstall();
    check(memcmp(before, g_image + kLookupRva, 32) == 0 && g_patched, "a later mod's jump isn't overwritten");

    // the function on the way to it is hooked too
    freshLookup();
    memset(f, 0x90, 0x40);
    check(findLookup() && g_at == g_base + kLookupRva, "found without the way through its caller");
    // code that isn't the lookup
    freshLookup();
    g_image[kLookupRva + 8] ^= 1;
    check(!findLookup() && g_state == -1, "other code is turned down");

    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}

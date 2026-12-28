// Kerosene - Heat through ViceHook's police fields (src/heat.cpp, #394), with the memory search as the backup: the real
// heat.cpp, its search thread too, against stand-ins for ViceHook's three calls and a police record in this program's memory.
//
//   cl /std:c++17 /EHsc /MT /utf-8 /D_CRT_SECURE_NO_WARNINGS /Isrc /Isdk\vicehook\inc tests\heat_fields_test.cpp
#define NOMINMAX
#define VICEHOOK_BUILDING  // getGameVersion is made here, not imported
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static HMODULE testModule(const wchar_t*) { return reinterpret_cast<HMODULE>(1); }
static FARPROC testProc(HMODULE, const char* name);
#define GetModuleHandleW testModule
#define GetProcAddress testProc
#include "../src/heat.cpp"
#undef GetModuleHandleW
#undef GetProcAddress

static std::vector<std::string> g_logs, g_notes;
static double g_time = 100;
static std::string vfmt(const char* f, va_list a) { char b[1024]; vsnprintf(b, sizeof b, f, a); return b; }
namespace util {
std::string fmt(const char* f, ...) { va_list a; va_start(a, f); auto s = vfmt(f, a); va_end(a); return s; }
void log(const char* f, ...) { va_list a; va_start(a, f); g_logs.push_back(vfmt(f, a)); va_end(a); }
void notify(const char* f, ...) { va_list a; va_start(a, f); g_notes.push_back(vfmt(f, a)); va_end(a); }
double now() { return g_time; }
bool onPluginUnload(void (*)()) { return true; }
}  // namespace util
namespace i18n { std::string tr(std::string_view s) { return std::string(s); } }
namespace instance { bool otherCopyOwns() { return false; } }
uint32_t getGameVersion() { return KEROSENE_GAME_BUILD; }

// ViceHook's fields. g_mode: -1 no such field, 0 unavailable, 1 working, 2 reads fail, 3 the clear fails, 4 the clear changes nothing.
static int g_mode = 1, g_tier = 0, g_look[3] = {1, 1, 1}, g_kept[3] = {};
static int lookIndex(const char* n) {
    static const char* const k[3] = {"police.known_look.appearance", "police.known_look.clothing", "police.known_look.vehicle"};
    for (int i = 0; i < 3; ++i) if (!strcmp(n, k[i])) return i;
    return -1;
}
static int fInfo(const char*, char* out, int cap) {
    snprintf(out, cap, g_mode < 0 ? "no game field of that name" : g_mode ? "an int" : "unavailable: not in this build");
    return g_mode < 0 ? -1 : g_mode ? 1 : 0;
}
static BOOL fGet(Entity, const char* n, double* v) {
    if (g_mode < 1 || g_mode == 2) return FALSE;
    const int i = lookIndex(n);
    *v = i < 0 ? g_tier : g_tier > 0 && g_look[i];
    return TRUE;
}
static BOOL fSet(Entity, const char* n, double v) {
    if (g_mode < 1) return FALSE;
    const int i = lookIndex(n);
    if (i < 0) {
        if (v != 0 || g_mode == 3) return FALSE;
        if (g_mode != 4) g_tier = 0;
        return TRUE;
    }
    if (v == 0) g_kept[i] |= g_look[i], g_look[i] = 0;       // hidden, and kept by ViceHook only
    else if (g_kept[i]) g_look[i] = 1, g_kept[i] = 0;
    return TRUE;
}
static FARPROC testProc(HMODULE, const char* name) {
    return !strcmp(name, "gameFieldInfo") ? reinterpret_cast<FARPROC>(&fInfo) : !strcmp(name, "gameFieldGet") ? reinterpret_cast<FARPROC>(&fGet)
         : !strcmp(name, "gameFieldSet") ? reinterpret_cast<FARPROC>(&fSet) : nullptr;
}

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) { ok ? ++g_pass : ++g_fail; if (!ok) printf("FAIL  %s\n", what); }
static bool has(const std::vector<std::string>& v, const char* s) { for (auto& l : v) if (l.find(s) != std::string::npos) return true; return false; }
static void frames(int n) { while (n--) g_time += 1 / 60.0, heat::tick(g_time); }
static void settle() {  // until every request is answered (a search takes its own time on its thread)
    for (int i = 0; i < 6000 && (i < 3 || heat::busy()); ++i) frames(1), Sleep(1);
}
static void fresh() { g_logs.clear(), g_notes.clear(); }
static void heatOn(int tier) { g_mode = 1, g_tier = tier; for (int i = 0; i < 3; ++i) g_look[i] = 1, g_kept[i] = 0; }

static uint8_t* g_rec;
static uint32_t& at(size_t off) { return *reinterpret_cast<uint32_t*>(g_rec + off); }
static void record() {  // a police record of heat level 3
    memset(g_rec, 0, 0xD8);
    at(0) = 1, at(4) = 1, at(0xC0) = 6, at(0xC4) = 6, at(0xD0) = 0x79899614, at(0xD4) = 0x6B1418B5;
    at(0x10) = 0xAAAA0001, at(0x30) = 0xBBBB0001, at(0x70) = 0xCCCC0001;
}

int main() {
    uint8_t* mem = nullptr;  // below 8 GB, where the search looks
    for (uintptr_t a = 0x100000000ull; !mem && a < 0x1C0000000ull; a += 0x1000000)
        mem = static_cast<uint8_t*>(VirtualAlloc(reinterpret_cast<void*>(a), 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!mem) return printf("no memory below 8 GB\n"), 1;
    g_rec = mem + 0x1000;

    record(), heatOn(3), fresh();
    check(heat::levelText() == "3", "the Heat row reads the field");
    heat::clearHeat(), settle();
    check(g_tier == 0 && has(g_notes, "Heat cleared (1 police record, heat level 3)"), "Clear Heat clears through the field");
    check(!has(g_logs, "searched") && at(0xD0) == 0x79899614, "with no memory search, and nothing written in memory");
    check(heat::levelText() == "-", "the Heat row is empty after it");
    fresh(), heat::clearHeat(), settle();
    check(has(g_notes, "No heat to clear") && !has(g_logs, "searched"), "no heat: said so, no search");

    // Clear Wanted Level: the heat starts a moment after the stars go
    fresh();
    int got = -1, early = 0;
    heat::clearAsync([&](int n, int, bool final) { if (final) got = n; else ++early; }, 1);
    frames(5);
    heatOn(5), settle();
    check(early == 1 && got == 1 && g_tier == 0 && !has(g_logs, "searched"), "Clear Wanted Level: a heat that starts late is cleared too, no search");

    heatOn(4), fresh();
    heat::clearIdentification(), settle();
    check(!g_look[0] && !g_look[1] && !g_look[2] && g_tier == 4 && !has(g_logs, "searched"), "Clear Identification hides the three looks, the heat goes on");
    *heat::carIcon() = true, heat::iconsChanged(), settle();
    check(!g_look[0] && !g_look[1] && g_look[2], "Vehicle Icon on: only the vehicle given back");
    g_tier = 0, frames(120);
    check(*heat::faceIcon() && *heat::outfitIcon() && *heat::carIcon(), "the heat over by itself: every switch back on");

    // Cops Forget: one look hidden, nothing said, no search; with no heat nothing happens
    heatOn(3), fresh();
    check(heat::hideKnown(true, false, false) && !g_look[0] && g_look[1] && g_look[2] && g_tier == 3, "Cops Forget hides the appearance only");
    check(g_notes.empty() && !has(g_logs, "searched"), "and says nothing itself, no search");
    g_tier = 0, frames(120);
    check(*heat::faceIcon() && !heat::hideKnown(true, true, true) && *heat::faceIcon(), "no heat: the switches stay on");

    // a read fails, the backup search finds the record, then the reads work again: ViceHook gives back what it hid
    record(), heatOn(3), fresh();
    heat::clearIdentification(), settle();
    g_mode = 2, *heat::outfitIcon() = true, heat::iconsChanged(), settle();
    check(has(g_logs, "path = memory search: searched") && has(g_logs, "1 police record(s)"), "a failed read: the search runs and finds the record");
    check(g_look[1] && !g_look[0], "the clothing given back through the fields");
    g_mode = 1, *heat::faceIcon() = true, heat::iconsChanged(), settle();
    check(g_look[0] == 1, "the next switch goes through the fields too, though the record is known");
    fresh(), heat::clearHeat(), settle();
    check(g_tier == 0 && at(0xD0) == 0, "Clear Heat clears both");
    frames(120);

    const struct { int mode; const char* why; const char* said; } back[] = {
        {-1, "not usable: no game field of that name", "Heat cleared (1 police record, heat level 3)"},
        {0, "not usable: unavailable:", "Heat cleared (1 police record, heat level 3)"},
        {2, "gameFieldGet police.heat_tier failed", "Heat cleared (1 police record, heat level 3)"},
        {3, "gameFieldSet police.heat_tier = 0 failed", "still reports heat level 3"},
        {4, "tier 3 after the game's own clear", "still reports heat level 3"}};
    for (const auto& b : back) {
        record(), heatOn(3), g_mode = b.mode, fresh();
        heat::clearHeat(), settle();
        check(has(g_logs, b.why) && has(g_logs, "path = memory search: searched") && at(0xD0) == 0 && has(g_notes, b.said),
              util::fmt("the backup search, fields mode %d", b.mode).c_str());
        g_mode = 1, g_tier = 0, frames(120);
    }
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail != 0;
}

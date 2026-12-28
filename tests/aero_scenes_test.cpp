// Aerosine - finding the anim scene methods (src/aero_scenes.cpp), the real search over made-up game images.
//
//   cl /std:c++17 /EHsc /MT /utf-8 /D_CRT_SECURE_NO_WARNINGS /Isrc /Isdk\vicehook\inc tests\aero_scenes_test.cpp /link /FORCE:UNRESOLVED user32.lib
// (what the menu page needs isn't here, and isn't called)
#define NOMINMAX
#define VICEHOOK_BUILDING
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include "../src/aero_scenes.cpp"

constexpr uint32_t kSize = 0x80000, kText = 0x1000;
alignas(16) static uint8_t g_image[kSize];
void* getGameBase() { return g_image; }
namespace util {
std::string fmt(const char* f, ...) { char b[2048]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return b; }
void log(const char*, ...) {}
}  // namespace util

using namespace aeroscenes;
static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) { ok ? ++g_pass : ++g_fail; if (!ok) printf("FAIL  %s\n", what); }

constexpr uint32_t kHandler = 0x20000, kCold = 0x40000, kStub = 0x30000, kSetup = 0x50000, kMethods = 0x60000;
static void put32(uint32_t at, uint32_t v) { memcpy(g_image + at, &v, 4); }
static void rel(uint32_t at, uint8_t op, uint32_t to) { g_image[at] = op, put32(at + 1, to - at - 5); }

// between: the instruction between cmp and js; cold: the id's block set apart from the handler; setup: bind the methods
static void image(bool between, bool cold, bool setup) {
    memset(g_image, 0xCC, kSize);
    memset(g_image, 0, kText);
    put32(0x3C, 0x80);
    put32(0x80, 0x00004550);
    g_image[0x86] = 1;                                   // one section
    g_image[0x80 + 4 + 16] = 0xF0;                       // the optional header's size
    IMAGE_SECTION_HEADER sh = {};
    sh.VirtualAddress = kText, sh.Misc.VirtualSize = kSize - kText, sh.Characteristics = IMAGE_SCN_MEM_EXECUTE;
    memcpy(g_image + 0x80 + 4 + sizeof(IMAGE_FILE_HEADER) + 0xF0, &sh, sizeof sh);

    uint32_t p = kHandler;
    static const uint8_t cmp[4] = {0x83, 0x79, 0x10, 0x00}, mov[3] = {0x48, 0x89, 0xCE};
    memcpy(g_image + p, cmp, 4), p += 4;
    if (between) memcpy(g_image + p, mov, 3), p += 3;
    const uint32_t block = cold ? kCold : kHandler + 0x60;
    g_image[p] = 0x0F, g_image[p + 1] = 0x88, put32(p + 2, block - p - 6);
    rel(kHandler + 0x30, 0xE8, kStub);
    rel(kStub, 0xE9, kStub + 0x10);                      // a thunk
    rel(kStub + 0x20, 0xE8, kSetup);
    g_image[block + 3] = 0x48, g_image[block + 4] = 0xB9, memcpy(g_image + block + 5, &kCreateAnimScene, 8);
    if (setup)
        for (int i = 0; i < kMethodCount; ++i) {
            const uint32_t s = kSetup + 0x10 + i * 0x80, m = kMethods + i * 0x200;
            g_image[s] = 0xBA, put32(s + 1, joaatExact(kMethodNames[i]));
            g_image[s + 0x40] = 0x48, g_image[s + 0x41] = 0x8D, g_image[s + 0x42] = 0x0D, put32(s + 0x43, m - s - 0x47);
            static const uint8_t handle[4] = {0x48, 0x8B, 0x48, 0x10};
            memcpy(g_image + m + 0x63, handle, 4);
        }
}
static bool runSearch() {
    g_secs.clear(), g_idHits.clear(), g_find = 0, g_secIdx = 0, g_cur = 0, g_why.clear();
    memset(g_methods, 0, sizeof g_methods);
    for (int i = 0; i < 100 && (g_find == 0 || g_find == 1); ++i) findStep();
    if (g_find != 2) return false;
    for (int i = 0; i < kMethodCount; ++i)
        if (g_methods[i] != reinterpret_cast<uintptr_t>(g_image) + kMethods + i * 0x200) return false;
    return true;
}

int main() {
    image(true, false, true);
    check(runSearch(), "1.0.2.1's shape: an instruction between cmp and js");
    memset(g_image + kHandler, 0x90, 14);
    check(runSearch(), "the handler's first bytes changed by a hook");
    image(false, false, true);
    check(runSearch(), "js right after cmp");
    image(false, true, true);
    check(runSearch(), "the id's block set apart from the handler");
    image(true, false, false);
    check(!runSearch() && g_find == -1, "no setup: not available");
    image(true, false, true);
    memset(g_image + kHandler + 0x60, 0x90, 16);
    check(!runSearch() && g_find == -1, "no id: not available");
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}

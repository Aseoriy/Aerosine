// Aerosine - what the police know and Auto-Forget (src/aero_law.cpp), the real code over stand-ins for the game's functions:
// jumps at their addresses in a made-up image, and descriptions in this program's memory.
//
//   cl /std:c++17 /EHsc /MT /utf-8 /D_CRT_SECURE_NO_WARNINGS /Isrc /Isdk\vicehook\inc tests\aero_police_test.cpp /link /FORCE:UNRESOLVED user32.lib
// (what the menu page needs isn't here, and isn't called)
#define NOMINMAX
#define VICEHOOK_BUILDING
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include "../src/aero_law.cpp"

namespace util {
std::string fmt(const char* f, ...) { char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return b; }
void log(const char*, ...) {}
void notify(const char*, ...) {}
double now() { return 0; }
}  // namespace util
static int g_iconOutfit = 0, g_iconCar = 0;
namespace heat { bool hideKnown(bool, bool outfit, bool car) { g_iconOutfit += outfit, g_iconCar += car; return true; } }
namespace game { bool exists(const Entity&) { return true; } Ped me() { return {}; } }

using namespace aerolaw;
struct alignas(16) Person { uint8_t raw[0x80] = {}; uint32_t& at(uintptr_t o) { return *reinterpret_cast<uint32_t*>(raw + o); } };
static Person g_now, g_known[3];
struct alignas(16) Car { uint8_t raw[0x48] = {}; float match = 0; };
static Car g_cars[3];
alignas(16) static uint8_t g_entity[0x100];
static uint8_t* g_record;

static uintptr_t fakeResolve(const void*) { return uintptr_t(g_entity); }
static uintptr_t fakeRecord(uint32_t id) { return id == 77 ? uintptr_t(g_record) : 0; }
static uintptr_t fakePerson(uintptr_t, uint32_t, float* m, uint32_t, uint8_t, uint8_t) {
    for (Person& p : g_known) if (p.raw[0x5E] == 1) return *m = 0.5f, uintptr_t(p.raw);
    return 0;
}
static uintptr_t fakeCar(uintptr_t, uint32_t, float* m, uint32_t, uint8_t, uint8_t) {
    Car* top = nullptr;
    for (Car& c : g_cars) if ((c.raw[0x40] & 1) && (!top || c.match > top->match)) top = &c;
    return top ? (*m = top->match, uintptr_t(top->raw)) : 0;
}
static void fakeDescribe(uint8_t* out, uintptr_t e, int, uint8_t, uint8_t) { if (e == uintptr_t(g_entity)) memcpy(out, g_now.raw, 0x5F); }

static void jump(uint32_t rva, void* to) {
    uint8_t* p = reinterpret_cast<uint8_t*>(g_base + rva);
    VirtualAlloc(p, 16, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    p[0] = 0x48, p[1] = 0xB8, memcpy(p + 2, &to, 8), p[10] = 0xFF, p[11] = 0xE0;
}
static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) { ok ? ++g_pass : ++g_fail; if (!ok) printf("FAIL  %s\n", what); }

static Person person(uint32_t shirt, uint32_t trousers, uint32_t hair, uint32_t face, uint32_t hat) {
    Person p;
    p.at(0x20) = shirt, p.at(0x28) = trousers, p.at(0x34) = shirt + 1, p.at(0x00) = hair, p.at(0x4C) = hair + 1;
    p.at(0x04) = face, p.at(0x08) = hat, p.at(0x0C) = hat ? hat + 1 : 0, p.raw[0x5E] = 1;
    return p;
}

int main() {
    g_base = uintptr_t(VirtualAlloc(nullptr, 0x6000000, MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    jump(kResolvePed.rva, &fakeResolve), jump(kRecord.rva, &fakeRecord), jump(kAppearanceCheck.rva, &fakePerson);
    jump(kIdentityCheck.rva, &fakePerson), jump(kVehicleCheck.rva, &fakeCar), jump(kDescribe.rva, &fakeDescribe);
    g_state = g_describe = 1;
    g_record = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    const uintptr_t tagged = uintptr_t(g_entity) | 5;  // the record keeps its ped with bits in the low four
    memcpy(g_record + 8, &tagged, 8);
    *reinterpret_cast<uint32_t*>(g_entity + kEntityId) = 77;
    Ped p{};
    p.a = 1;
    const uintptr_t rec = uintptr_t(g_record);

    g_now = person(10, 20, 30, 40, 50);
    Known k = knownOf(p);
    check(k.read && k.outfit == Knows::No && k.face == Knows::No && k.car == Knows::No, "nothing known");
    g_known[0] = g_now, g_cars[0].raw[0x40] = 1, g_cars[0].match = 1;
    k = knownOf(p);
    check(k.outfit == Knows::Yes && k.face == Knows::Yes && k.car == Knows::Yes, "seen as you are");
    g_cars[0].match = 0;
    g_now = person(11, 20, 30, 40, 0);
    k = knownOf(p);
    check(k.outfit == Knows::Partly && k.face == Knows::Partly && k.car == Knows::Old, "another shirt, no hat, another car");
    g_now = person(11, 21, 30, 40, 50);
    check(knownOf(p).outfit == Knows::Old && knownOf(p).face == Knows::Yes, "all other clothes: an old outfit");
    check(g_known[0].raw[0x5E] == 1 && g_known[0].at(0x20) == 10, "looking changes nothing");

    Look was, now;
    g_known[1] = person(99, 20, 30, 40, 50);  // seen in another shirt some other time
    g_now = person(10, 20, 30, 40, 50), describe(rec, &was);
    g_now = person(11, 20, 30, 40, 0), describe(rec, &now);
    check(forgetChanged(rec, was, now) == 3, "shirt and hat changed: the shirt from one, the hat from both");
    check(!g_known[0].at(0x20) && !g_known[0].at(0x08) && !g_known[0].at(0x0C), "the old shirt, hat and its pack are gone");
    check(g_known[0].at(0x28) == 20 && g_known[0].at(0x00) == 30 && g_known[0].at(0x04) == 40 && g_known[0].at(0x34) == 11, "what you kept on stays known");
    check(g_known[1].at(0x20) == 99 && g_iconOutfit == 0, "a shirt it wasn't stays, and so does the clothing icon");
    check(g_known[0].raw[0x5E] == 1 && g_known[1].raw[0x5E] == 1, "the descriptions are in use again");

    g_known[0] = person(10, 20, 30, 40, 50), g_known[1] = {};
    g_now = person(12, 22, 30, 40, 50), describe(rec, &now);
    check(forgetChanged(rec, was, now) == 2 && !g_known[0].at(0x34) && g_iconOutfit == 1, "all clothes changed: the outfit is gone, and its icon");
    check(knownOf(p).outfit == Knows::No && knownOf(p).face == Knows::Yes, "they still know the face");
    check(forgetChanged(rec, now, now) == 0, "nothing changed: nothing forgotten");

    for (int i = 0; i < 3; ++i) g_cars[i].raw[0x40] = 0x81;
    g_cars[0].match = 0, g_cars[1].match = 1, g_cars[2].match = 0.4f;
    check(forgetOtherVehicles(rec) == 2 && g_cars[1].raw[0x40] == 0x81 && g_cars[0].raw[0x40] == 0x80 && g_cars[2].raw[0x40] == 0x80 && !g_iconCar,
          "other vehicles forgotten, the one you're in still known");
    g_cars[1].match = 0;
    check(forgetOtherVehicles(rec) == 1 && g_iconCar == 1, "into one they don't know: none left, the icon goes");
    std::string why;
    g_known[0] = person(1, 2, 3, 4, 5);
    check(forget(p, kForgetLook, &why) == 1 && !knownOf(p).read == false && knownOf(p).face == Knows::No, "Your Whole Look: nothing known after it");

    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail != 0;
}

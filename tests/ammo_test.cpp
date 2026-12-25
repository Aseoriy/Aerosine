// Kerosene - the weapons on a ped's body as the game keeps them (src/ammo.cpp: held, setHeld), against a copy of the game's weapon pool.
// The layout, and the two sorts of object, are as read in the running game (build 1.0.2.1, 24 Dec 2026).
//
//   cl /std:c++17 /EHsc /MT /utf-8 /W4 /WX /wd4324 /D_CRT_SECURE_NO_WARNINGS /Isrc /Isdk\vicehook\inc tests\ammo_test.cpp
#define VICEHOOK_BUILDING  // ViceHook's calls are made here, not imported
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include "../src/ammo.cpp"

static int g_checks = 0, g_failed = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) ++g_failed, printf("FAILED: %s\n", what);
}

static uint8_t* g_image;
static uint32_t g_version = KEROSENE_GAME_BUILD;
static uint64_t g_ret[16];
void nativeInit(uint64_t) {}
void nativePush64(uint64_t) {}
uint64_t* nativeCall() { return g_ret; }
void scriptWait(DWORD) {}
uint32_t getGameVersion() { return g_version; }
void* getGameBase() { return g_image; }
namespace util {
void notify(const char*, ...) {}
void log(const char*, ...) {}
double now() { return 0; }
uint32_t joaat(const char*) { return 0; }
}
namespace jobs { bool post(const char*, std::function<void()>) { return false; } }

static uint8_t g_player[0x100], g_other[0x100], g_owners[2][0x100];
namespace game { Ped me() { return {1, 1}; } bool exists(const Entity& e) { return e.a != 0; } }
namespace metaped { uint64_t pedObject(const Ped& p) { return p.a == 1 ? uint64_t(g_player) : p.a == 2 ? uint64_t(g_other) : 0; } }

template <class T> static void put(uint8_t* at, T v) { memcpy(at, &v, sizeof v); }
static uint32_t at32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
constexpr int kSlots = 450;
alignas(16) static uint8_t g_block[kSlots * 0x11D0 + 0x200], g_records[8][0x40];
static uint8_t* object(int slot) { return g_block + slot * 0x11D0 + 0x350; }
static uint8_t* record(int i) { return g_records[i] + 0x20; }  // the total. Before it: the magazine's size, 0, the rounds in it
static void gun(int slot, int i, uint64_t sort, uint32_t weapon, int owner, uint32_t size, uint32_t rounds, uint32_t total) {
    uint8_t* o = object(slot);
    put(o, uint64_t(g_image) + sort), put(o + 0xE90, weapon), put(o + 0x1198, total << 16 | 7), put(o + 0x11A8, uint64_t(record(i) - 0x10));
    put(o + 0x11C8, owner < 0 ? uint64_t(0) : uint64_t(g_owners[owner] + 0x80));
    put(record(i) - 0xC, size), put(record(i) - 4, rounds), put(record(i), total);
}

int main() {
    constexpr uint64_t kFirst = 0x065FB960, kSecond = 0x06650250;
    constexpr uint32_t kDuke = 0x63701876, kMorgan = 0x796A1F2A, kRifle = 0x298D4E30;
    g_image = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x0B06D000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!g_image) return printf("no memory for the image\n"), 1;
    static uint8_t pool[16];
    put(g_image + kFirst, uint64_t(g_image) + 0x1000), put(g_image + kSecond, uint64_t(g_image) + 0x2000);
    put(g_image + 0x0ABBE940, uint64_t(pool)), put(pool, uint64_t(g_block)), put(pool + 8, uint32_t(0x11D0)), put(pool + 12, uint32_t(kSlots));
    put(g_owners[0] + 0x10, uint64_t(g_player)), put(g_owners[1] + 0x10, uint64_t(g_other));  // owner - 0x70

    const Ped me = {1, 1}, him = {2, 2}, gone = {3, 3};
    check(ammo::held(me).empty(), "nothing on them");
    gun(23, 0, kSecond, kDuke, -1, 1155669136, 1155669136, 2964882189);  // one that's gone: no owner, and rubbish
    gun(27, 1, kSecond, kDuke, 0, 8, 2, 2);                              // the player's, of the sort that ViceHook doesn't know
    gun(449, 2, kFirst, kMorgan, 0, 6, 6, 83);                           // the last slot, the other sort
    gun(3, 3, kFirst, kRifle, 1, 30, 30, 300);                           // somebody else's
    gun(25, 4, kSecond, 0xA120AF7B, 0, 0, 0, 0), put(object(25) + 0x11A8, uint64_t(0));  // the phone: no record

    auto mine = ammo::held(me);
    check(mine.size() == 2 && mine[0].weapon == kDuke && mine[0].magazine == 8 && mine[0].rounds == 2 && mine[0].total == 2, "the Duke, 2 of 8");
    check(mine.size() == 2 && mine[1].weapon == kMorgan && mine[1].rounds == 6 && mine[1].total == 83, "the revolver in the last slot, 6 / 77");
    const auto his = ammo::held(him);
    check(his.size() == 1 && his[0].weapon == kRifle, "somebody else's rifle is theirs");
    check(ammo::held(gone).empty() && !ammo::setHeld(gone, kDuke, 1, 1), "a ped that's gone");

    check(ammo::setHeld(me, kDuke, 8, 500) && at32(record(1)) == 500 && at32(record(1) - 4) == 8 && at32(record(1) - 0xC) == 8, "500 rounds, a full magazine");
    check(at32(object(27) + 0x1198) == (500u << 16 | 7), "the object's own copy too, and only that half");
    check(ammo::setHeld(me, kDuke, 0, 0) && !at32(record(1)) && !at32(record(1) - 4), "none");
    check(!ammo::setHeld(me, kRifle, 1, 1) && at32(record(3)) == 300, "not a weapon they don't have");
    check(at32(record(2)) == 83 && at32(record(0)) == 2964882189, "nothing else was written");

    gun(449, 2, kFirst, kMorgan, 0, 6, 7, 83);
    check(ammo::held(me).size() == 2, "one more in the barrel");
    gun(449, 2, kFirst, kMorgan, 0, 6, 9, 3);
    check(ammo::held(me).size() == 1, "more in the magazine than in all: no record of ammo");
    gun(449, 2, kFirst, kMorgan, 0, 6, 6, 83), put(object(449), uint64_t(12345));
    check(ammo::held(me).size() == 1, "not an object of the game's");
    put(object(449) + 0x11A8, uint64_t(0x20000)), put(object(449), uint64_t(g_image) + kFirst);
    check(ammo::held(me).size() == 1, "a record that can't be read");
    put(pool + 8, uint32_t(0x11C0)), check(ammo::held(me).empty() && !ammo::setHeld(me, kDuke, 1, 1), "slots of another size: hands off"), put(pool + 8, uint32_t(0x11D0));
    put(pool + 12, uint32_t(100000)), check(ammo::held(me).empty(), "too many slots"), put(pool + 12, uint32_t(kSlots));
    put(g_image + 0x0ABBE940, uint64_t(0)), check(ammo::held(me).empty(), "no pool yet"), put(g_image + 0x0ABBE940, uint64_t(pool));
    g_version = 1, check(ammo::held(me).empty() && !ammo::setHeld(me, kDuke, 1, 1), "another game build"), g_version = KEROSENE_GAME_BUILD;
    check(ammo::held(me).size() == 1, "and there again");
    printf("ammo_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}

// Kerosene - No Restricted Areas (World > Restricted Areas, EXP): the neighbourhood's limits on you lifted.
//
// In some places (the neighbourhood around a story house, its rooms and stairs) the game keeps you from most of what
// you can do elsewhere: guns are put away and can't be drawn or aimed (an X or a blue crosshair), tenants, story
// characters and the house can't be shot, nothing can be thrown and cars near it can't be stolen ("too close to the
// neighbourhood"). This lifts it, for you only, while No Restricted Areas is on. (In the rooms you can also only walk:
// that is Player > Movement > Sprint Indoors, in player.cpp.)
// Each part has its own switch, all on by default: Use Weapons (the area checks but the theft bans, the gun's own
// checks, the input disables, the stored flags), Attack Anyone (the friendly and protected-target checks, the hit, the
// IsFriendly calls, the per-ped unlock and muting; on its own it keeps only the melee inputs from the input disables),
// Spare Story Characters (within Attack Anyone) and Steal Cars (the vehicle theft bans: area bits 0x12 and 0x13, the
// only ones the vehicle check was asked about in the lab). The hooks go in with No Restricted Areas; the switches only
// change which answers they change.
//
// How (game build 1.0.2.1 only; every routine's first bytes were checked against game_scarlett_master.exe 1.0.2.1, PE
// timestamp 1794606036, and are checked again in the running game before anything is changed):
//   - The game's own checks are detoured: a routine's first bytes become a jump to a small stub on a page of our own,
//     which calls Kerosene with the routine's arguments; Kerosene runs the routine itself (its first bytes, kept on the
//     stub page, then on into it) and, when the answer is "restricted" for you, answers "not restricted" instead.
//     Everyone else gets the game's own answer, and with the option off every hook passes straight through. The area
//     checks (an area bit at a position or a place, the vehicle theft bans, the targeting state's area locks, the
//     no-combat zone), the player's area-lock words as they are built (every bit cleared), the weapon safety lock,
//     "can fire weapon" (friendly or protected target, targeting blocked, the safety lock), DISABLE_PLAYER_FIRING, the
//     control map's input disables (for the combat, movement, weapon choice and throwing inputs only), the "defensive"
//     state and the three "hold the weapon back" answers, the crosshair's X, the lock-on and gun-task friendly tests,
//     the weapon-use code (0x19, 0x1A, 0x1F, 0x21, 0x23), the reasons a weapon is blocked (a hold the game leaves
//     when it holsters your gun at a safe zone's edge among them), the fire-at and attack checks, a bullet that would pass
//     through, a ped's immunity to your damage, and the locks on a ped's health reserves.
//   - Twelve calls of IsFriendly in aiming, firing, aim assist and melee targeting go through Kerosene, which answers
//     "not friendly" when you aim at or fight a ped (the call's target is rewritten; the site is told by the return
//     address).
//   - Every frame: the player's stored defensive and no-firing flags and the safe-zone weapon ban are cleared; the ped
//     you last aimed or shot at loses its bullet proofs, bullet-ignore flags, invincibility and death lock, and when
//     its health stays locked above 0, the game's own companion-lock undo and reserve unlock are run on it. This stays
//     with that ped after the option is turned off (the game sets it again when it wants to).
//   - Those peds' lines are written for a friendly scene: once one is hurt or dead it is muted (STOP_PED_SPEAKING) and
//     the line it's saying is cut (STOP_CURRENT_PLAYING_SPEECH), as is any line it starts while muted; a living one may
//     speak again when the option goes off. Street peds, which have no protections, keep theirs.
//   - Spare Story Characters (on unless switched off): Jason or Lucia, whoever you aren't, and your group keep the
//     game's answers, so the story can't end in Wasted.
// Installing: the jumps are written while every other thread is held and none of them is at a routine's first bytes.
// Unloading (Insert reload, Unload): every stub is first pointed back at the routine itself (one 8-byte store each,
// so nothing reaches Kerosene's code any more), then the routines' bytes are put back the same held way. The stub page
// is never freed.
//
// Researched from the game code with the published findings of bbc-mods' Classic Mode (fxceless, GPL-3.0,
// https://github.com/fxceless/bbc-mods): the addresses, arguments and answers of the checks above, the player's
// area-lock words and stored flags, the ped protections and the companion and reserve locks. Each was tried in game
// with Kerosene's lab (rzzone ... rzshoot). Written for Kerosene; no code of theirs is in it. Credits:
// release/THIRD-PARTY.txt.
#include "kerosene.h"
#include "version.h"

#include <cmath>
#include <cstring>

#if defined(_WIN32) && defined(_MSC_VER)
#include <intrin.h>
#include <tlhelp32.h>
#endif

namespace restricted {
namespace {

bool g_on = false;      // No Restricted Areas
bool g_weapons = true;  // Use Weapons
bool g_attack = true;   // Attack Anyone
bool g_spare = true;    // Spare Story Characters
bool g_cars = true;     // Steal Cars
int g_state = 0;        // 0 not tried, 1 hooks in place, -1 not available (g_why)
std::string g_why;
int g_inPlace = 0, g_total = 0;

}  // namespace

#if defined(_WIN32) && defined(_MSC_VER)
namespace {

// ---- the game (Xbox Series 1.0.2.1) ----
constexpr uint32_t kPlayerPed = 0x0AB56E38;         // CPed* of the local player
constexpr uint32_t kEntityId = 0x9C;                // CEntity: u32 id
constexpr uint32_t kEntityType = 0x30;              // CEntity: u8 type, 3 ped
constexpr uint32_t kGetPlayerInfo = 0x04DA6540;     // fn(u32 id) -> CPlayerInfo*
constexpr uint32_t kGetSafezone = 0x05069EB0;       // fn(u32 id) -> safe-zone state
constexpr uint32_t kIdOfHash = 0x00B1B050;          // fn(control map, u32* out, u32 name hash): an input's id in a map
constexpr uint32_t kIsFriendly = 0x04FE0120;        // fn(a, b, ...) -> u8
constexpr uint32_t kIsDeadOrDying = 0x04E23920;     // fn(u32 id) -> u8
constexpr uint32_t kHealthComp = 0x05049640;        // fn(u32 id) -> health component
constexpr uint32_t kProofsComp = 0x003DDB40;        // fn(u32 id) -> damage proofs component
constexpr uint32_t kPedFlagsComp = 0x04EF6280;      // fn(u32 id) -> ped flags component
constexpr uint32_t kCompanionLocks = 0x04BBC750;    // fn(health data, health component, u8 on)
constexpr uint32_t kSetPedConfigFlag = 0x01267370;  // fn(CPed*, u32 flag, u8 on)
constexpr uint32_t kUnlockReserves = 0x0597FFA0;    // fn(health data)
constexpr uint32_t kIsProtagonist = 0x00E8D610;     // fn(CEntity*) -> u8: Jason or Lucia
constexpr uint32_t kPlayerGroupComp = 0x05226DC0;   // fn(u32 id) -> group component (+8 manager, +0x680 group id)
constexpr uint32_t kIsPedInGroup = 0x039A4D80;      // fn(manager, group id, CPed*) -> u8
constexpr uint32_t kResolvePed = 0x0526E340;        // fn(const 16-byte script handle*) -> CPed* or 0 (VISE: ResolvePed)

// The routines Kerosene calls, by their first eight bytes.
struct Sig { uint32_t rva; uint8_t b[8]; };
const Sig kCalled[] = {
    {kGetPlayerInfo, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D}},
    {kGetSafezone, {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x87, 0xC6, 0xD3}},
    {kIdOfHash, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC}},
    {kIsFriendly, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54}},
    {kIsDeadOrDying, {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00}},
    {kHealthComp, {0xB8, 0x11, 0x05, 0x00, 0x00, 0x48, 0x8D, 0x15}},
    {kProofsComp, {0xB8, 0x11, 0x05, 0x00, 0x00, 0x48, 0x8D, 0x15}},
    {kPedFlagsComp, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D}},
    {kCompanionLocks, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x44}},
    {kSetPedConfigFlag, {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28}},
    {kUnlockReserves, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE}},
    {kIsProtagonist, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x85, 0xC9}},
    {kPlayerGroupComp, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D}},
    {kIsPedInGroup, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x4D, 0x85, 0xC0}},
    {kResolvePed, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x86, 0x8F}},
};

uintptr_t g_base = 0;
// What the hooks lift (No Restricted Areas on, hooks in place, and the part's own switch on).
volatile long g_gunLive = 0;    // Use Weapons: the area checks, the gun's own checks, the stored flags
volatile long g_hurtLive = 0;   // Attack Anyone: the friendly and protected-target checks, the hit, IsFriendly
volatile long g_carLive = 0;    // Steal Cars: the vehicle theft bans (area bits 0x12, 0x13)
volatile long g_spareLive = 1;  // Spare Story Characters
volatile long g_inside = 0;     // game threads in Kerosene's hook code now
volatile long long g_lifts = 0; // answers changed this session
volatile long long g_youPed = 0, g_youTgt = 0;  // your CPed* and targeting state (CPlayerInfo+0x10B0)
volatile long g_youId = -1;
volatile float g_youPos[3] = {};
volatile long long g_shotAt = 0, g_shotAtWhen = 0;  // the last ped you aimed or shot at, and when (GetTickCount64)

struct Inside {
    Inside() { _InterlockedIncrement(&g_inside); }
    ~Inside() { _InterlockedDecrement(&g_inside); }
};

// ---- guarded memory and calls (no C++ objects in a __try) ----
bool peek(uintptr_t a, void* out, size_t n) {
    if (a < 0x10000) return false;
    __try {
        memcpy(out, reinterpret_cast<const void*>(a), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <class T> bool rd(uintptr_t a, T* v) { return peek(a, v, sizeof(T)); }
bool put8(uintptr_t a, uint8_t v) {
    if (a < 0x10000) return false;
    __try {
        *reinterpret_cast<volatile uint8_t*>(a) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool put32(uintptr_t a, uint32_t v) {
    if (a < 0x10000) return false;
    __try {
        *reinterpret_cast<volatile uint32_t*>(a) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
uint64_t callId(uint32_t rva, uint32_t id, bool* ok) {
    *ok = false;
    uint64_t r = 0;
    __try {
        r = reinterpret_cast<uint64_t (*)(uint32_t)>(g_base + rva)(id);
        *ok = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return r;
}
uint64_t callPtr(uint32_t rva, uintptr_t a, bool* ok) {
    *ok = false;
    uint64_t r = 0;
    __try {
        r = reinterpret_cast<uint64_t (*)(uintptr_t)>(g_base + rva)(a);
        *ok = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return r;
}
uint64_t call3(uint32_t rva, uint64_t a, uint64_t b, uint64_t c, bool* ok) {
    *ok = false;
    uint64_t r = 0;
    __try {
        r = reinterpret_cast<uint64_t (*)(uint64_t, uint64_t, uint64_t)>(g_base + rva)(a, b, c);
        *ok = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return r;
}
uint32_t inputId(uintptr_t map, uint32_t hash, bool* ok) {
    *ok = false;
    uint32_t out = 0;
    __try {
        reinterpret_cast<void (*)(uintptr_t, uint32_t*, uint32_t)>(g_base + kIdOfHash)(map, &out, hash);
        *ok = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return out & 0xFFFFFF;
}
bool readable(uintptr_t a, size_t n) {
    if (a < 0x10000 || !n) return false;
    MEMORY_BASIC_INFORMATION mi{};
    if (!VirtualQuery(reinterpret_cast<const void*>(a), &mi, sizeof mi) || mi.State != MEM_COMMIT ||
        (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
        return false;
    return a + n <= reinterpret_cast<uintptr_t>(mi.BaseAddress) + mi.RegionSize;
}
bool bytesAre(uintptr_t a, const uint8_t* b, size_t n) {
    uint8_t now[24] = {};
    return n <= sizeof now && readable(a, n) && peek(a, now, n) && memcmp(now, b, n) == 0;
}

// ---- who is who (hook threads compare against what the UI fiber found) ----
bool isYouPed(uintptr_t p) { return p && g_youPed && p == uintptr_t(g_youPed); }
bool isYouId(uint64_t id) { return g_youId != -1 && uint32_t(id) == uint32_t(g_youId); }
bool youThis(uint64_t self) {  // [this+8] is your ped
    uintptr_t p = 0;
    return self && rd(uintptr_t(self) + 8, &p) && isYouPed(p);
}
bool nearYou(uintptr_t pos) {  // within 30 m of you
    float q[3];
    if (!pos || !peek(pos, q, sizeof q)) return false;
    const float dx = q[0] - g_youPos[0], dy = q[1] - g_youPos[1], dz = q[2] - g_youPos[2];
    return dx * dx + dy * dy + dz * dz <= 900.f;
}
bool isPed(uint64_t e) {
    uint8_t t = 0;
    return e && rd(uintptr_t(e) + kEntityType, &t) && t == 3;
}
// With Spare Story Characters on: Jason or Lucia (whoever you aren't) and your group.
bool spared(uint64_t ped) {
    if (!g_spareLive) return false;
    bool ok = false;
    if ((callPtr(kIsProtagonist, uintptr_t(ped), &ok) & 0xFF) && ok) return true;
    if (g_youId == -1) return false;
    const uintptr_t grp = uintptr_t(callId(kPlayerGroupComp, uint32_t(g_youId), &ok));
    uintptr_t mgr = 0;
    uint32_t gid = 0;
    if (!ok || !grp || !rd(grp + 8, &mgr) || !mgr || !rd(grp + 0x680, &gid)) return false;
    return (call3(kIsPedInGroup, mgr, gid, ped, &ok) & 0xFF) && ok;
}
// A ped other than you that isn't spared; `alive`: not dead or dying either (dead ones keep the game's answers on the
// damage side; the gun side lets you shoot a body).
bool target(uint64_t e, bool alive) {
    if (!isPed(e) || isYouPed(uintptr_t(e))) return false;
    if (alive) {
        uint32_t id = 0;
        bool ok = false;
        if (!rd(uintptr_t(e) + kEntityId, &id)) return false;
        if ((callId(kIsDeadOrDying, id, &ok) & 0xFF) && ok) return false;
    }
    return !spared(e);
}
void aimedAt(uint64_t e) {
    g_shotAt = (long long)e;
    g_shotAtWhen = (long long)GetTickCount64();
}
void lifted() { _InterlockedIncrement64(&g_lifts); }

// ---- detours ----
// A routine's first eight bytes are kept: the first five become E9 rel32 to a 64-byte slot on a stub page within 2 GB
// of the game. The slot: +0x00 jmp [rip+2] to the address at +0x08 (Kerosene's hook, or +0x18 once unloading);
// +0x18 the routine's first headLen bytes (whole instructions, none rip-relative), then jmp [rip] to the rest of it.
using HookFn = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t);
using Fn5 = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
using Fn6 = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
struct Detour {
    uint32_t rva;
    uint8_t headLen, checkLen;
    uint8_t head[20];
    HookFn hook;
    const char* name;
    HookFn tramp;
    uint8_t* slot;
    uint8_t want[8], orig[8];
    bool ready, on;
};

enum {
    // the area checks
    dCheckBit, dCheckMask, dSpatial, dVehBit, dTargetLocks, dNoCombat, dAccum,
    // the gun
    dSafetyTarget, dTargetingBlocked, dCanFire, dDisableFiring, dInputDisable, dInputRelated, dDefensive, dHoldF610,
    dHoldEA20, dHoldFB720, dReticle, dLockOnFriendly, dGunTaskFriendly, dCanFireFriendly, dUseCode, dCannotFireAtPed,
    dZoneCombat, dFireAtTarget, dAttackTarget, dFireAtEntity, dBlockReason, dBlockInner,
    // the hit
    dIgnoreBulletHit, dBulletCollide, dIsImmune, dCanBeDamaged, dTakeDamage, dReserveLock,
    dCount
};
Detour g_d[dCount];

#define TRAMP(i) g_d[i].tramp

// -- the area checks --
// Area bits 0x12 and 0x13 are the vehicle theft bans (the only bits the vehicle check was asked about in the lab); the
// rest are Use Weapons'.
bool areaLive(uint64_t bit) {
    const uint32_t b = uint32_t(bit);
    return (b == 0x12 || b == 0x13) ? g_carLive != 0 : g_gunLive != 0;
}
uint64_t checkBitHook(uint64_t pos, uint64_t id, uint64_t bit, uint64_t d) {  // fn(pos, entity id, bit) -> u8
    Inside in;
    uint64_t r = TRAMP(dCheckBit)(pos, id, bit, d);
    if (areaLive(bit) && (r & 0xFF) && isYouId(id)) { lifted(); r &= ~0xFFull; }
    return r;
}
uint64_t checkMaskHook(uint64_t pos, uint64_t id, uint64_t mask, uint64_t item) {  // fn(pos, id, mask*[3], item) -> u8
    Inside in;
    uint64_t r = TRAMP(dCheckMask)(pos, id, mask, item);
    if (g_gunLive && (r & 0xFF) && isYouId(id)) { lifted(); r &= ~0xFFull; }
    return r;
}
uint64_t spatialHook(uint64_t pos, uint64_t bit, uint64_t c, uint64_t d) {  // fn(pos, bit) -> u8: within 30 m of you
    Inside in;
    uint64_t r = TRAMP(dSpatial)(pos, bit, c, d);
    if (areaLive(bit) && (r & 0xFF) && nearYou(uintptr_t(pos))) { lifted(); r &= ~0xFFull; }
    return r;
}
uint64_t vehBitHook(uint64_t entity, uint64_t bit, uint64_t ped, uint64_t d) {  // fn(vehicle, bit, ped) -> u8: theft bans
    Inside in;
    uint64_t r = TRAMP(dVehBit)(entity, bit, ped, d);
    if (g_carLive && (r & 0xFF) && isYouPed(uintptr_t(ped))) { lifted(); r &= ~0xFFull; }
    return r;
}
// fn(targeting, posA, posB): your targeting state's area locks at +0x15F0..+0x15F3 (the X crosshair). With +0x15F0
// already 1 the update sees no change, so it sends no "entered a locked area" event every frame (bbc-mods).
uint64_t targetLocksHook(uint64_t self, uint64_t a, uint64_t b, uint64_t d) {
    Inside in;
    const bool lift = g_gunLive && self && g_youTgt && self == uint64_t(g_youTgt);
    if (lift) put8(uintptr_t(self) + 0x15F0, 1);
    const uint64_t r = TRAMP(dTargetLocks)(self, a, b, d);
    uint8_t f[4] = {};
    if (lift && peek(uintptr_t(self) + 0x15F0, f, 4) && (f[0] | f[1] | f[2] | f[3])) {
        for (int i = 0; i < 4; ++i) put8(uintptr_t(self) + 0x15F0 + i, 0);
        lifted();
    }
    return r;
}
uint64_t noCombatHook(uint64_t attacker, uint64_t tgt, uint64_t pos, uint64_t d) {  // fn(attacker, target, pos) -> u8
    Inside in;
    uint64_t r = TRAMP(dNoCombat)(attacker, tgt, pos, d);
    if (g_gunLive && (r & 0xFF) && isYouPed(uintptr_t(attacker))) { lifted(); r &= ~0xFFull; }
    return r;
}
// The routine that builds the player's area-lock words ([ctx+0x10], three u32): every bit cleared.
uint64_t accumHook(uint64_t ctx, uint64_t b, uint64_t c, uint64_t d) {
    Inside in;
    const uint64_t r = TRAMP(dAccum)(ctx, b, c, d);
    uintptr_t m = 0;
    uint32_t w[3] = {};
    if (g_gunLive && ctx && rd(uintptr_t(ctx) + 0x10, &m) && m && peek(m, w, sizeof w) && (w[0] | w[1] | w[2])) {
        for (int i = 0; i < 3; ++i) put32(m + 4 * i, 0);
        lifted();
    }
    return r;
}

// -- the gun --
uint64_t safetyTargetHook(uint64_t tgt, uint64_t b, uint64_t c, uint64_t d) {  // fn(targeting) -> the protected entity
    Inside in;
    uint64_t r = TRAMP(dSafetyTarget)(tgt, b, c, d);
    if (g_gunLive && r && youThis(tgt) && !(isPed(r) && (!g_hurtLive || spared(r)))) { lifted(); r = 0; }
    return r;
}
uint64_t targetingBlockedHook(uint64_t ped, uint64_t slot, uint64_t c, uint64_t d) {  // fn(ped, slot) -> u8, 1 blocked
    Inside in;
    uint64_t r = TRAMP(dTargetingBlocked)(ped, slot, c, d);
    if (g_gunLive && (r & 0xFF) && isYouPed(uintptr_t(ped))) {
        if (const uintptr_t t = uintptr_t(g_youTgt)) {
            put8(t + 0x15F0, 0);
            put8(t + 0x15F2, 0);
            put8(t + 0x15F3, 0);
        }
        lifted();
        r &= ~0xFFull;
    }
    return r;
}
// fn(ctx, case) -> u8, 1 blocked, [ctx] the shooter: cases 4..7 friendly or protected target, 0x0D targeting blocked,
// 0x19 the safety lock. The others (ammo, reloading...) stay the game's.
uint64_t canFireHook(uint64_t ctx, uint64_t kase, uint64_t c, uint64_t d) {
    Inside in;
    uint64_t r = TRAMP(dCanFire)(ctx, kase, c, d);
    uintptr_t shooter = 0;
    const uint32_t k = uint32_t(kase);
    if ((r & 0xFF) && (k >= 4 && k <= 7 ? g_hurtLive : (k == 0x0D || k == 0x19) && g_gunLive) && ctx && rd(uintptr_t(ctx), &shooter) &&
        isYouPed(shooter)) {
        lifted();
        r &= ~0xFFull;
    }
    return r;
}
uint64_t disableFiringHook(uint64_t player, uint64_t disable, uint64_t c, uint64_t d) {  // DISABLE_PLAYER_FIRING
    Inside in;
    if (g_gunLive && (disable & 0xFF)) { lifted(); return 0; }
    return TRAMP(dDisableFiring)(player, disable, c, d);
}

// The control map's input disables, fn(map, id*[3 bytes], flag). Inputs are asked by id, which each map gives for an
// input's name hash; the UI fiber works them out for the names below, per map the hooks have seen.
const char* const kKeep[] = {
    "INPUT_ATTACK", "INPUT_AIM", "INPUT_TOGGLE_HOLSTER", "INPUT_VEH_TOGGLE_HOLSTER", "INPUT_OPEN_WHEEL_MENU",
    "INPUT_RELOAD", "INPUT_DETONATE", "INPUT_WEAPON_SPECIAL", "INPUT_WEAPON_SPECIAL_TWO", "INPUT_VEH_AIM",
    "INPUT_VEH_ATTACK", "INPUT_VEH_PASSENGER_AIM", "INPUT_VEH_PASSENGER_ATTACK", "INPUT_VEH_SELECT_NEXT_WEAPON",
    "INPUT_VEH_SELECT_PREV_WEAPON", "INPUT_MELEE_ATTACK_LIGHT", "INPUT_MELEE_ATTACK_HEAVY", "INPUT_MELEE_BLOCK",
    "INPUT_QUICK_EQUIP_ITEM", "INPUT_SPRINT", "INPUT_JUMP", "INPUT_DUCK", "INPUT_COVER", "INPUT_DIVE",
    "INPUT_ACCURATE_AIM", "INPUT_MELEE_ATTACK", "INPUT_MELEE_GRAPPLE", "INPUT_MELEE_GRAPPLE_ATTACK", "INPUT_NEXT_WEAPON",
    "INPUT_PREV_WEAPON", "INPUT_SELECT_NEXT_WEAPON", "INPUT_SELECT_PREV_WEAPON", "INPUT_SELECT_ITEM_WHEEL",
    "INPUT_SELECT_NEXT_WHEEL", "INPUT_SELECT_QUICKSELECT_THROWN", "INPUT_SELECT_QUICKSELECT_SIDEARMS_LEFT",
    "INPUT_SELECT_QUICKSELECT_SIDEARMS_RIGHT", "INPUT_SELECT_QUICKSELECT_PRIMARY_LONGARM",
    "INPUT_SELECT_QUICKSELECT_SECONDARY_LONGARM", "INPUT_SELECT_QUICKSELECT_MELEE_NO_UNARMED",
    "INPUT_SELECT_QUICKSELECT_UNARMED", "INPUT_SELECT_QUICKSELECT_DUALWIELD", "INPUT_SELECT_WEAPON_UNARMED",
    "INPUT_SELECT_WEAPON_MELEE", "INPUT_SELECT_WEAPON_HANDGUN", "INPUT_SELECT_WEAPON_SHOTGUN", "INPUT_SELECT_WEAPON_SMG",
    "INPUT_SELECT_WEAPON_AUTO_RIFLE", "INPUT_SELECT_WEAPON_SNIPER", "INPUT_SELECT_WEAPON_HEAVY",
    "INPUT_SELECT_WEAPON_SPECIAL", "INPUT_PICKUP_CARRIABLE", "INPUT_PICKUP_CARRIABLE2", "INPUT_INTERACT_HIT_CARRIABLE",
    "INPUT_THROW", "INPUT_THROW_GRENADE", "INPUT_ATTACK2", "INPUT_MELEE_COUNTER",
};
constexpr int kKeepCount = int(sizeof kKeep / sizeof kKeep[0]);
struct InputMap {
    volatile long long map;
    volatile long ready;  // 1 ids known, 2 tried and failed
    uint32_t id[kKeepCount];
};
InputMap g_maps[8] = {};
int mapSlot(uint64_t map) {
    for (int i = 0; i < 8; ++i) {
        const long long m = g_maps[i].map;
        if (m == (long long)map) return i;
        if (!m) {
            const long long was = _InterlockedCompareExchange64(&g_maps[i].map, (long long)map, 0);
            if (!was || was == (long long)map) return i;
        }
    }
    return -1;
}
bool keepInput(uint64_t map, uint64_t idp) {  // true: the game's disable is dropped
    uint32_t id = 0;
    if (!(g_gunLive || g_hurtLive) || !map || !idp || !peek(uintptr_t(idp), &id, 3)) return false;
    id &= 0xFFFFFF;
    const int mi = mapSlot(map);
    if (!id || mi < 0 || g_maps[mi].ready != 1) return false;
    for (int n = 0; n < kKeepCount; ++n) {
        if (g_maps[mi].id[n] != id) continue;
        if (!g_gunLive && strncmp(kKeep[n], "INPUT_MELEE_", 12) != 0) return false;  // Attack Anyone alone: melee only
        lifted();
        return true;
    }
    return false;
}
uint64_t inputDisableHook(uint64_t map, uint64_t idp, uint64_t flag, uint64_t d) {
    Inside in;
    return keepInput(map, idp) ? 0 : TRAMP(dInputDisable)(map, idp, flag, d);
}
uint64_t inputRelatedHook(uint64_t map, uint64_t idp, uint64_t flag, uint64_t d) {
    Inside in;
    return keepInput(map, idp) ? 0 : TRAMP(dInputRelated)(map, idp, flag, d);
}
uint64_t defensiveHook(uint64_t ped, uint64_t flags, uint64_t c, uint64_t d) {  // fn(ped, flags) -> u8: the gun held down
    Inside in;
    uint64_t r = TRAMP(dDefensive)(ped, flags, c, d);
    if (g_gunLive && (r & 0xFF) && isYouPed(uintptr_t(ped))) { lifted(); r &= ~0xFFull; }
    return r;
}
uint64_t holdBack(int which, uint64_t self, uint64_t b, uint64_t c, uint64_t d) {  // fn(this) -> u8, [this+8] its ped
    Inside in;
    uint64_t r = TRAMP(which)(self, b, c, d);
    if (g_gunLive && (r & 0xFF) && youThis(self)) { lifted(); r &= ~0xFFull; }
    return r;
}
uint64_t holdF610Hook(uint64_t s, uint64_t b, uint64_t c, uint64_t d) { return holdBack(dHoldF610, s, b, c, d); }
uint64_t holdEA20Hook(uint64_t s, uint64_t b, uint64_t c, uint64_t d) { return holdBack(dHoldEA20, s, b, c, d); }
uint64_t holdFB720Hook(uint64_t s, uint64_t b, uint64_t c, uint64_t d) { return holdBack(dHoldFB720, s, b, c, d); }
uint64_t reticleHook(uint64_t hud, uint64_t ped, uint64_t weapon, uint64_t out) {  // *out 1 = the X crosshair
    Inside in;
    const uint64_t r = TRAMP(dReticle)(hud, ped, weapon, out);
    uint8_t x = 0;
    if (g_gunLive && out && isYouPed(uintptr_t(ped)) && rd(uintptr_t(out), &x) && x && put8(uintptr_t(out), 0)) lifted();
    return r;
}
uint64_t lockOnFriendlyHook(uint64_t t, uint64_t b, uint64_t c, uint64_t d) {  // fn(target) -> u8, 0 no lock-on
    Inside in;
    uint64_t r = TRAMP(dLockOnFriendly)(t, b, c, d);
    if (g_hurtLive && !(r & 0xFF) && g_youPed && target(t, false)) { lifted(); r = (r & ~0xFFull) | 1; }
    return r;
}
uint64_t gunTaskFriendlyHook(uint64_t task, uint64_t ped, uint64_t c, uint64_t d) {  // fn(task, ped) -> u8, 1 blocked
    Inside in;
    uint64_t r = TRAMP(dGunTaskFriendly)(task, ped, c, d);
    if (g_hurtLive && (r & 0xFF) && isYouPed(uintptr_t(ped))) { lifted(); r &= ~0xFFull; }
    return r;
}
uint64_t canFireFriendlyHook(uint64_t ped, uint64_t b, uint64_t c, uint64_t d) {  // fn(ped) -> u8, 0 blocked
    Inside in;
    uint64_t r = TRAMP(dCanFireFriendly)(ped, b, c, d);
    if (g_hurtLive && !(r & 0xFF) && isYouPed(uintptr_t(ped))) { lifted(); r = (r & ~0xFFull) | 1; }
    return r;
}
// fn(ped, use_b, no_shortcut, sel) -> u32, 1 = may use: the gun task's own "may I fire"
uint64_t useCodeHook(uint64_t ped, uint64_t b, uint64_t c, uint64_t d) {
    Inside in;
    uint64_t r = TRAMP(dUseCode)(ped, b, c, d);
    const uint32_t code = uint32_t(r);
    if (g_gunLive && code != 1 && (code == 0x19 || code == 0x1A || code == 0x1F || code == 0x21 || code == 0x23) &&
        isYouPed(uintptr_t(ped))) {
        lifted();
        r = (r & ~0xFFFFFFFFull) | 1;
    }
    return r;
}
uint64_t cannotFireAtPedHook(uint64_t player, uint64_t t, uint64_t c, uint64_t d) {  // fn(player, target, u8) -> reason
    Inside in;
    uint64_t r = TRAMP(dCannotFireAtPed)(player, t, c, d);
    if (g_hurtLive && (r & 0xFF) && isYouPed(uintptr_t(player)) && target(t, false)) {
        aimedAt(t);
        lifted();
        r &= ~0xFFull;
    }
    return r;
}
uint64_t zoneCombatHook(uint64_t player, uint64_t t, uint64_t c, uint64_t d) {  // fn(player, target) -> u32 reason
    Inside in;
    uint64_t r = TRAMP(dZoneCombat)(player, t, c, d);
    if (g_gunLive && uint32_t(r) && isYouPed(uintptr_t(player))) { lifted(); r &= ~0xFFFFFFFFull; }
    return r;
}
uint64_t fireAtTargetHook(uint64_t player, uint64_t t, uint64_t flags, uint64_t d) {  // fn(player, target, flags*) -> u32
    Inside in;
    uint64_t r = TRAMP(dFireAtTarget)(player, t, flags, d);
    const uint32_t why = uint32_t(r);
    if (g_hurtLive && (why == 5 || why == 6 || why == 7 || why == 0x18 || why == 0x29 || why == 0x2A) &&
        isYouPed(uintptr_t(player)) && target(t, false)) {
        aimedAt(t);
        lifted();
        r &= ~0xFFFFFFFFull;
    }
    return r;
}
uint64_t attackTargetHook(uint64_t player, uint64_t t, uint64_t a3, uint64_t a4, uint64_t a5) {  // 5 arguments -> u32
    Inside in;
    uint64_t r = reinterpret_cast<Fn5>(TRAMP(dAttackTarget))(player, t, a3, a4, a5);
    const uint32_t why = uint32_t(r);
    if (g_hurtLive && why >= 0x19 && why <= 0x1C && isYouPed(uintptr_t(player)) && target(t, false)) {
        aimedAt(t);
        lifted();
        r &= ~0xFFFFFFFFull;
    }
    return r;
}
uint64_t fireAtEntityHook(uint64_t attacker, uint64_t wi, uint64_t t, uint64_t d) {  // fn(attacker, weapon, target) -> u8
    Inside in;
    uint64_t r = TRAMP(dFireAtEntity)(attacker, wi, t, d);
    if (g_hurtLive && isYouPed(uintptr_t(attacker)) && target(t, false)) {
        aimedAt(t);
        if (!(r & 0xFF)) { lifted(); r = (r & ~0xFFull) | 1; }
    }
    return r;
}

// GetWeaponBlockReason, fn(ped) -> u32, and the routine it asks, fn(ped, flags*) -> u32: why a ped can't use a weapon
// now, 0 none. For you, the area, interior and script reasons are lifted: 0x04 and 0x27 the ped's no-weapon flags,
// 0x09 a gameplay tag, 0x0A a weapon hold left from equipping or drawing (the game puts one on when it holsters your
// gun at the edge of a safe zone), 0x14 an interior or venue ban, 0x15 (the inner routine) the zone you stand in, 0x26
// the safe-zone ban, 0x28 DISABLE_PLAYER_FIRING, 0x2E a pending per-ped list. Being dead, swimming, climbing or
// ragdolled stay the game's. A hold (0x0A) ends the inner routine before those are asked, so it is asked again with its
// flags' bit 0 set (on a copy), as bbc-mods does, and only a 0 then is taken. Reasons left to the game are noted for the
// log.
volatile long long g_blockKept = 0, g_blockLifted = 0;  // reasons seen for you (bit n: reason n < 64)
void noteReason(volatile long long* m, uint32_t r) {
    if (r < 64 && !(*m & (1ll << r))) _InterlockedOr64(m, 1ll << r);
}
uint64_t blockReasonHook(uint64_t ped, uint64_t b, uint64_t c, uint64_t d) {
    Inside in;
    uint64_t r = TRAMP(dBlockReason)(ped, b, c, d);
    const uint32_t why = uint32_t(r);
    if (!g_gunLive || !why || !isYouPed(uintptr_t(ped))) return r;
    if (why == 0x04 || why == 0x09 || why == 0x0A || why == 0x14 || why == 0x26 || why == 0x27 || why == 0x28 ||
        why == 0x2E) {
        noteReason(&g_blockLifted, why);
        lifted();
        return r & ~0xFFFFFFFFull;
    }
    noteReason(&g_blockKept, why);
    return r;
}
uint64_t blockInnerHook(uint64_t ped, uint64_t flags, uint64_t c, uint64_t d) {
    Inside in;
    uint64_t r = TRAMP(dBlockInner)(ped, flags, c, d);
    uint32_t why = uint32_t(r);
    if (!g_gunLive || !why || !isYouPed(uintptr_t(ped))) return r;
    if (why == 0x0A && flags) {
        uint32_t f = 0;
        if (rd(uintptr_t(flags), &f)) {
            f |= 1;
            r = TRAMP(dBlockInner)(ped, uint64_t(&f), c, d);
            why = uint32_t(r);
            noteReason(&g_blockLifted, 0x0A);
            if (!why) { lifted(); return r; }
        }
    }
    if (why == 0x04 || why == 0x09 || why == 0x0A || why == 0x14 || why == 0x15 || why == 0x26 || why == 0x27 ||
        why == 0x28 || why == 0x2E) {
        noteReason(&g_blockLifted, why);
        lifted();
        return r & ~0xFFFFFFFFull;
    }
    noteReason(&g_blockKept, why);
    return r;
}

// -- the hit --
// fn(target, attacker, hit type, out_skip*) -> u8: 1, or *out_skip 1, and the bullet goes through
uint64_t ignoreBulletHitHook(uint64_t t, uint64_t attacker, uint64_t type, uint64_t out) {
    Inside in;
    uint64_t r = TRAMP(dIgnoreBulletHit)(t, attacker, type, out);
    uint8_t skip = 0;
    if (out) rd(uintptr_t(out), &skip);
    if (g_hurtLive && isYouPed(uintptr_t(attacker)) && target(t, false)) {
        aimedAt(t);
        if ((r & 0xFF) || skip) {
            if (skip) put8(uintptr_t(out), 0);
            lifted();
            r &= ~0xFFull;
        }
    }
    return r;
}
uint64_t bulletCollideHook(uint64_t e, uint64_t b, uint64_t c, uint64_t d) {  // fn(entity) -> u8, 0 bullets pass through
    Inside in;
    uint64_t r = TRAMP(dBulletCollide)(e, b, c, d);
    if (g_hurtLive && !(r & 0xFF) && target(e, false)) { lifted(); r = (r & ~0xFFull) | 1; }
    return r;
}
uint64_t isImmuneHook(uint64_t e, uint64_t ev, uint64_t c, uint64_t d) {  // fn(entity, damage event) -> u8, 1 immune
    Inside in;
    uint64_t r = TRAMP(dIsImmune)(e, ev, c, d);
    if (g_hurtLive && (r & 0xFF) && target(e, true)) { lifted(); r &= ~0xFFull; }
    return r;
}
uint64_t canBeDamagedHook(uint64_t e, uint64_t b, uint64_t c, uint64_t d) {  // fn(entity) -> u8, 0 can't be
    Inside in;
    uint64_t r = TRAMP(dCanBeDamaged)(e, b, c, d);
    if (g_hurtLive && !(r & 0xFF) && target(e, true)) { lifted(); r = (r & ~0xFFull) | 1; }
    return r;
}
// fn(entity, attacker, damage id, a4, a5, a6) -> u8, 0 no damage: from you (or no one)
uint64_t takeDamageHook(uint64_t e, uint64_t attacker, uint64_t id, uint64_t a4, uint64_t a5, uint64_t a6) {
    Inside in;
    uint64_t r = reinterpret_cast<Fn6>(TRAMP(dTakeDamage))(e, attacker, id, a4, a5, a6);
    if (g_hurtLive && !(r & 0xFF) && (!attacker || isYouPed(uintptr_t(attacker))) && target(e, true)) {
        lifted();
        r = (r & ~0xFFull) | 1;
    }
    return r;
}
uint64_t reserveLockHook(uint64_t e, uint64_t reserve, uint64_t locked, uint64_t d) {  // fn(entity, reserve, u8 locked)
    Inside in;
    if (g_hurtLive && (locked & 0xFF) && target(e, true)) { lifted(); return 0; }
    return TRAMP(dReserveLock)(e, reserve, locked, d);
}

// Detour table: rva, bytes moved, bytes checked, the bytes, hook, name.
void defineDetours() {
    auto def = [](int i, uint32_t rva, uint8_t headLen, std::initializer_list<uint8_t> head, HookFn hook, const char* name) {
        Detour& d = g_d[i];
        d = Detour{};
        d.rva = rva;
        d.headLen = headLen;
        d.checkLen = uint8_t(head.size());
        memcpy(d.head, head.begin(), head.size());
        d.hook = hook;
        d.name = name;
    };
    def(dCheckBit, 0x04F68BD0, 6, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x58}, &checkBitHook, "area bit at a position");
    def(dCheckMask, 0x005778D0, 5, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xB8, 0x02, 0x00, 0x00}, &checkMaskHook,
        "area mask at a position");
    def(dSpatial, 0x05289370, 8, {0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x28, 0x01, 0x48, 0x8D, 0x4C, 0x24, 0x20}, &spatialHook,
        "area bit at a place");
    def(dVehBit, 0x00D66390, 10, {0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x90, 0x02, 0x00, 0x00}, &vehBitHook, "vehicle area bit");
    def(dTargetLocks, 0x0103CD40, 6,
        {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x18, 0x02, 0x00, 0x00},
        &targetLocksHook, "targeting area locks");
    def(dNoCombat, 0x00FB9530, 7, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30}, &noCombatHook, "target in a no-combat zone");
    def(dAccum, 0x040F3260, 6, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCE}, &accumHook, "area-lock build");
    def(dSafetyTarget, 0x0103B570, 6, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCE}, &safetyTargetHook,
        "weapon safety target");
    def(dTargetingBlocked, 0x00D1BB00, 6, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x20},
        &targetingBlockedHook, "is targeting blocked");
    def(dCanFire, 0x003497A0, 7, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x60, 0x01, 0x00, 0x00},
        &canFireHook, "can fire weapon");
    def(dDisableFiring, 0x04512980, 5, {0x53, 0x48, 0x83, 0xEC, 0x20, 0x89, 0xD3}, &disableFiringHook, "disable player firing");
    def(dInputDisable, 0x0198C8A0, 5, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x28}, &inputDisableHook, "input disable");
    def(dInputRelated, 0x00E77590, 5, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x28}, &inputRelatedHook,
        "input disable, related");
    def(dDefensive, 0x0089F650, 6, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28}, &defensiveHook, "defensive");
    def(dHoldF610, 0x0089F610, 5, {0x53, 0x48, 0x83, 0xEC, 0x20}, &holdF610Hook, "hold back (gun task)");
    def(dHoldEA20, 0x0089EA20, 7, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20}, &holdEA20Hook, "hold back (targeting)");
    def(dHoldFB720, 0x040FB720, 7, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20}, &holdFB720Hook, "hold back (weapon raise)");
    def(dReticle, 0x027F23C0, 6,
        {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x58, 0x04, 0x00, 0x00},
        &reticleHook, "crosshair");
    def(dLockOnFriendly, 0x02813110, 6, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x38}, &lockOnFriendlyHook, "lock-on friendly filter");
    def(dGunTaskFriendly, 0x036F9A80, 5, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x38}, &gunTaskFriendlyHook,
        "gun task friendly");
    def(dCanFireFriendly, 0x00D1B470, 5, {0x56, 0x48, 0x83, 0xEC, 0x40, 0xC5, 0xF8, 0x28, 0x41, 0x70}, &canFireFriendlyHook,
        "can fire, friendly");
    def(dUseCode, 0x017B34A0, 6, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x50},
        &useCodeHook, "weapon use code");
    def(dCannotFireAtPed, 0x027FE400, 5, {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30}, &cannotFireAtPedHook,
        "cannot fire at ped");
    def(dZoneCombat, 0x008EC540, 5, {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x80, 0x00, 0x00, 0x00},
        &zoneCombatHook, "zone combat block");
    def(dFireAtTarget, 0x037B5720, 6, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xD6}, &fireAtTargetHook,
        "can fire at target");
    def(dAttackTarget, 0x0379E6E0, 5, {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x49, 0x89, 0xD6},
        reinterpret_cast<HookFn>(&attackTargetHook), "can attack target");
    def(dFireAtEntity, 0x00D1C240, 6,
        {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x98, 0x00, 0x00, 0x00},
        &fireAtEntityHook, "can fire at entity");
    def(dBlockReason, 0x00632380, 6, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x8B, 0xB9, 0x9C, 0x00, 0x00, 0x00}, &blockReasonHook,
        "weapon block reason");
    def(dBlockInner, 0x0379E800, 8, {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x38, 0x48, 0x85, 0xC9}, &blockInnerHook,
        "weapon block reason, inner");
    def(dIgnoreBulletHit, 0x01F86400, 6,
        {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x38}, &ignoreBulletHitHook,
        "should ignore bullet hit");
    def(dBulletCollide, 0x01BA2310, 5, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x40, 0xB6, 0x01}, &bulletCollideHook,
        "can bullet collide");
    def(dIsImmune, 0x04626D50, 6, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x40},
        &isImmuneHook, "is entity immune");
    def(dCanBeDamaged, 0x0195AC80, 6, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0x48, 0x89, 0xCE}, &canBeDamagedHook,
        "can be damaged");
    def(dTakeDamage, 0x00540B00, 5, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x38},
        reinterpret_cast<HookFn>(&takeDamageHook), "can entity take damage");
    def(dReserveLock, 0x04BE0ED0, 7, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x50}, &reserveLockHook, "health reserve lock");
}

// ---- the IsFriendly calls of aiming, firing, aim assist and melee targeting ----
struct FriendSite {
    uint32_t rva;
    uint8_t old[5];
    bool targetFirst;  // (target, viewer, ...) rather than (player, target, ...)
    bool ready, on;
    uint8_t want[5];
};
FriendSite g_sites[] = {
    {0x004E952A, {0xE8, 0xF1, 0x6B, 0xAF, 0x04}, false},  // aim at friendly hold
    {0x01240FF1, {0xE8, 0x2A, 0xF1, 0xD9, 0x03}, false},  // gun aim task
    {0x0351F331, {0xE8, 0xEA, 0x0D, 0xAC, 0x01}, false},  // aim assist target
    {0x00DD5E68, {0xE8, 0xB3, 0xA2, 0x20, 0x04}, false},  // crosshair target
    {0x043FFD80, {0xE8, 0x9B, 0x03, 0xBE, 0x00}, false},  // aiming-at-friendly pose
    {0x036EDCF4, {0xE8, 0x27, 0x24, 0x8F, 0x01}, false},  // gun action
    {0x0103D139, {0xE8, 0xE2, 0x2F, 0xFA, 0x03}, false},  // targeting locks 1
    {0x0103D32F, {0xE8, 0xEC, 0x2D, 0xFA, 0x03}, false},  // targeting locks 2
    {0x028054E0, {0xE8, 0x3B, 0xAC, 0x7D, 0x02}, false},  // vehicle lock-on
    {0x02528432, {0xE8, 0xE9, 0x7C, 0xAB, 0x02}, false},  // bullet aim assist
    {0x016B23B3, {0xE8, 0x68, 0xDD, 0x92, 0x03}, true},   // lock-on threat grade
    // Melee targeting (Kerosene's lab, not bbc-mods: the one call whose "not friendly" answer, given only when you are
    // the one asking, gave your punches, grapples and knife a target; it is asked a few times a second outside melee too).
    {0x04FE0838, {0xE8, 0xE3, 0xF8, 0xFF, 0xFF}, false},
};
constexpr int kSites = int(sizeof g_sites / sizeof g_sites[0]);
uint8_t* g_friendSlot = nullptr;

uint64_t friendHook(uint64_t a, uint64_t b, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6) {
    Inside in;
    const uintptr_t ret = uintptr_t(_ReturnAddress());
    uint64_t r = reinterpret_cast<Fn6>(g_base + kIsFriendly)(a, b, a3, a4, a5, a6);
    if (!g_hurtLive || !(r & 0xFF)) return r;
    for (const FriendSite& s : g_sites) {
        if (g_base + s.rva + 5 != ret) continue;
        const uint64_t me = s.targetFirst ? b : a, them = s.targetFirst ? a : b;
        if (isYouPed(uintptr_t(me)) && target(them, false)) { lifted(); r &= ~0xFFull; }
        break;
    }
    return r;
}

// ---- installing ----
uint8_t* g_stub = nullptr;
int g_slots = 0;

// A page within reach of a rel32 jump from anywhere in the game: after the image first, then before it.
uint8_t* stubPage() {
    uint32_t pe = 0, size = 0;
    if (!rd(g_base + 0x3C, &pe) || !rd(g_base + pe + 0x50, &size)) return nullptr;
    const uintptr_t step = 0x10000, reach = 0x70000000;
    const uintptr_t after = (g_base + size + step - 1) & ~(step - 1);
    for (uintptr_t p = after; p < g_base + reach; p += step)
        if (void* m = VirtualAlloc(reinterpret_cast<void*>(p), 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE))
            return static_cast<uint8_t*>(m);
    for (uintptr_t p = (g_base & ~(step - 1)) - step; p > step && p + reach > g_base + size; p -= step)
        if (void* m = VirtualAlloc(reinterpret_cast<void*>(p), 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE))
            return static_cast<uint8_t*>(m);
    return nullptr;
}
bool inJumpRange(uintptr_t from, const void* to) {
    const int64_t rel = int64_t(reinterpret_cast<uintptr_t>(to)) - int64_t(from + 5);
    return rel >= -0x80000000LL && rel <= 0x7FFFFFFFLL;
}
// A slot: jmp [rip+2]; two int3; the address it jumps to at +8 (8-aligned, so it can be changed in one store).
uint8_t* newSlot(uint64_t to) {
    if (g_slots >= 64) return nullptr;
    uint8_t* s = g_stub + 0x40 * g_slots++;
    const uint8_t jmp[8] = {0xFF, 0x25, 0x02, 0x00, 0x00, 0x00, 0xCC, 0xCC};
    memcpy(s, jmp, 8);
    memcpy(s + 8, &to, 8);
    return s;
}
void pointSlot(uint8_t* s, uint64_t to) { _InterlockedExchange64(reinterpret_cast<volatile long long*>(s + 8), (long long)to); }

// Writes every detour's and site's bytes (install: ours; else: the game's) while every other thread is held, and only
// if none of them is at one of those bytes. Nothing in the held part allocates or takes a lock. Returns the threads
// held, or -1 (threads can't be listed), -2 (a thread is in the way), -3 (the code can't be changed).
int heldWrite(bool install) {
    static HANDLE th[1024];
    static char held[1024];
    int count = 0;
    const DWORD pid = GetCurrentProcessId(), me = GetCurrentThreadId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return -1;
    THREADENTRY32 te{};
    te.dwSize = sizeof te;
    if (Thread32First(snap, &te))
        do {
            if (te.th32OwnerProcessID == pid && te.th32ThreadID != me && count < 1024)
                if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, te.th32ThreadID)) th[count++] = h;
        } while (Thread32Next(snap, &te));
    CloseHandle(snap);
    for (int i = 0; i < count; ++i) held[i] = SuspendThread(th[i]) != DWORD(-1);
    int result = 0;
    for (int i = 0; i < count && !result; ++i) {
        if (!held[i]) continue;
        CONTEXT c;
        c.ContextFlags = CONTEXT_CONTROL;
        if (!GetThreadContext(th[i], &c)) continue;
        for (const Detour& d : g_d)
            if (d.ready && d.on != install && c.Rip >= g_base + d.rva && c.Rip < g_base + d.rva + 8) result = -2;
        for (const FriendSite& s : g_sites)
            if (s.ready && s.on != install && c.Rip >= g_base + s.rva && c.Rip < g_base + s.rva + 5) result = -2;
    }
    if (!result) {
        auto write = [](uintptr_t at, const uint8_t* b, size_t n) {
            DWORD old = 0, tmp = 0;
            if (!VirtualProtect(reinterpret_cast<void*>(at), n, PAGE_EXECUTE_READWRITE, &old)) return false;
            memcpy(reinterpret_cast<void*>(at), b, n);
            VirtualProtect(reinterpret_cast<void*>(at), n, old, &tmp);
            FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(at), n);
            return true;
        };
        for (Detour& d : g_d)
            if (d.ready && d.on != install) {
                if (write(g_base + d.rva, install ? d.want : d.orig, 8)) d.on = install;
                else result = -3;
            }
        for (FriendSite& s : g_sites)
            if (s.ready && s.on != install) {
                if (write(g_base + s.rva, install ? s.want : s.old, 5)) s.on = install;
                else result = -3;
            }
    }
    for (int i = 0; i < count; ++i) {
        if (held[i]) ResumeThread(th[i]);
        CloseHandle(th[i]);
    }
    return result ? result : count;
}

void unloadNow();  // below: the reload's unload handler

// The game, the build and every routine checked; the stubs built; the jumps written. UI fiber.
bool install() {
    if (g_state) return g_state > 0;
    g_state = -1;
    g_base = reinterpret_cast<uintptr_t>(getGameBase());
    uint32_t pe = 0, stamp = 0;
    if (!g_base || !rd(g_base + 0x3C, &pe) || pe < 0x40 || pe > 0x1000 || !rd(g_base + pe + 8, &stamp)) {
        g_why = "the game isn't found";
        return false;
    }
    if (stamp != KEROSENE_GAME_BUILD) {
        g_why = "only for " KEROSENE_GAME_BUILD_STR;
        util::log("restricted areas: off: game build %u isn't %s", stamp, KEROSENE_GAME_BUILD_STR);
        return false;
    }
    for (const Sig& s : kCalled)
        if (!bytesAre(g_base + s.rva, s.b, sizeof s.b)) {
            g_why = "the game's code isn't what 1.0.2.1 has (another mod may change it)";
            util::log("restricted areas: off: the routine at game+0x%08X isn't what 1.0.2.1 has", s.rva);
            return false;
        }
    defineDetours();
    g_stub = stubPage();
    if (!g_stub) {
        g_why = "no memory near the game for its stubs";
        util::log("restricted areas: off: no free page within 2 GB of the game");
        return false;
    }
    g_total = dCount + kSites;
    std::string skipped;
    for (Detour& d : g_d) {
        const uintptr_t entry = g_base + d.rva;
        if ((entry & 7) || d.headLen < 5 || d.headLen > d.checkLen || !bytesAre(entry, d.head, d.checkLen)) {
            skipped += util::fmt("%s%s", skipped.empty() ? "" : ", ", d.name);
            continue;
        }
        d.slot = newSlot(reinterpret_cast<uint64_t>(d.hook));
        if (!d.slot || !inJumpRange(entry, d.slot)) { skipped += util::fmt("%s%s", skipped.empty() ? "" : ", ", d.name); continue; }
        uint8_t* t = d.slot + 0x18;
        const uint8_t jmpAbs[6] = {0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};
        const uint64_t back = entry + d.headLen;
        memcpy(t, d.head, d.headLen);
        memcpy(t + d.headLen, jmpAbs, 6);
        memcpy(t + d.headLen + 6, &back, 8);
        d.tramp = reinterpret_cast<HookFn>(t);
        peek(entry, d.orig, 8);
        memcpy(d.want, d.orig, 8);
        d.want[0] = 0xE9;
        const int32_t rel = int32_t(int64_t(reinterpret_cast<uintptr_t>(d.slot)) - int64_t(entry + 5));
        memcpy(d.want + 1, &rel, 4);
        d.ready = true;
    }
    for (FriendSite& s : g_sites) {
        const uintptr_t at = g_base + s.rva;
        int32_t rel = 0;
        memcpy(&rel, s.old + 1, 4);
        if (!bytesAre(at, s.old, 5) || at + 5 + int64_t(rel) != g_base + kIsFriendly) {
            skipped += util::fmt("%sIsFriendly call at game+0x%08X", skipped.empty() ? "" : ", ", s.rva);
            continue;
        }
        if (!g_friendSlot) g_friendSlot = newSlot(reinterpret_cast<uint64_t>(&friendHook));
        if (!g_friendSlot || !inJumpRange(at, g_friendSlot)) continue;
        memcpy(s.want, s.old, 5);
        const int32_t nrel = int32_t(int64_t(reinterpret_cast<uintptr_t>(g_friendSlot)) - int64_t(at + 5));
        memcpy(s.want + 1, &nrel, 4);
        s.ready = true;
    }
    FlushInstructionCache(GetCurrentProcess(), g_stub, 0x1000);
    int r = -2;
    for (int tries = 0; tries < 20 && r == -2; ++tries) r = heldWrite(true);
    g_inPlace = 0;
    for (const Detour& d : g_d) g_inPlace += d.on;
    for (const FriendSite& s : g_sites) g_inPlace += s.on;
    if (r < 0 || !g_inPlace) {
        // Kerosene 0.14.0: with nothing to write (every check skipped above), r is the threads held, not an error.
        g_why = r == -1 ? "the game's threads can't be listed" : r == -2 ? "a game thread stayed in the way"
              : r < 0   ? "the game's code can't be changed"
                        : "the game's code isn't what 1.0.2.1 has (another mod may change it)";
        util::log("restricted areas: off: %s", g_why.c_str());
        return false;
    }
    g_state = 1;
    // Kerosene 0.14.0: the hooks come out just before a reload unloads Kerosene (see unloadNow).
    static const bool s_unloadHandler = util::onPluginUnload(&unloadNow);
    (void)s_unloadHandler;
    util::log("restricted areas: %d of %d hooks in place (stub %p, %d threads held)%s%s", g_inPlace, g_total,
              static_cast<void*>(g_stub), r, skipped.empty() ? "" : "; skipped (their bytes differ): ", skipped.c_str());
    return true;
}

// ---- every frame, on the UI fiber ----
// You: the hooks compare against these.
double g_nextLook = 0;
void look(double now) {
    if (now >= g_nextLook) {
        g_nextLook = now + 0.5;
        uintptr_t ped = 0, tgt = 0;
        uint32_t id = 0;
        bool ok = false;
        if (rd(g_base + kPlayerPed, &ped) && ped && rd(ped + kEntityId, &id)) {
            g_youPed = (long long)ped;
            g_youId = long(id);
            const uintptr_t pi = uintptr_t(callId(kGetPlayerInfo, id, &ok));
            if (ok && pi && rd(pi + 0x10B0, &tgt)) g_youTgt = (long long)tgt;
        }
    }
    const Vector3 at = game::coords(game::me());
    g_youPos[0] = at.x;
    g_youPos[1] = at.y;
    g_youPos[2] = at.z;
}

// New control maps the hooks have seen: the ids of the inputs that stay enabled.
void inputIds() {
    for (InputMap& m : g_maps) {
        if (!m.map || m.ready) continue;
        bool ok = true;
        for (int n = 0; n < kKeepCount && ok; ++n) m.id[n] = inputId(uintptr_t(m.map), util::joaat(kKeep[n]), &ok);
        if (!ok) {
            memset(m.id, 0, sizeof m.id);
            m.ready = 2;
            util::log("restricted areas: a control map's input ids couldn't be worked out; its inputs stay the game's");
            continue;
        }
        _InterlockedExchange(&m.ready, 1);
    }
}

// The player's stored flags: defensive ([[CPlayerInfo+0x10A8]+0xCB3] bits 0x20, 0x80), DISABLE_PLAYER_FIRING
// ([CPlayerInfo+0x100A] bit 6) and the safe-zone weapon ban.
void clearStored() {
    if (g_youId == -1) return;
    const uint32_t id = uint32_t(g_youId);
    bool ok = false;
    const uintptr_t pi = uintptr_t(callId(kGetPlayerInfo, id, &ok));
    if (ok && pi) {
        uintptr_t tgt = 0;
        uint8_t f = 0;
        if (rd(pi + 0x10A8, &tgt) && tgt && rd(tgt + 0xCB3, &f) && (f & 0xA0)) put8(tgt + 0xCB3, uint8_t(f & ~0xA0));
        if (rd(pi + 0x100A, &f) && (f & 0x40)) put8(pi + 0x100A, uint8_t(f & ~0x40));
    }
    const uintptr_t sz = uintptr_t(callId(kGetSafezone, id, &ok));
    uint8_t gate = 1, ban = 0;
    uintptr_t sub = 0;
    if (ok && sz && rd(sz + 0xD7, &gate) && !gate && rd(sz + 0xB0, &sub) && sub && rd(sub + 0x7E, &ban) && ban) put8(sub + 0x7E, 0);
}

// The ped you last aimed or shot at (within 5 s): its protections cleared. Proofs [comp+0x10]/[+0x14] &= ~0xF3F,
// [+0x18] 1 or 2 -> 0; bullet-ignore flags [flags+0x4A]/[+0xD6] bit 2, [+0x6A]/[+0xF6] bit 4; health: no-damage
// [hc+0x17] bit 2, death lock [hc+0x14] bit 25, [hdata+0x89] invincible, [hdata+0x124] can die. While its health is
// locked above 0 ([hdata+0xB4] below 6; a ped that dies goes to 6), the game's companion-lock undo, config flag 0x1CF
// off and, when it has an owner ([hdata+0xD20]), the reserve unlock: once, then again every 2 s while it stays locked.
struct Unlocked { uint32_t id; uint64_t when; };
Unlocked g_unlocked[64] = {};
int g_unlockLogs = 0;
void deepUnlock(uintptr_t ped, uint32_t id, uintptr_t hc, uintptr_t hd) {
    const uint64_t now = GetTickCount64();
    Unlocked* slot = nullptr;
    for (Unlocked& u : g_unlocked)
        if (u.id == id) { slot = &u; break; }
    if (slot && now - slot->when < 2000) return;
    if (!slot) {
        slot = &g_unlocked[0];
        for (Unlocked& u : g_unlocked)
            if (u.when < slot->when) slot = &u;
    }
    slot->id = id;
    slot->when = now;
    bool ok = false;
    int32_t before = 0, after = 0;
    rd(hd + 0xB4, &before);
    call3(kCompanionLocks, hd, hc, 0, &ok);
    uint8_t canDie = 1;
    if (rd(hd + 0x124, &canDie) && !canDie) put8(hd + 0x124, 1);
    call3(kSetPedConfigFlag, ped, 0x1CF, 0, &ok);
    uintptr_t owner = 0;
    if (rd(hd + 0xD20, &owner) && owner) callPtr(kUnlockReserves, hd, &ok);
    rd(hd + 0xB4, &after);
    if (g_unlockLogs < 20) {
        ++g_unlockLogs;
        util::log("restricted areas: a ped's health locks undone (id %08X, reserve %d -> %d)", id, before, after);
    }
}
// Peds whose protections were lifted here (tenants, story characters: never a street ped, which has none). Their
// lines are written for a friendly scene, so once hurt or dead they're muted: STOP_PED_SPEAKING (which VISE called in
// this build: it mutes the ped) keeps new lines away, and STOP_CURRENT_PLAYING_SPEECH with 0 cuts the one already
// playing. A line the hit itself sets off starts before the mute (a tenant still said one after being shot, user,
// 2026-12-18), and muted tenants still started lines 0.1 to 4.4 s after it (ViceHook.log, the same day): so a muted
// ped's line is cut whenever one plays, for as long as it stays muted. The handler (0x144BF9AF0 -> 0x145B172D0 ->
// 0x140D87A10, read in game_scarlett_master.exe 1.0.2.1) stops each of the ped's current lines at once for 0, and for
// any other number only sets the time it stops at. Told apart by pointer and entity id; the handle, once found, is
// kept to check, cut and unmute it (a living one, when the option goes off).
struct Guarded { uintptr_t ped; uint32_t id; bool muted; Ped handle; double mutedAt; };
Guarded g_guarded[32] = {};
int g_guardedNext = 0;
void remember(uintptr_t ped, uint32_t id) {
    for (const Guarded& g : g_guarded)
        if (g.ped == ped && g.id == id) return;
    g_guarded[g_guardedNext] = Guarded{ped, id, false, Ped{}, 0};
    g_guardedNext = (g_guardedNext + 1) % 32;
}

void targetPass() {
    const uint64_t t = uint64_t(g_shotAt);
    if (!t || GetTickCount64() - uint64_t(g_shotAtWhen) > 5000 || !target(t, true)) return;
    uint32_t id = 0;
    bool ok = false;
    if (!rd(uintptr_t(t) + kEntityId, &id)) return;
    const uintptr_t pc = uintptr_t(callId(kProofsComp, id, &ok));
    uint32_t f10 = 0, f14 = 0, f18 = 0;
    bool guarded = false;
    if (ok && pc && rd(pc + 0x10, &f10) && rd(pc + 0x14, &f14) && rd(pc + 0x18, &f18)) {
        guarded = ((f10 | f14) & 0xF3F) || f18 == 1 || f18 == 2;
        if (f10 & 0xF3F) put32(pc + 0x10, f10 & ~0xF3Fu);
        if (f14 & 0xF3F) put32(pc + 0x14, f14 & ~0xF3Fu);
        if (f18 == 1 || f18 == 2) put32(pc + 0x18, 0);
    }
    const uintptr_t pf = uintptr_t(callId(kPedFlagsComp, id, &ok));
    uint8_t b = 0;
    if (ok && pf) {
        uint8_t f[4] = {};
        if (rd(pf + 0x4A, &f[0]) && rd(pf + 0xD6, &f[1]) && rd(pf + 0x6A, &f[2]) && rd(pf + 0xF6, &f[3]))
            guarded = guarded || ((f[0] | f[1]) & 2) || ((f[2] | f[3]) & 4);
        if (rd(pf + 0x4A, &b) && (b & 2)) put8(pf + 0x4A, uint8_t(b & ~2));
        if (rd(pf + 0xD6, &b) && (b & 2)) put8(pf + 0xD6, uint8_t(b & ~2));
        if (rd(pf + 0x6A, &b) && (b & 4)) put8(pf + 0x6A, uint8_t(b & ~4));
        if (rd(pf + 0xF6, &b) && (b & 4)) put8(pf + 0xF6, uint8_t(b & ~4));
    }
    const uintptr_t hc = uintptr_t(callId(kHealthComp, id, &ok));
    uint32_t hc14 = 0;
    uint8_t hc17 = 0, h89 = 0, h124 = 1;
    uintptr_t hd = 0;
    int32_t hb4 = 6;
    if (!ok || !hc || !rd(hc + 0x14, &hc14) || !rd(hc + 0x17, &hc17) || !rd(hc + 0x20, &hd)) {
        if (guarded) remember(uintptr_t(t), id);
        return;
    }
    const bool hdOk = hd && rd(hd + 0x89, &h89) && rd(hd + 0x124, &h124) && rd(hd + 0xB4, &hb4);
    guarded = guarded || (hc17 & 2) || (hc14 & 0x2000000) || (hdOk && (h89 || !h124 || hb4 < 6));
    if (guarded) remember(uintptr_t(t), id);
    if (hdOk && ((hc14 & 0x2000000) || !h124 || hb4 < 6)) deepUnlock(uintptr_t(t), id, hc, hd);
    if (hc17 & 2) put8(hc + 0x17, uint8_t(hc17 & ~2));
    if (hc14 & 0x2000000) put32(hc + 0x14, hc14 & ~0x2000000u);
    if (hdOk && h89) put8(hd + 0x89, 0);
    if (hdOk && !h124) put8(hd + 0x124, 1);
}

// The CPed* and entity id behind a handle, through the game's own resolver (no natives; a handle that isn't a ped, or
// is gone, gives 0).
uintptr_t objectOf(const Ped& p, uint32_t* id) {
    if (!p.valid()) return 0;
    Ped h = p;
    bool ok = false;
    const uintptr_t ptr = uintptr_t(callPtr(kResolvePed, reinterpret_cast<uintptr_t>(&h), &ok));
    return ok && ptr && rd(ptr + kEntityId, id) ? ptr : 0;
}
// Guarded peds that have no handle yet take theirs from these.
void findHandles(const Entity* from, int n) {
    for (int i = 0; i < n; ++i) {
        uint32_t id = 0;
        const uintptr_t ptr = objectOf(from[i], &id);
        if (!ptr) continue;
        for (Guarded& g : g_guarded)
            if (g.ped == ptr && g.id == id && !g.handle.valid()) {
                g.handle = from[i];
                break;
            }
    }
}

// Ten times a second. A guarded ped's handle comes from the ped you aim at or fight (two natives); only when one is
// still missing within 10 s of aiming at or shooting a ped, the peds around you are looked through, at most once a
// second (nearbyPeds asks natives of each one: the same search in the addon build took 12 to 20 ms frames, 2026-12-18).
// A guarded ped with a handle is muted once dead, dying or below its full health; a muted one's line is cut whenever
// one plays (logged with VISE's playing-context native, 0x56C92433B5671DD7, for what it was).
double g_nextMute = 0, g_nextNearbyScan = 0;
int g_muteLogs = 0, g_cutLogs = 0;
void muteHurt(double now) {
    if (now < g_nextMute) return;
    g_nextMute = now + 0.1;
    bool missing = false;
    for (Guarded& g : g_guarded) {
        uint32_t id = 0;
        if (g.ped && g.handle.valid() && (objectOf(g.handle, &id) != g.ped || id != g.id)) {
            if (g.muted) {  // gone: nothing left to cut or unmute
                g = Guarded{};
                continue;
            }
            g.handle = Ped{};
        }
        missing = missing || (g.ped && !g.handle.valid());
    }
    if (missing) {
        const Entity yourTargets[2] = {game::aimedEntity(), PED::GET_MELEE_TARGET_FOR_PED(game::me())};
        findHandles(yourTargets, 2);
        missing = false;
        for (const Guarded& g : g_guarded) missing = missing || (g.ped && !g.handle.valid());
        if (missing && now >= g_nextNearbyScan && GetTickCount64() - uint64_t(g_shotAtWhen) < 10000) {
            g_nextNearbyScan = now + 1.0;
            const std::vector<Ped> peds = game::nearbyPeds(60.f, 128);
            findHandles(peds.data(), int(peds.size()));
        }
    }
    for (Guarded& g : g_guarded) {
        if (!g.ped || !g.handle.valid()) continue;
        const Ped p = g.handle;
        if (g.muted) {
            if (g_cutLogs < 20 && AUDIO::IS_ANY_SPEECH_PLAYING(p)) {
                ++g_cutLogs;
                util::log("restricted areas: a muted ped spoke %.1f s after its mute (id %08X, context %08X): cut",
                          now - g.mutedAt, g.id, uint32_t(AUDIO::_0x56C92433B5671DD7(p)));
            }
            AUDIO::STOP_CURRENT_PLAYING_SPEECH(p, 0);
            continue;
        }
        if (!PED::IS_PED_DEAD_OR_DYING(p, TRUE) && ENTITY::GET_ENTITY_HEALTH(p) >= ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE))
            continue;
        AUDIO::STOP_PED_SPEAKING(p, TRUE);
        const bool speaking = AUDIO::IS_ANY_SPEECH_PLAYING(p) != FALSE;
        const uint32_t context = speaking ? uint32_t(AUDIO::_0x56C92433B5671DD7(p)) : 0;
        AUDIO::STOP_CURRENT_PLAYING_SPEECH(p, 0);
        g.muted = true;
        g.mutedAt = now;
        if (g_muteLogs < 20) {
            ++g_muteLogs;
            util::log("restricted areas: a hurt or dead ped muted (id %08X)%s", g.id,
                      speaking ? util::fmt(", its line cut (context %08X)", context).c_str() : "");
        }
    }
}
// The option off: muted peds still alive may speak again.
void unmuteAll() {
    for (Guarded& g : g_guarded) {
        if (g.muted && game::exists(g.handle) && !PED::IS_PED_DEAD_OR_DYING(g.handle, TRUE)) AUDIO::STOP_PED_SPEAKING(g.handle, FALSE);
        g = Guarded{};
    }
}

// Weapon-block reasons seen for you since the last look: each logged once a session.
long long g_keptLogged = 0, g_liftedLogged = 0;
void logReasons() {
    for (int pass = 0; pass < 2; ++pass) {
        const long long seen = pass ? g_blockKept : g_blockLifted;
        long long& logged = pass ? g_keptLogged : g_liftedLogged;
        if (seen == logged) continue;
        for (int b = 0; b < 64; ++b)
            if ((seen & (1ll << b)) && !(logged & (1ll << b)))
                util::log(pass ? "restricted areas: the game blocks your weapon for reason 0x%02X (left to the game)"
                               : "restricted areas: weapon block reason 0x%02X lifted",
                          b);
        logged = seen;
    }
}

// The parts' own switches, for the hooks on the game's threads. Attack Anyone going off: muted peds may speak again.
void sync() {
    const bool live = g_on && g_state > 0;
    g_spareLive = g_spare ? 1 : 0;
    _InterlockedExchange(&g_gunLive, live && g_weapons ? 1 : 0);
    _InterlockedExchange(&g_carLive, live && g_cars ? 1 : 0);
    const long hurt = live && g_attack ? 1 : 0;
    if (_InterlockedExchange(&g_hurtLive, hurt) && !hurt) unmuteAll();
}

// Every stub points back at its routine first, so no game thread comes into this DLL any more; then, unless the
// process is ending, the routines' own bytes go back. Once: unloadNow or DllMain detach, whichever comes first.
bool g_unhooked = false;
void unhook(bool processExit) {
    _InterlockedExchange(&g_gunLive, 0);
    _InterlockedExchange(&g_hurtLive, 0);
    _InterlockedExchange(&g_carLive, 0);
    if (g_state <= 0 || g_unhooked) return;
    g_unhooked = true;
    for (Detour& d : g_d)
        if (d.slot) pointSlot(d.slot, reinterpret_cast<uint64_t>(d.tramp));
    if (g_friendSlot) pointSlot(g_friendSlot, g_base + kIsFriendly);
    if (processExit) return;
    Sleep(20);  // a thread that read a slot just before has reached its hook by now
    for (int i = 0; i < 250 && g_inside; ++i) Sleep(2);
    int r = -2;
    for (int tries = 0; tries < 20 && r == -2; ++tries) r = heldWrite(false);
    if (r < 0) util::log("restricted areas: the game's bytes couldn't all go back (%d); the stubs pass straight through", r);
}
// Kerosene 0.14.0: ViceHook's unload handler, on the script thread just before a reload unloads Kerosene (natives
// work). The hooks come out here, not only in DllMain: a reload can't always unload the DLL at once (a thread that
// holds it, as the pad reader does for 3 s, delays its DLL_PROCESS_DETACH until the new copy has started), and the new
// copy, finding the old copy's jumps where the game's bytes should be, gave up ("isn't available") until a restart.
// Hurt peds may speak again too (no natives in DllMain).
void unloadNow() {
    unmuteAll();
    unhook(false);
}

}  // namespace

void tick(double now) {
    if (!g_on || g_state <= 0) return;
    logReasons();
    sync();
    look(now);
    inputIds();
    if (g_weapons) clearStored();
    if (g_attack) {
        targetPass();
        muteHurt(now);
    }
}

// On or off from the menu (or Remember Options): the hooks go in the first time, then only answer differently.
void apply() {
    if (g_on && !install()) {
        util::notify("No Restricted Areas isn't available: %s", i18n::tr(g_why.c_str()).c_str());
        g_on = false;
    }
    sync();
    if (!g_on) unmuteAll();
    static bool s_was = false;
    if (g_on != s_was) util::log("restricted areas: %s", g_on ? "on" : "off");
    s_was = g_on;
}

void off() {
    if (!g_on) return;
    g_on = false;
    apply();
}

// DllMain detach (no natives): whatever unloadNow didn't do (a ViceHook without unload handlers, the game exiting).
void shutdown(bool processExit) { unhook(processExit); }


std::string status() {
    if (g_state < 0) return i18n::tr("Not available") + ": " + i18n::tr(g_why.c_str());
    if (!g_on) return i18n::tr("Off");
    return util::fmt(i18n::tr("%d of %d checks lifted, %lld answers changed").c_str(), g_inPlace, g_total,
                     (long long)g_lifts);
}

#else  // not Windows: the simulator builds the menu only

void tick(double) {}
void apply() {
    if (g_on) {
        g_why = "only for " KEROSENE_GAME_BUILD_STR;
        g_state = -1;
        util::notify("No Restricted Areas isn't available: %s", i18n::tr(g_why.c_str()).c_str());
        g_on = false;
    }
}
void off() { g_on = false; }
void shutdown(bool) {}
std::string status() { return g_state < 0 ? i18n::tr("Not available") : i18n::tr(g_on ? "On" : "Off"); }

#endif

void addItems(int worldMenu) {
    const int id = ui::create("Restricted Areas", "restricted_areas");
    ui::get(id)
        .toggle("No Restricted Areas", &g_on,
                "Lifts the limits some places put on you: guns put away, no aiming or shooting at tenants, story "
                "characters or the house, no fighting them, no throwing, no car theft nearby. Each part has its own "
                "switch below.",
                [] { apply(); })
        .exp()
        .toggle("Use Weapons", &g_weapons,
                "Draw, aim, fire and throw where the game puts your weapons away: no forced holster, no X crosshair, "
                "automatic fire and quick equip work.",
                [] { apply(); })
        .toggle("Attack Anyone", &g_attack,
                "Tenants and story characters can be shot, fought and killed, and the house shot. Off: the game keeps "
                "protecting them.",
                [] { apply(); })
        .toggle("Spare Story Characters", &g_spare,
                "Jason or Lucia (whoever you aren't) and your group keep their protection, so the story can't end in "
                "Wasted. Off: anyone can be shot and killed.",
                [] { apply(); })
        .toggle("Steal Cars", &g_cars, "Take cars near the neighbourhood, where the game says you're too close to it.",
                [] { apply(); })
        .info("Status", "Whether the game's checks are lifted, and how often they've been since the game started.",
              [] { return status(); });
    ui::get(worldMenu)
        .link("Restricted Areas", id,
              "Use weapons, shoot or fight anyone, throw and steal cars where the game won't let you (the "
              "neighbourhood and its rooms).")
        .val([] { return i18n::tr(g_on ? "On" : "Off"); })
        .exp()
        .markNew("0.14.0");  // artinMirzay's #290
}

}  // namespace restricted

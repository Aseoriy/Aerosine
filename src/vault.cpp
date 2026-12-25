// Kerosene - Open Nearest Vault (World): the nearest bank vault door within 10 m swings open.
//
// Research: OpenVault by S3RAPH-1M (https://github.com/S3RAPH-1M/OpenVault, CC BY-NC-ND 4.0, used as research only, no
// code taken). It found which doors are vaults and how the game opens a door it keeps locked, on game build 1.0.2.1:
//
//   finding the doors   the game's object pool (image+0x0ABBE2E8 -> pool: +0x00 data, +0x08 element size, +0x0C count,
//                       +0x28 a uint32 flag per slot, +0x30 the mask a live slot has all of). An object's position is at
//                       +0x70 (x, y, z floats, then two int16 that add 32 m steps to x and y), its model at +0x20 (whose
//                       +0x5C is the model id: the game's model-info lookup gives the info, whose +0x60 is the 64-bit
//                       model hash) and its entity id at +0x9C. The local player's entity is at image+0x0AB56E38 (the
//                       same one wallet.cpp uses). Two model hashes are the vault doors seen so far.
//   opening one         the door component (the game's lookup by entity id); its +0x40 is the door's lock, +0x7E its
//                       kind (3: hinged). Every flag layer 0-10 of the lock is set to "unlocked" and layer 11 to
//                       "override", then a shut door is swung away from you and its open ratio set to fully open (one
//                       already ajar is just set fully open, on its own side).
//
// Kerosene's code is its own: one press, the nearest vault door only, every routine's first bytes checked against
// 1.0.2.1 before the first use, every read and call guarded. A fault in one of the game's routines stops that press
// and switches the action off for as long as this Kerosene stays loaded (a restart, or ViceHook reloading Kerosene,
// checks the routines again). A fault partway through opening is not undone: the door may be left with some lock layers
// changed and not fully open; the game's own door code puts it right as it does for any door. A read that faults is
// only a stale object slot and is skipped. Game build 1.0.2.1 only. Credit: README and release\THIRD-PARTY.txt.
#include "kerosene.h"

#include <cmath>
#include <cstring>

namespace vault {
namespace {
constexpr float kRadius = 10.0f;  // metres around you
constexpr uint64_t kVaultModels[] = {0x88F8E77793317CE0ull, 0xEE9320A659DC5F42ull};

#if defined(_WIN32) && defined(_MSC_VER)
constexpr uint64_t kObjectPoolRva = 0x0ABBE2E8;
constexpr uint64_t kPlayerRva = 0x0AB56E38;
constexpr uint64_t kDoorCompRva = 0x04FBBE70;     // comp* (uint32 entity id)
constexpr uint64_t kSetLayerRva = 0x01360120;     // void (lock*, uint32 layer, const uint32 value[3], uint32)
constexpr uint64_t kSwingAwayRva = 0x03AE8940;    // void (comp*, float, uint32, uint32)
constexpr uint64_t kSetRatioRva = 0x005E8200;     // void (lock*, float ratio, uint32 force, uint32)
constexpr uint64_t kGetRatioRva = 0x03AE9520;     // float (comp*)
constexpr uint64_t kModelInfoRva = 0x04E929D0;    // info* (uint32 model id)
constexpr uint64_t kPosOff = 0x70, kModelOff = 0x20, kIdOff = 0x9C, kModelIdOff = 0x5C, kInfoHashOff = 0x60;
constexpr uint64_t kLockOff = 0x40, kKindOff = 0x7E;
constexpr uint8_t kHinged = 3;

struct Sig { uint64_t rva; uint8_t b[16]; };
const Sig kSigs[] = {
    {kDoorCompRva, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x08, 0x00, 0x75, 0x23, 0x81, 0xE1}},
    {kSetLayerRva, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x58}},
    {kSwingAwayRva, {0x48, 0x83, 0xEC, 0x48, 0x48, 0x8B, 0x05, 0xED, 0xE4, 0x06, 0x07, 0x48, 0x85, 0xC0, 0x74, 0x39}},
    {kSetRatioRva, {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x48, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x30, 0xC5, 0xF8}},
    {kGetRatioRva, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20, 0x48, 0x89, 0xCE, 0x48}},
    {kModelInfoRva, {0x81, 0xE1, 0xFF, 0xFF, 0x3F, 0x00, 0x81, 0xF9, 0xFF, 0xFF, 0x3F, 0x00, 0x74, 0x3B, 0x48, 0x8B}},
};
using DoorCompFn = uint64_t(__fastcall*)(uint32_t id);
using SetLayerFn = void(__fastcall*)(uint64_t lock, uint32_t layer, const uint32_t* value, uint32_t);
using SwingAwayFn = void(__fastcall*)(uint64_t comp, float amount, uint32_t, uint32_t);
using SetRatioFn = void(__fastcall*)(uint64_t lock, float ratio, uint32_t force, uint32_t);
using GetRatioFn = float(__fastcall*)(uint64_t comp);
using ModelInfoFn = uint64_t(__fastcall*)(uint32_t id);

uint64_t g_base = 0;
int g_state = 0;  // 0 unchecked, 1 ready, -1 not this build, -2 one of the game's routines faulted (off until reloaded)

// ---- guarded memory and calls (no C++ objects in these: SEH rules) ------------------------------------------------
bool peek(uint64_t at, void* out, size_t n) {
    if (at < 0x10000) return false;
    __try {
        memcpy(out, reinterpret_cast<const void*>(at), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <class T> bool rd(uint64_t at, T* out) { return peek(at, out, sizeof(T)); }

bool callDoorComp(uint32_t id, uint64_t* out) {
    __try {
        *out = reinterpret_cast<DoorCompFn>(g_base + kDoorCompRva)(id);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_state = -2;
        return false;
    }
}
bool callModelInfo(uint32_t id, uint64_t* out) {
    __try {
        *out = reinterpret_cast<ModelInfoFn>(g_base + kModelInfoRva)(id);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_state = -2;
        return false;
    }
}
bool callGetRatio(uint64_t comp, float* out) {
    __try {
        *out = reinterpret_cast<GetRatioFn>(g_base + kGetRatioRva)(comp);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_state = -2;
        return false;
    }
}
// Every lock layer 0-10 "unlocked", layer 11 "override", then the door fully open (swung away first when it's shut).
bool callOpen(uint64_t comp, uint64_t lock, float ratio) {
    static const uint32_t kUnlocked[3] = {0, 0, 1}, kOverride[3] = {1, 0, 0};
    __try {
        const auto setLayer = reinterpret_cast<SetLayerFn>(g_base + kSetLayerRva);
        for (uint32_t layer = 0; layer <= 10; ++layer) setLayer(lock, layer, kUnlocked, 0);
        setLayer(lock, 11, kOverride, 0);
        const auto setRatio = reinterpret_cast<SetRatioFn>(g_base + kSetRatioRva);
        if (std::fabs(ratio) < 0.05f) {
            reinterpret_cast<SwingAwayFn>(g_base + kSwingAwayRva)(comp, 1.0f, 1, 7);
            setRatio(lock, 1.0f, 0, 7);
        } else {
            setRatio(lock, ratio < 0 ? -1.0f : 1.0f, 0, 7);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_state = -2;
        return false;
    }
}

bool ready() {
    if (g_state) return g_state > 0;
    g_state = -1;
    if (getGameVersion() != KEROSENE_GAME_BUILD) return false;
    g_base = reinterpret_cast<uint64_t>(getGameBase());
    if (!g_base) return false;
    for (const Sig& s : kSigs) {
        uint8_t got[16];
        if (!peek(g_base + s.rva, got, sizeof got) || memcmp(got, s.b, sizeof got) != 0) {
            util::log("vault: the game's door code at +0x%llX isn't 1.0.2.1's: Open Nearest Vault is off",
                      (unsigned long long)s.rva);
            return false;
        }
    }
    g_state = 1;
    return true;
}

// An object's position: three floats, then two int16 that add 32 m steps to x and y.
bool position(uint64_t e, float out[3]) {
    uint8_t b[16];
    if (!peek(e + kPosOff, b, sizeof b)) return false;
    float f[3];
    int16_t lo, hi;
    memcpy(f, b, 12);
    memcpy(&lo, b + 12, 2);
    memcpy(&hi, b + 14, 2);
    out[0] = f[0] + lo * 32.0f;
    out[1] = f[1] + hi * 32.0f;
    out[2] = f[2];
    for (int i = 0; i < 3; ++i)
        if (!std::isfinite(out[i]) || std::fabs(out[i]) > 1e6f) return false;
    return true;
}

bool isVault(uint64_t e) {
    uint64_t model = 0, info = 0, hash = 0;
    uint32_t id = 0;
    if (!rd(e + kModelOff, &model) || model < 0x10000 || !rd(model + kModelIdOff, &id)) return false;
    if (!callModelInfo(id, &info) || info < 0x10000 || !rd(info + kInfoHashOff, &hash)) return false;
    for (uint64_t m : kVaultModels)
        if (hash == m) return true;
    return false;
}

// The nearest vault door within kRadius of you (0: none); *dist its distance.
uint64_t nearest(float* dist) {
    uint64_t player = 0, pool = 0, data = 0, flags = 0;
    uint32_t elem = 0, count = 0, mask = 0;
    float me[3];
    if (!rd(g_base + kPlayerRva, &player) || !position(player, me)) return 0;
    if (!rd(g_base + kObjectPoolRva, &pool) || !rd(pool + 0x00, &data) || !rd(pool + 0x08, &elem) ||
        !rd(pool + 0x0C, &count) || !rd(pool + 0x28, &flags) || !rd(pool + 0x30, &mask))
        return 0;
    if (data < 0x10000 || flags < 0x10000 || elem < 0xA0 || elem > 0x4000 || count < 0x40 || count > 0x8000) {
        util::log("vault: the object pool doesn't look right (element 0x%X, count %u)", elem, count);
        return 0;
    }
    uint64_t best = 0;
    float bestD2 = kRadius * kRadius;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t fl = 0;
        if (!rd(flags + i * 4ull, &fl) || (~fl & mask)) continue;  // a free slot
        const uint64_t e = data + uint64_t(i) * elem;
        uint64_t vt = 0;
        float p[3];
        if (!rd(e, &vt) || vt < 0x10000 || !position(e, p)) continue;
        const float d2 = (p[0] - me[0]) * (p[0] - me[0]) + (p[1] - me[1]) * (p[1] - me[1]) + (p[2] - me[2]) * (p[2] - me[2]);
        if (d2 > bestD2) continue;
        const bool vault = isVault(e);
        if (g_state < 0) return 0;  // the model-info routine faulted: stop the scan
        if (!vault) continue;
        best = e;
        bestD2 = d2;
    }
    *dist = std::sqrt(bestD2);
    return best;
}

// One of the game's routines faulted (now or on an earlier press): say so, and that it's off until a restart.
void faulted(uint64_t door) {
    if (door)
        util::log("vault: the game's door code faulted on door 0x%llX: Open Nearest Vault is off until a restart",
                  (unsigned long long)door);
    else
        util::log("vault: the game's door code faulted earlier: Open Nearest Vault is off until a restart");
    util::notify("Open Nearest Vault: the game's door code faulted (off until you restart)");
}
#endif
}  // namespace

void openNearest() {
#if defined(_WIN32) && defined(_MSC_VER)
    if (!game::exists(game::me())) {
        util::log("vault: no player right now");
        return util::notify("Open Nearest Vault: no player right now");
    }
    if (g_state == -2) return faulted(0);
    if (!ready()) {
        util::log("vault: not game build 1.0.2.1 (or its door code differs): nothing done");
        return util::notify("Open Nearest Vault: needs game build 1.0.2.1");
    }
    float dist = 0;
    const uint64_t door = nearest(&dist);
    if (g_state == -2) return faulted(0);
    if (!door) {
        util::log("vault: no vault door within 10 m");
        return util::notify("No vault door within 10 m");
    }
    uint32_t id = 0;
    uint64_t comp = 0, lock = 0;
    uint8_t kind = 0;
    const bool found = rd(door + kIdOff, &id) && callDoorComp(id, &comp);
    if (g_state == -2) return faulted(door);
    if (!found || comp < 0x10000 || !rd(comp + kLockOff, &lock) || lock < 0x10000 || !rd(comp + kKindOff, &kind)) {
        util::log("vault: door 0x%llX (%.1f m) has no usable door component", (unsigned long long)door, dist);
        return util::notify("This vault door can't be opened");
    }
    if (kind != kHinged) {
        util::log("vault: door 0x%llX is of kind %u, not hinged: left alone", (unsigned long long)door, kind);
        return util::notify("This vault door can't be opened");
    }
    float ratio = 0;
    if (!callGetRatio(comp, &ratio)) return faulted(door);
    if (!std::isfinite(ratio)) ratio = 0;
    if (std::fabs(ratio) >= 0.97f) {
        util::log("vault: door 0x%llX (%.1f m) is already open (ratio %.2f)", (unsigned long long)door, dist, ratio);
        return util::notify("The vault is already open");
    }
    if (!callOpen(comp, lock, ratio)) return faulted(door);
    util::log("vault: opened door 0x%llX, %.1f m away (open ratio was %.2f)", (unsigned long long)door, dist, ratio);
    util::notify("Vault opened");
#else
    util::log("vault: not a Windows game build: nothing done");
    util::notify("Open Nearest Vault: needs game build 1.0.2.1");
#endif
}
}  // namespace vault

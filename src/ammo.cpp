// Kerosene - Remove All Ammo and Refill All Ammo through the game's own ammo records (Weapons > Ammo).
//
// 0.12.1, from Gamen0ut's pull request #120 (the research, the layout and the method are his: research/ammo/NOTES.md),
// for issue #115.
//
// On 1.0.2.1 the ammo natives can't be trusted: _REMOVE_ALL_PED_AMMO and SET_PED_AMMO_BY_TYPE 0 did nothing, and
// SET_AMMO_IN_CLIP faulted and crashed the game (#115); once a weapon's record was emptied, SET_PED_AMMO_BY_TYPE didn't
// fill it again either (by-type stayed 0 after setting 100). The research (2026-12-12, Vodka, a Girardi ES9 and a Duke
// 556) found where the game keeps each weapon's ammo:
//
//   ammo record   rec-0xC magazine size, rec-4 rounds in the magazine, rec+0 the TOTAL (magazine + spare: the HUD shows
//                 magazine / total - magazine). Total = magazine gave "25 / 0", both 0 gave "0 / 0".
//   weapon pool   objects 0x11D0 apart in one block of mapped memory, of several classes (image+0x65FB960 for the
//                 Girardi ES9, image+0x6650250 for the Duke 556). In each one O: O+0xE90 the weapon's hash, O+0x119A a
//                 16-bit copy of the total, O+0x11A8 a pointer to the ammo record - 0x10, O+0x11C8 the owner (a component
//                 of the character's weapon object); owner-0x70 is that character's entity: for your own weapons the
//                 value of image+0xAB56E38 (the local player's entity, as wallet.cpp uses it).
//
// The pool has no fixed address, so the first Remove All Ammo of a session searches writable memory, private and
// mapped (a search of private memory alone missed it), for an object of either known class (in place, 16-byte steps,
// about 4 ms of each frame on the worker fiber), and walks the pool from it by the stride. Only objects whose owner is
// the player's are touched; every value is checked before it's written, and each write is a compare-and-swap of the
// value read (under SEH). Game build 1.0.2.1 only.
//
// Throwables (grenades, molotovs, sticky bombs) are left alone: at 0 the game takes the item away, so emptying them
// would remove them rather than leave an empty weapon.
//
// Changes from #120 on merge (0.12.1):
//  * The search goes on past a find whose pool holds none of your weapons, and takes either known class (#120 stopped
//    at the first object of the pistol's class: a stray one, or a pool of someone else's weapons, ended it with "your
//    weapons weren't found", and with no pistol-class weapon anywhere there was nothing to find).
//  * The pool is walked again on every use (a few hundred reads), so a weapon picked up since is in it; a pool that
//    no longer holds your weapons (a load) is searched for again, once.
//  * Refill All Ammo writes the records only for the weapons Remove All Ammo emptied (the ones the natives can't fill),
//    and never searches: #120 made every session's first Refill search for seconds, though the natives refill a weapon
//    you shot empty. Infinite Ammo and giving a weapon with full ammo refill an emptied one the same way (#120's notes
//    left Infinite Ammo open: it stayed empty).
//  * A weapon the game doesn't call valid, or a throwable, is never written; a record that doesn't look like ammo is
//    logged once, not on every use.
//  * The first search says it's looking (it takes a few seconds), and Remove says how many weapons were emptied.
#include "kerosene.h"

#include <algorithm>
#include <cstring>
#include <functional>
#include <vector>

namespace ammo {
namespace {
constexpr uint64_t kPoolClasses[] = {0x065FB960, 0x06650250};  // the pool's classes seen: pistol (Girardi ES9), rifle (Duke 556)
constexpr uint64_t kPlayerRva = 0x0AB56E38;  // the local player's entity (wallet.cpp kInfoRva)
constexpr uint64_t kImageSize = 0x0B06D000;
constexpr uint64_t kStride = 0x11D0;          // pool object to pool object
constexpr uint64_t kHashOff = 0xE90, kCountOff = 0x1198, kRecPtrOff = 0x11A8, kOwnerOff = 0x11C8;  // in a pool object
constexpr uint64_t kOwnerEntityOff = 0x70, kRecFromPtr = 0x10;
constexpr int kMaxMisses = 64;                // slots without an object in a row before the walk stops
constexpr int kMaxSlots = 4096;               // a walk never keeps more (a runaway walk through other memory)
#if defined(_WIN32) && defined(_MSC_VER)
constexpr uintptr_t kScanFrom = 0x10000, kScanTo = 0x10000000000ull;  // the pool was at ~10 GB; heaps beyond 1 TB are skipped
#else
constexpr uintptr_t kScanFrom = 0x10000, kScanTo = ~uintptr_t(0);    // simulator: its test memory, wherever it is
#endif
constexpr size_t kChunk = 0x10000;
constexpr double kBudget = 0.004;  // seconds of each frame the search may use

// ---- memory access: guarded in the game (no C++ objects in these functions: SEH rules), plain in the simulator ------
#if defined(_WIN32) && defined(_MSC_VER)
bool peek(uintptr_t src, void* dst, size_t n) {
    __try {
        memcpy(dst, reinterpret_cast<const void*>(src), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool swap32(uintptr_t at, uint32_t want, uint32_t put) {
    __try {
        return uint32_t(InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(at), LONG(put), LONG(want))) == want;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// The first 16-byte-aligned qword equal to a or b in [p, p + len): its offset, -1 none, -2 the memory faulted.
int64_t scanChunk(uintptr_t p, size_t len, uint64_t a, uint64_t b) {
    __try {
        const uint64_t* d = reinterpret_cast<const uint64_t*>(p);
        for (size_t i = 0; i < len / 8; i += 2)
            if (d[i] == a || d[i] == b) return int64_t(i * 8);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -2;
    }
    return -1;
}
bool region(uintptr_t at, uintptr_t* end, bool* search) {
    MEMORY_BASIC_INFORMATION mi{};
    if (!VirtualQuery(reinterpret_cast<const void*>(at), &mi, sizeof mi)) return false;
    *end = reinterpret_cast<uintptr_t>(mi.BaseAddress) + mi.RegionSize;
    *search = mi.State == MEM_COMMIT && mi.Type != MEM_IMAGE && (mi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) &&
              !(mi.Protect & (PAGE_GUARD | PAGE_NOACCESS));
    return *end > at;
}
uintptr_t imageBase() { return reinterpret_cast<uintptr_t>(getGameBase()); }
#else
// Simulator: only the memory a test hands in (setTestMemory) can be read, written or searched; anything else reads as
// unmapped, as a fault would in the game.
std::vector<std::pair<uintptr_t, uintptr_t>> g_testMemory;  // [from, to), the first one the image
bool inTest(uintptr_t p, size_t n) {
    for (auto& r : g_testMemory)
        if (p >= r.first && p + n <= r.second) return true;
    return false;
}
bool peek(uintptr_t src, void* dst, size_t n) {
    if (!inTest(src, n)) return false;
    memcpy(dst, reinterpret_cast<const void*>(src), n);
    return true;
}
bool swap32(uintptr_t at, uint32_t want, uint32_t put) {
    return inTest(at, 4) && __sync_bool_compare_and_swap(reinterpret_cast<volatile uint32_t*>(at), want, put);
}
int64_t scanChunk(uintptr_t p, size_t len, uint64_t a, uint64_t b) {
    if (!inTest(p, len)) return -2;
    const uint64_t* d = reinterpret_cast<const uint64_t*>(p);
    for (size_t i = 0; i < len / 8; i += 2)
        if (d[i] == a || d[i] == b) return int64_t(i * 8);
    return -1;
}
bool region(uintptr_t at, uintptr_t* end, bool* search) {  // the image isn't searched, as in the game (MEM_IMAGE)
    uintptr_t next = 0;
    for (size_t i = 1; i < g_testMemory.size(); ++i) {
        const auto& r = g_testMemory[i];
        if (at >= r.first && at < r.second) { *end = r.second; *search = true; return true; }
        if (r.first > at && (!next || r.first < next)) next = r.first;
    }
    if (!next) return false;
    *end = next;
    *search = false;
    return true;
}
uintptr_t imageBase() { return g_testMemory.empty() ? 0 : g_testMemory[0].first; }
#endif

template <class T> bool read(uintptr_t at, T* out) { return at >= kScanFrom && peek(at, out, sizeof(T)); }

uintptr_t g_base = 0;
uintptr_t g_anchor = 0;         // the pool object the search found: the pool is still there while it holds that object
std::vector<uintptr_t> g_slots;  // the pool's objects, from the last walk
struct Emptied { uintptr_t slot; uint32_t hash; };
std::vector<Emptied> g_emptied;  // what Remove All Ammo emptied: the records the natives can't fill again
std::vector<uintptr_t> g_saidOdd; // records logged as not looking like ammo (once each)
bool g_busy = false;
bool g_searchedOnce = false;    // this session's first search has been said
double g_searchedAt = -1e9;     // when the last search ended

bool supported(bool loud) {
    if (getGameVersion() != KEROSENE_GAME_BUILD) {
        if (loud) util::notify("Remove All Ammo: needs game build 1.0.2.1");
        return false;
    }
    if (!g_base) g_base = imageBase();
    uint64_t first = 0;  // the pistol class's first function must be in the game image
    if (!g_base || !read(g_base + kPoolClasses[0], &first) || first < g_base || first >= g_base + kImageSize) {
        if (loud) util::notify("Remove All Ammo: the game's weapon data can't be read");
        g_base = 0;
        return false;
    }
    return true;
}

// A pool object of any class: its first qword points into the game image. The owner and record checks decide.
bool isSlot(uintptr_t v) {
    uint64_t q = 0;
    return read(v, &q) && q >= g_base && q < g_base + kImageSize;
}
bool isAnchor(uintptr_t v) {  // an object of a class the search looks for
    uint64_t q = 0;
    if (!v || !read(v, &q)) return false;
    for (uint64_t c : kPoolClasses)
        if (q == g_base + c) return true;
    return false;
}

// From one object, every object of the pool: back and forward by the stride, until kMaxMisses in a row aren't objects.
// An unreadable slot is a miss, not the end: the pool's block can have pages not in use between slots in use (#120's
// first walk stopped after 22 slots; slots further on had been seen in use, 2026-12-12).
std::vector<uintptr_t> walk(uintptr_t v) {
    std::vector<uintptr_t> out;
    for (int dir : {-1, 1}) {
        int misses = 0;
        for (uintptr_t s = dir < 0 ? v - kStride : v; misses < kMaxMisses && s > kScanFrom && int(out.size()) < kMaxSlots;
             s += dir * int64_t(kStride)) {
            if (isSlot(s)) { out.push_back(s); misses = 0; }
            else ++misses;
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

// The player's weapon in pool object o: its record (the total's address), weapon hash, and magazine size / magazine /
// total; false if o isn't the player's, isn't a weapon, or the record doesn't look like ammo.
struct Mine {
    uintptr_t rec = 0;
    uint32_t hash = 0, size = 0, mag = 0, total = 0;
};
bool mine(uintptr_t o, uint64_t player, Mine* m) {
    uint64_t owner = 0, recPtr = 0, entity = 0;
    if (!isSlot(o) || !read(o + kOwnerOff, &owner) || !owner || !read(owner - kOwnerEntityOff, &entity) || entity != player)
        return false;
    if (!read(o + kRecPtrOff, &recPtr) || !recPtr || !read(o + kHashOff, &m->hash) || !m->hash) return false;
    m->rec = uintptr_t(recPtr) + kRecFromPtr;
    uint32_t r[4] = {};  // magazine size, 0, magazine, total
    if (m->rec < kScanFrom || !peek(m->rec - 0xC, r, sizeof r)) return false;
    m->size = r[0], m->mag = r[2], m->total = r[3];
    if (m->size > 10000 || m->mag > m->size || m->total > 1000000 || m->total < m->mag) {
        if (std::find(g_saidOdd.begin(), g_saidOdd.end(), m->rec) == g_saidOdd.end()) {
            g_saidOdd.push_back(m->rec);
            util::log("ammo: object %p (weapon %08X): record %p doesn't look like ammo (size %u, magazine %u, total %u): left alone",
                      reinterpret_cast<void*>(o), m->hash, reinterpret_cast<void*>(m->rec), m->size, m->mag, m->total);
        }
        return false;
    }
    return true;
}
// A gun the game knows, not a throwable (at 0 a throwable is taken away).
bool gun(uint32_t hash) {
    return WEAPON::IS_WEAPON_VALID(hash) && WEAPON::GET_WEAPONTYPE_GROUP(hash) != util::joaat("GROUP_THROWN");
}
uint64_t playerEntity() {
    uint64_t p = 0;
    return read(g_base + kPlayerRva, &p) ? p : 0;
}

// The pool walked from the anchor: how many of the player's weapons it holds.
int walkPool() {
    g_slots = walk(g_anchor);
    const uint64_t player = playerEntity();
    int n = 0;
    Mine m;
    for (uintptr_t o : g_slots) n += player && mine(o, player, &m);
    return n;
}

// The pool with the player's weapons: the known one, walked again, if it still holds them; otherwise a search (worker
// fiber, about kBudget of each frame) that goes on until a pool with at least one of them turns up.
bool findPool() {
    if (isAnchor(g_anchor)) {
        if (walkPool() > 0) return true;
        // The known pool holds none of your weapons now: after a load it moved; or you carry none. A search again, but
        // not more than once a minute (with no weapons every press would search for seconds).
        if (util::now() - g_searchedAt < 60.0) return false;
    }
    if (!g_searchedOnce) util::notify("Remove All Ammo: looking for your weapons (a few seconds, the first time only)");
    g_searchedOnce = true;
    g_anchor = 0;
    g_slots.clear();
    g_emptied.clear();  // a new pool: the old slots mean nothing
    const uint64_t a = g_base + kPoolClasses[0], b = g_base + kPoolClasses[1];
    const double t0 = util::now();
    double slice = t0;
    size_t searched = 0;
    int pools = 0;
    uintptr_t skipFrom = 0, skipTo = 0;  // the last pool walked, not looked through again
    uintptr_t at = kScanFrom, end = 0;
    bool search = false;
    while (at < kScanTo && region(at, &end, &search)) {
        for (uintptr_t p = search ? at : end; p < end && p < kScanTo;) {
            const size_t len = size_t(std::min<uintptr_t>(kChunk, end - p));
            const int64_t off = scanChunk(p, len, a, b);
            if (off < 0) {
                searched += len;
                p += len;
            } else {
                const uintptr_t hit = p + uintptr_t(off);
                p = hit + 16;  // on from just after it
                if (hit >= skipFrom && hit < skipTo) continue;
                g_anchor = hit;
                const int n = walkPool();
                ++pools;
                if (n > 0) {
                    g_searchedAt = util::now();
                    util::log("ammo: weapon pool at %p: %zu object(s), %d of them yours; searched %zu MB in %.1f s", reinterpret_cast<void*>(hit),
                              g_slots.size(), n, searched >> 20, util::now() - t0);
                    return true;
                }
                skipFrom = g_slots.empty() ? hit : g_slots.front();
                skipTo = g_slots.empty() ? hit + 16 : g_slots.back() + kStride;
                g_anchor = 0;
                g_slots.clear();
            }
            if (util::now() - slice >= kBudget) {
                WAIT(0);
                slice = util::now();
            }
        }
        at = end;
    }
    g_searchedAt = util::now();
    util::log("ammo: none of your weapons found (%d pool(s) without them; searched %zu MB in %.1f s)", pools, searched >> 20, util::now() - t0);
    return false;
}

// The 16-bit copy of the total in the object's high half of kCountOff (it followed the total: 97, 295, 100, 300).
void setCount(uintptr_t o, uint32_t total) {
    uint32_t d = 0;
    if (read(o + kCountOff, &d) && (d >> 16) != (total & 0xFFFF)) swap32(o + kCountOff, d, (d & 0xFFFF) | (total << 16));
}

// One record to magazine / total: the total first when it goes down (never below the magazine meanwhile), the magazine
// first when it goes up. True if anything was written.
bool writeRec(uintptr_t o, const Mine& m, uint32_t mag, uint32_t total) {
    if (mag == m.mag && total == m.total) return false;
    bool a, b;
    if (total < m.total) { a = swap32(m.rec, m.total, total); b = swap32(m.rec - 4, m.mag, mag); }
    else { b = swap32(m.rec - 4, m.mag, mag); a = swap32(m.rec, m.total, total); }
    if (a) setCount(o, total);
    util::log("ammo: weapon %08X: %u / %u -> %u / %u %s", m.hash, m.mag, m.total, mag, total, a && b ? "ok" : "(changed meanwhile)");
    return a || b;
}

// Full: the game's max ammo for the weapon (never less than it holds now: a pickup may have raised it), a full magazine.
bool full(const Ped& p, const Mine& m, uint32_t* mag, uint32_t* total) {
    int mx = 0;
    vh::invoke<uint64_t>(0x85DF36CC23E9EDD3ull, p, &mx, m.hash);  // GET_MAX_AMMO(ped, int*, weapon)
    if (mx <= 0 || mx > 100000) return false;
    *total = std::max<uint32_t>(uint32_t(mx), m.total);
    *mag = std::min(m.size, *total);
    return true;
}

// The weapons Remove All Ammo emptied, to full again (all of them, or only `hash`). No search: nothing else needs it.
int refillEmptied(uint32_t hash) {
    if (g_emptied.empty() || !g_base) return 0;
    const Ped p = game::me();
    const uint64_t player = playerEntity();
    if (!player || !game::exists(p)) return 0;
    int n = 0;
    for (const Emptied& e : g_emptied) {
        if (hash && e.hash != hash) continue;
        Mine m;
        uint32_t mag = 0, total = 0;
        if (!mine(e.slot, player, &m) || m.hash != e.hash) continue;  // gone, or the slot holds another weapon now
        if (full(p, m, &mag, &total) && total > m.total && writeRec(e.slot, m, mag, total)) ++n;
    }
    return n;
}

bool start(const char* label, std::function<void()> fn) {
    if (g_busy) { util::notify("Remove All Ammo: still looking for your weapons, a moment"); return false; }
    g_busy = true;
    if (!jobs::post(label, [fn] {
            fn();
            g_busy = false;
        })) {
        g_busy = false;
        return false;
    }
    return true;
}
}  // namespace

void removeAll() {
    if (!supported(true)) return;
    start("Removing all ammo", [] {
        int found = 0, n = 0, left = 0;
        if (findPool()) {
            const uint64_t player = playerEntity();
            for (uintptr_t o : g_slots) {
                Mine m;
                if (!mine(o, player, &m)) continue;
                ++found;
                if (!gun(m.hash)) { ++left; continue; }  // a throwable stays (at 0 it would be gone)
                if (std::none_of(g_emptied.begin(), g_emptied.end(), [&](const Emptied& e) { return e.slot == o; })) g_emptied.push_back({o, m.hash});
                n += writeRec(o, m, 0, 0);
            }
        }
        util::log("ammo: %d of your %d weapon(s) emptied, %d left alone (%zu pool object(s))", n, found, left, g_slots.size());
        if (!found) util::notify("Remove All Ammo: your weapons weren't found");
        else if (n == 1) util::notify("Ammo removed from 1 weapon");
        else if (n) util::notify("Ammo removed from %d weapons", n);
        else util::notify("No ammo to remove");
    });
}

int refillAll() { return supported(false) ? refillEmptied(0) : 0; }

// 0.15.0: any ped's weapons, for addons. ViceHook's pedAmmo only knows objects of the first of kPoolClasses, and a gun can be in one of the
// other: a Duke 1922 was, after its owner had been in a car (read in the running game, 24 Dec 2026), and then it said "no weapon". The pool
// itself is the one ViceHook found: its global (kPoolRva) holds the block, the size of a slot and how many there are. No search.
namespace {
constexpr uint64_t kPoolRva = 0x0ABBE940, kObjectOff = 0x350;  // in a slot, the object comes kObjectOff after the start
constexpr uint32_t kMostRounds = 100000;
template <class F> void eachOf(const Ped& p, F&& f) {  // f(object, what it holds): true is enough
    const uint64_t who = supported(false) ? metaped::pedObject(p) : 0;
    uint64_t pool = 0, block = 0;
    uint32_t size = 0, slots = 0;
    if (!who || !read(g_base + kPoolRva, &pool) || !read(pool, &block) || !read(pool + 8, &size) || !read(pool + 12, &slots)) return;
    if (!block || size != kStride || !slots || slots > uint32_t(kMaxSlots)) return;
    for (uint32_t i = 0; i < slots; ++i) {
        const uintptr_t o = uintptr_t(block) + uintptr_t(i) * size + kObjectOff;
        uint64_t owner = 0, entity = 0, rec = 0;
        Mine m;
        uint32_t r[4] = {};  // magazine size, 0, magazine, total
        if (!read(o + kOwnerOff, &owner) || !owner || !read(owner - kOwnerEntityOff, &entity) || entity != who || !isSlot(o)) continue;
        if (!read(o + kRecPtrOff, &rec) || !rec || !read(o + kHashOff, &m.hash) || !m.hash) continue;
        m.rec = uintptr_t(rec) + kRecFromPtr;
        if (m.rec < kScanFrom || !peek(m.rec - 0xC, r, sizeof r) || r[0] > kMostRounds || r[3] > kMostRounds || r[2] > r[3]) continue;
        m.size = r[0], m.mag = r[2], m.total = r[3];
        if (f(o, m)) return;
    }
}
}  // namespace
std::vector<Held> held(const Ped& p) {
    std::vector<Held> all;
    eachOf(p, [&](uintptr_t, const Mine& m) { return all.push_back({m.hash, int(m.size), int(m.mag), int(m.total)}), false; });
    return all;
}
bool setHeld(const Ped& p, uint32_t weapon, int rounds, int total) {
    bool ok = false;
    eachOf(p, [&](uintptr_t o, const Mine& m) {
        if (m.hash != weapon) return false;
        // The magazine never has more than there are in all, whichever way they go.
        const uint32_t in = uint32_t(rounds), all = uint32_t(total);
        ok = all >= m.total ? swap32(m.rec, m.total, all) && swap32(m.rec - 4, m.mag, in) : swap32(m.rec - 4, m.mag, in) && swap32(m.rec, m.total, all);
        if (ok) setCount(o, all);
        return true;
    });
    return ok;
}
void topUp(const Ped& p, uint32_t hash) {
    if (g_emptied.empty() || !hash || p != game::me()) return;  // nothing emptied: the natives do it
    refillEmptied(hash);
}

#if !(defined(_WIN32) && defined(_MSC_VER))
// Simulator only: the game image (first) and the memory searched (the rest).
void setTestMemory(const std::vector<std::pair<const void*, size_t>>& parts) {
    g_testMemory.clear();
    for (auto& [p, n] : parts) g_testMemory.push_back({reinterpret_cast<uintptr_t>(p), reinterpret_cast<uintptr_t>(p) + n});
    g_base = 0;
    g_anchor = 0;
    g_slots.clear();
    g_emptied.clear();
    g_saidOdd.clear();
    g_searchedOnce = false;
}
#endif
}  // namespace ammo

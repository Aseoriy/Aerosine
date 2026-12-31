// Aerosine - Content Filter, outfit covers: revealing clothing swapped for modest pieces of the same kind. Ported from
// the Aseoriy Content Filter (crates/aseoriy-mods/src/outfits.rs); the swap table and the research are its.
//
// How
//   What a character wears is a set of kits (garments, by 32-bit name hash), and the game finds every kit through one
//   function, kit(kind, hash) -> the kit's data or null, kind 0 being the character kits. That function is detoured: a
//   flagged kit's hash is looked up in the swap table and the replacement kit is returned in its place, so anyone wearing
//   it (ambient characters, story characters, cutscene doubles) wears the replacement. Nothing else of the character
//   changes.
//   The swap table is kit-remap.tsv in the Aerosine folder (util::dataDir()), made from the game's own kit data by the
//   filter's tools/re/kit_remap.py, so it isn't in this repository: "set src dst src_name dst_name how" lines, set being
//   nudity, lingerie, dancers or swimwear (other sets, "template:..." and "keep", are not swaps here, as in outfits.rs).
// Finding it (build 1.0.2.1 only: stamp and image size checked first)
//   _GET_KIT_CATEGORY's handler (RVA 0x3E862D0, checked by the native's id its cold block writes) calls its function,
//   whose first call is the kit lookup. The lookup's 22 bytes are checked as outfits.rs checks them:
//     movzx eax, cl / lea rcx, [rax+rax*2] / shl ecx, 4 / add rcx, [rip+base] / jmp target
//   and the 5 bytes after it must be int3 padding (or a jump this file left there before a hot reload).
// The detour (no locks, nothing allocated, on any game thread)
//   - A page within 2 GB of the game holds a dispatcher (jmp [slot]) and the lookup's own code rewritten with absolute
//     addresses; the slot points at the hook in this DLL, or at that rewritten code while no cover is on. The page is
//     never freed, so a game thread inside it can never fall into freed memory after an unload.
//   - The padding after the lookup gets "jmp page", then the lookup's first two bytes become "jmp short padding" in one
//     aligned 2-byte store (the hot-patch way): its first instruction is 3 bytes long, so a thread sees the old
//     instruction or the new jump, never half of either.
//   - The hook works out what the lookup would (rcx = [base] + kind * 48) and calls its target with the hash, or with the
//     replacement's hash (sorted table, binary search; a replacement this build lacks falls back to the kit asked for).
// When another mod hooked the lookup first (1.2.1; ExtendedShops does, with MinHook)
//   Its hook is a `jmp rel32` over the first 5 bytes, the rest of the lookup stays as it was. The covers go in front of it:
//   the page's second part jumps to that mod's hook instead of doing the lookup's own work, the hook here passes every
//   lookup on to it (with the replacement's hash), and the jump is turned to the page in one aligned 8-byte store.
//   Kerosene 0.15.5's own hook for Passers-by's Clothes (npcclothes/kit_hook.cpp) is made with SafetyHook, which also fills
//   the rest of the instruction it cut in two with nops (bytes 5 and 6). It only goes over the untouched lookup, and owned
//   passers-by's clothes are gone from the next save without it: the covers wait until it is in (tick), and come out
//   before it does (here_shop.cpp, instance.cpp, main.cpp).
// Taking it out (reset(), and DllMain on unload / hot reload)
//   The slot goes back to the rewritten code, the bytes changed go back (only while they are still the ones written
//   here: a mod that hooked the lookup later keeps its jump, and the page stays valid behind it), then reset waits (up to 250 ms) until no thread is
//   inside the hook. The jump left in the padding is unreachable and leads into the page that stays.
#include "kerosene.h"
#include "aero_filter_kits.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace aerofilter {
bool enabled();  // the Content Filter page's master switch (aero_filter.cpp)
}

namespace aerofilterkits {
namespace {

// ==== the covers ======================================================================================================
constexpr uint8_t kNudity = 1, kLingerie = 2, kDancers = 4, kSwimwear = 8;  // the table's sets, as bits
enum Mode { kOff = 0, kInCutscenes = 1, kAlways = 2 };

struct Cover {
    const char* label;
    uint8_t bit;
    int mode;  // the row's value (Remember Options keeps it)
    const char* desc;
};
// Defaults as the filter's settings.rs: everything on but swimwear.
Cover g_covers[] = {
    {"Cover Nudity", kNudity, kAlways, "Nude body detail is swapped for underwear."},
    {"Cover Lingerie", kLingerie, kAlways, "Lingerie and bondage wear are swapped for everyday pieces of the same kind."},
    {"Cover Swimwear", kSwimwear, kOff, "Bikinis and swim briefs are swapped for sporty swimwear."},
    {"Cover Dancer Wear", kDancers, kAlways, "Strip club wear is swapped for a sports bra."},
};

bool (*g_sceneCheck)() = nullptr;  // setCutsceneCheck (UI fiber)
bool g_sceneLogged = false;

// ==== what the hook reads (any game thread) ===========================================================================
struct Swap {
    uint32_t src, dst;
    uint8_t set;
};
std::atomic<const Swap*> g_table{nullptr};  // sorted by src; set once, never changed or freed
size_t g_count = 0;                         // its length, written before g_table
uintptr_t g_basePtr = 0;                    // where the lookup's `add rcx, [rip+..]` reads
uintptr_t g_target = 0;                     // where its `jmp` goes
std::atomic<uint8_t> g_mask{0};             // the sets covered now
std::atomic<long> g_inside{0};              // threads inside the hook
std::atomic<uint64_t> g_swaps{0}, g_lookups{0};

// The kits swapped, for the log: a fixed lock-free set (an insert into a full neighbourhood is dropped).
constexpr size_t kSeen = 1024;
std::atomic<uint32_t> g_swapped[kSeen];
void remember(uint32_t h) {
    const size_t start = size_t(h * 0x9E3779B1u) % kSeen;
    for (size_t k = 0; k < 16; ++k) {
        std::atomic<uint32_t>& s = g_swapped[(start + k) % kSeen];
        uint32_t cur = s.load(std::memory_order_relaxed);
        if (cur == h) return;
        if (cur == 0 && (s.compare_exchange_strong(cur, h, std::memory_order_relaxed) || cur == h)) return;
    }
}

using Target = uintptr_t (*)(uintptr_t map, uint64_t hash);
using Lookup = uintptr_t (*)(uint64_t kind, uint64_t hash);
uintptr_t g_next = 0;  // the other mod's hook the lookups go on to (0: none, the lookup's own target)

uintptr_t goOn(uint64_t kind, uint64_t hash) {
    if (g_next) return reinterpret_cast<Lookup>(g_next)(kind, hash);
    // What the lookup's own first instructions do: rcx = [base] + kind * 48, then on to its target.
    const uintptr_t map = *reinterpret_cast<const volatile uintptr_t*>(g_basePtr) + uintptr_t(uint8_t(kind)) * 48u;
    return reinterpret_cast<Target>(g_target)(map, hash);
}

// In place of the kit lookup: kind in cl (only its low byte is read), the kit's hash in edx; the kit's data or null.
uintptr_t kitHook(uint64_t kind, uint64_t hash) {
    g_inside.fetch_add(1);
    const uint8_t k = uint8_t(kind);
    uintptr_t r = 0;
    bool done = false;
    if (k == 0) {
        g_lookups.fetch_add(1, std::memory_order_relaxed);
        const uint8_t mask = g_mask.load(std::memory_order_relaxed);
        const Swap* t = mask ? g_table.load(std::memory_order_acquire) : nullptr;
        if (t) {
            const uint32_t h = uint32_t(hash);
            size_t lo = 0, hi = g_count;
            while (lo < hi) {
                const size_t mid = lo + (hi - lo) / 2;
                if (t[mid].src < h) lo = mid + 1;
                else hi = mid;
            }
            if (lo < g_count && t[lo].src == h && (t[lo].set & mask)) {
                r = goOn(kind, (hash & 0xFFFFFFFF00000000ull) | t[lo].dst);
                if (r) {
                    done = true;
                    g_swaps.fetch_add(1, std::memory_order_relaxed);
                    remember(h);
                }
            }
        }
    }
    if (!done) r = goOn(kind, hash);
    g_inside.fetch_sub(1);
    return r;
}

// ==== the game's code (build 1.0.2.1) =================================================================================
constexpr uint32_t kImageSize = 0x0B06D000u;
constexpr uint32_t kHandlerRva = 0x03E862D0u;            // _GET_KIT_CATEGORY's handler (research/native_impls.tsv)
constexpr uint32_t kLookupRva = 0x00065FB0u;             // the kit lookup, when a hook hides the way to it
constexpr uint64_t kGetKitCategory = 0xDD880D8F2B9452E2ull;
constexpr size_t kLen = 22;                              // the lookup's bytes, its jmp included
const uint8_t kHead[13] = {0x0F, 0xB6, 0xC1, 0x48, 0x8D, 0x0C, 0x40, 0xC1, 0xE1, 0x04, 0x48, 0x03, 0x0D};
constexpr uint16_t kEntryOriginal = 0xB60F;              // 0F B6: movzx's first two bytes
constexpr uint16_t kEntryJump = 0x14EB;                  // EB 14: jmp short +0x14, to the padding at +22
static_assert(kLen - 2 == 0x14, "the short jump lands on the padding");

// The page near the game: dispatcher at 0, the rewritten lookup at kOrigAt, the slot at kSlotAt.
constexpr size_t kOrigAt = 0x10, kSlotAt = 0x40, kOrigLen = 36;

int g_state = 0;     // 0 not checked, 1 build fine, -1 not available (g_why)
std::string g_why;
uintptr_t g_base = 0;
uintptr_t g_at = 0;  // the kit lookup (0: not found yet)
uint8_t* g_stub = nullptr;
bool g_patched = false;
bool g_toHook = false;  // the slot points at kitHook

int g_tableState = 0;  // 0 not tried, 1 loaded, -1 missing or empty (retried every 10 s)
double g_nextLoad = 0;
int g_loaded = 0;
std::unordered_map<uint32_t, std::pair<std::string, std::string>> g_names;  // src -> names, for the log (UI fiber)
std::set<uint32_t> g_logged;
double g_nextLog = 0;
uint64_t g_lastLookups = 0;

void unavailable(std::string why) {
    g_state = -1;
    g_why = std::move(why);
    util::log("filter: outfit covers not available: %s", g_why.c_str());
}

#if defined(_WIN32) && defined(_MSC_VER)
// ---- guarded access (no C++ objects in these: SEH rules) -------------------------------------------------------------
bool peek(uintptr_t p, void* out, size_t n) {
    __try {
        memcpy(out, reinterpret_cast<const void*>(p), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool copyTo(uintptr_t p, const void* in, size_t n) {
    __try {
        memcpy(reinterpret_cast<void*>(p), in, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// `now` in place of `was`, in one store; false when something else is there. p is aligned to the value's size.
bool swap16(uintptr_t p, uint16_t was, uint16_t now) {
    __try {
        return InterlockedCompareExchange16(reinterpret_cast<volatile SHORT*>(p), static_cast<SHORT>(now),
                                            static_cast<SHORT>(was)) == static_cast<SHORT>(was);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool swap64(uintptr_t p, uint64_t was, uint64_t now) {
    __try {
        return InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(p), static_cast<LONG64>(now),
                                            static_cast<LONG64>(was)) == static_cast<LONG64>(was);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int32_t rel32(const uint8_t* b) {
    int32_t r;
    memcpy(&r, b, 4);
    return r;
}
bool inImage(uintptr_t p) { return p >= g_base && p < g_base + kImageSize; }

// The build, once a session. A bigger image is fine (LMB 0.9's own larp.exe: the game's sections, then its own).
bool checkBuild() {
    if (g_state) return g_state > 0;
    g_base = reinterpret_cast<uintptr_t>(getGameBase());
    uint32_t pe = 0, stamp = 0, size = 0;
    if (!g_base || !peek(g_base + 0x3C, &pe, 4) || pe < 0x40 || pe > 0x1000 || !peek(g_base + pe + 8, &stamp, 4) ||
        !peek(g_base + pe + 0x18 + 0x38, &size, 4)) {
        unavailable("the game image can't be read");
    } else if (stamp != KEROSENE_GAME_BUILD || size < kImageSize) {
        unavailable(util::fmt("it needs game build 1.0.2.1 (this one is %08X, %08X bytes)", stamp, size));
    } else {
        g_state = 1;
    }
    return g_state > 0;
}

// The kit lookup at c: its 22 bytes as outfits.rs checks them; *base / *target: where it reads and jumps. *next: 0, or
// where another mod's `jmp rel32` over its first 5 bytes leads (the 17 after them are the lookup's own then, or 15 after
// two nops).
bool isLookup(uintptr_t c, uintptr_t* base, uintptr_t* target, uintptr_t* next) {
    uint8_t b[kLen];
    *next = 0;
    if (!inImage(c) || !peek(c, b, kLen) || b[17] != 0xE9) return false;
    const size_t cut = b[0] == 0xE9 && b[5] == 0x90 && b[6] == 0x90 ? 7 : 5;
    if (memcmp(b + cut, kHead + cut, sizeof kHead - cut) != 0) return false;
    if (b[0] == 0xE9) *next = static_cast<uintptr_t>(static_cast<intptr_t>(c + 5) + rel32(b + 1));
    else if (memcmp(b, kHead, 5) != 0) return false;
    *base = static_cast<uintptr_t>(static_cast<intptr_t>(c + 17) + rel32(b + 13));
    *target = static_cast<uintptr_t>(static_cast<intptr_t>(c + kLen) + rel32(b + 18));
    return inImage(*base) && inImage(*target);
}

// The targets of the `call rel32` bytes in [at, at + n) that land in the game image (a byte scan, as aero_scenes.cpp's:
// a stray E8 gives a wrong target, which isLookup turns down).
std::vector<uintptr_t> callTargets(uintptr_t at, size_t n) {
    std::vector<uintptr_t> out;
    std::vector<uint8_t> b(n);
    if (!peek(at, b.data(), n)) return out;
    for (size_t i = 0; i + 5 <= n; ++i) {
        if (b[i] != 0xE8) continue;
        const uintptr_t t = static_cast<uintptr_t>(static_cast<intptr_t>(at + i + 5) + rel32(&b[i + 1]));
        if (inImage(t) && std::find(out.begin(), out.end(), t) == out.end()) out.push_back(t);
    }
    return out;
}

// _GET_KIT_CATEGORY's handler -> its function -> that function's first call: the kit lookup.
bool useLookup(uintptr_t c) {
    uintptr_t base = 0, target = 0, next = 0;
    if (!isLookup(c, &base, &target, &next)) return false;
    g_at = c;
    g_basePtr = base;
    g_target = target;
    g_next = next;
    util::log("filter: kit lookup at +%llX (reads +%llX, goes on to +%llX)%s", (unsigned long long)(c - g_base),
              (unsigned long long)(base - g_base), (unsigned long long)(target - g_base),
              next ? ", hooked by another mod: the covers go in front of it" : "");
    return true;
}
bool findLookup() {
    const uintptr_t handler = g_base + kHandlerRva;
    uint8_t h[0x80];
    if (!peek(handler, h, sizeof h)) { unavailable("_GET_KIT_CATEGORY's code can't be read"); return false; }
    size_t idAt = 0;  // its cold block: mov r64, <the native's id>
    for (size_t i = 2; i + 8 <= sizeof h && !idAt; ++i)
        if (memcmp(h + i, &kGetKitCategory, 8) == 0 && (h[i - 2] == 0x48 || h[i - 2] == 0x49) && h[i - 1] >= 0xB8 &&
            h[i - 1] <= 0xBF)
            idAt = i - 2;
    if (!idAt) { unavailable("_GET_KIT_CATEGORY isn't where build 1.0.2.1 has it"); return false; }
    for (uintptr_t fn : callTargets(handler, idAt)) {
        uint8_t j[5];
        if (peek(fn, j, 5) && j[0] == 0xE9) fn = static_cast<uintptr_t>(static_cast<intptr_t>(fn + 5) + rel32(j + 1));  // a thunk
        for (uintptr_t c : callTargets(fn, 0x40))
            if (useLookup(c)) return true;
    }
    if (useLookup(g_base + kLookupRva)) return true;  // the function in between may be hooked too
    unavailable("the kit lookup wasn't found (its first bytes differ: another mod may have changed it)");
    return false;
}

// A page within +-2 GB of `at` (as firstperson.cpp's), so a rel32 jump reaches it.
uint8_t* allocNear(uint64_t at) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uint64_t gran = si.dwAllocationGranularity ? si.dwAllocationGranularity : 0x10000;
    const uint64_t lo = at > 0x7FF00000ull ? at - 0x7FF00000ull : gran, hi = at + 0x7FF00000ull;
    for (uint64_t d = gran; d < 0x7FF00000ull; d += gran) {
        for (int sgn = 0; sgn < 2; ++sgn) {
            const uint64_t a = sgn ? ((at + d) & ~(gran - 1)) : ((at - d) & ~(gran - 1));
            if (a < lo || a > hi) continue;
            MEMORY_BASIC_INFORMATION mi;
            if (!VirtualQuery(reinterpret_cast<void*>(a), &mi, sizeof(mi)) || mi.State != MEM_FREE) continue;
            void* p = VirtualAlloc(reinterpret_cast<void*>(a), 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
            if (p) return static_cast<uint8_t*>(p);
        }
    }
    return nullptr;
}

// The lookup's own code with absolute addresses (rax = kind on the way out, as the game's leaves it):
//   movzx eax, cl / lea rcx, [rax+rax*2] / shl ecx, 4 / mov r10, base / add rcx, [r10] / mov r11, target / jmp r11
// With another mod's hook there: mov r11, its hook / jmp r11.
void origCode(uint8_t out[kOrigLen]) {
    if (g_next) {
        memset(out, 0xCC, kOrigLen);
        out[0] = 0x49, out[1] = 0xBB;
        memcpy(out + 2, &g_next, 8);
        out[10] = 0x41, out[11] = 0xFF, out[12] = 0xE3;
        return;
    }
    static const uint8_t a[] = {0x0F, 0xB6, 0xC1, 0x48, 0x8D, 0x0C, 0x40, 0xC1, 0xE1, 0x04, 0x49, 0xBA};
    size_t n = 0;
    memcpy(out + n, a, sizeof a), n += sizeof a;
    memcpy(out + n, &g_basePtr, 8), n += 8;
    out[n++] = 0x49, out[n++] = 0x03, out[n++] = 0x0A;  // add rcx, [r10]
    out[n++] = 0x49, out[n++] = 0xBB;                   // mov r11, imm64
    memcpy(out + n, &g_target, 8), n += 8;
    out[n++] = 0x41, out[n++] = 0xFF, out[n++] = 0xE3;  // jmp r11
}
const uint8_t kDispatch[6] = {0xFF, 0x25, uint8_t(kSlotAt - 6), 0x00, 0x00, 0x00};  // jmp [rip + slot]

void setSlot(bool toHook) {
    const uintptr_t to = toHook ? reinterpret_cast<uintptr_t>(&kitHook) : reinterpret_cast<uintptr_t>(g_stub + kOrigAt);
    InterlockedExchange64(reinterpret_cast<volatile LONG64*>(g_stub + kSlotAt), static_cast<LONG64>(to));
    g_toHook = toHook;
}

// The page: this session's, or the one a copy of Aerosine before a hot reload left (the padding's jump leads to it).
bool buildStub(const uint8_t pad[5]) {
    if (g_stub) return true;
    uint8_t orig[kOrigLen];
    origCode(orig);
    if (pad[0] == 0xE9) {
        const uintptr_t old = static_cast<uintptr_t>(static_cast<intptr_t>(g_at + kLen + 5) + rel32(pad + 1));
        uint8_t b[kOrigAt + kOrigLen];
        MEMORY_BASIC_INFORMATION mi{};
        if (VirtualQuery(reinterpret_cast<void*>(old), &mi, sizeof mi) && mi.State == MEM_COMMIT &&
            mi.Protect == PAGE_EXECUTE_READWRITE && peek(old, b, sizeof b) && memcmp(b, kDispatch, sizeof kDispatch) == 0 &&
            memcmp(b + kOrigAt, orig, kOrigLen) == 0) {
            g_stub = reinterpret_cast<uint8_t*>(old);
            util::log("filter: outfit covers: the jump page an earlier load left is used again (%p)", g_stub);
            setSlot(false);
            return true;
        }
    }
    uint8_t* s = allocNear(g_at + kLen + 5);
    if (!s) return false;
    memset(s, 0xCC, 0x48);
    memcpy(s, kDispatch, sizeof kDispatch);
    memcpy(s + kOrigAt, orig, kOrigLen);
    g_stub = s;
    setSlot(false);
    FlushInstructionCache(GetCurrentProcess(), s, 0x48);
    return true;
}

// The lookup's bytes writable for as long as this lives (its first 8 and the padding after it are in the same range).
struct Writable {
    DWORD old = 0;
    bool ok;
    Writable() : ok(VirtualProtect(reinterpret_cast<void*>(g_at), kLen + 5, PAGE_EXECUTE_READWRITE, &old) != FALSE) {}
    ~Writable() {
        DWORD tmp = 0;
        if (ok) VirtualProtect(reinterpret_cast<void*>(g_at), kLen + 5, old, &tmp);
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(g_at), kLen + 5);
    }
};

uint64_t g_wasEntry = 0, g_ourEntry = 0;  // the lookup's first 8 bytes before and after, when another mod's hook was there

// `jmp page` as written at `from`.
bool jumpToPage(uintptr_t from, uint8_t out[5]) {
    const int64_t rel = int64_t(reinterpret_cast<uintptr_t>(g_stub)) - int64_t(from + 5);
    if (rel < INT32_MIN || rel > INT32_MAX) { unavailable("the jump page is out of reach"); return false; }
    const int32_t r32 = int32_t(rel);
    out[0] = 0xE9;
    memcpy(out + 1, &r32, 4);
    return true;
}

// Hooks the lookup (its bytes checked again: another mod may have changed them since).
bool install() {
    if (g_patched) return true;
    uintptr_t base = 0, target = 0, next = 0;
    uint8_t pad[5];
    if ((g_at & 7) || !isLookup(g_at, &base, &target, &next) || base != g_basePtr || target != g_target ||
        (g_stub && next != g_next) || !peek(g_at + kLen, pad, 5)) {
        unavailable("the kit lookup's code changed (another mod may have hooked it)");
        return false;
    }
    g_next = next;  // a mod may have hooked it since it was found
    uint8_t jmp[5];
    if (next) {
        const uint8_t none[5] = {0xCC, 0xCC, 0xCC, 0xCC, 0xCC};
        if (!buildStub(none)) { unavailable("no memory near the game for the jump page"); return false; }
        if (!jumpToPage(g_at, jmp)) return false;
        if (!peek(g_at, &g_wasEntry, 8)) { unavailable("the kit lookup's code can't be read"); return false; }
        g_ourEntry = g_wasEntry;
        memcpy(&g_ourEntry, jmp, 5);
        Writable w;
        if (!w.ok || !swap64(g_at, g_wasEntry, g_ourEntry)) { unavailable("the game's code can't be changed"); return false; }
    } else {
        const bool padFree = pad[0] == 0xE9 || (pad[0] == 0xCC && pad[1] == 0xCC && pad[2] == 0xCC && pad[3] == 0xCC && pad[4] == 0xCC);
        if (!padFree) { unavailable("there's no room after the kit lookup for the jump"); return false; }
        if (!buildStub(pad)) { unavailable("no memory near the game for the jump page"); return false; }
        if (!jumpToPage(g_at + kLen, jmp)) return false;
        Writable w;
        if (!w.ok || !copyTo(g_at + kLen, jmp, 5) || !swap16(g_at, kEntryOriginal, kEntryJump)) {
            unavailable("the game's code can't be changed");
            return false;
        }
    }
    g_patched = true;
    util::log("filter: outfit covers hooked (%d swaps, page %p%s)", g_loaded, g_stub, next ? ", in front of another mod's hook" : "");
    return true;
}

void uninstall() {
    if (!g_stub) return;
    setSlot(false);  // from here no thread enters this DLL from the game's lookup
    if (g_patched) {
        Writable w;
        if (w.ok && (g_next ? swap64(g_at, g_ourEntry, g_wasEntry) : swap16(g_at, kEntryJump, kEntryOriginal))) g_patched = false;
        else util::log("filter: outfit covers: the kit lookup's bytes aren't the ones put there (the jump page stays in use)");
    }
    // A thread that read the slot just before it changed may not have counted itself yet: give it a moment.
    Sleep(2);
    for (int i = 0; i < 250 && g_inside.load() != 0; ++i) Sleep(1);
    if (g_inside.load() != 0) util::log("filter: outfit covers: %ld thread(s) still in the hook after 250 ms", g_inside.load());
}
#else
// The simulator has no game image: the covers stay N/A there.
bool checkBuild() {
    if (!g_state) unavailable("it needs the game (not the simulator)");
    return false;
}
bool findLookup() { return false; }
bool install() { return false; }
void uninstall() {}
void setSlot(bool) {}
#endif

// ==== the table ======================================================================================================
uint8_t setBit(const std::string& name) {
    if (name == "nudity") return kNudity;
    if (name == "lingerie") return kLingerie;
    if (name == "dancers") return kDancers;
    if (name == "swimwear") return kSwimwear;
    return 0;
}

bool hex32(const std::string& s, uint32_t* out) {
    const std::string t = util::trim(s);
    if (t.empty() || t.size() > 8) return false;
    char* end = nullptr;
    const unsigned long v = strtoul(t.c_str(), &end, 16);
    if (!end || *end) return false;
    *out = static_cast<uint32_t>(v);
    return true;
}

std::wstring tablePath() { return util::dataDir() + L"kit-remap.tsv"; }

// Reads the swap table and publishes it (once: the hook reads it from then on, so it never changes).
void loadTable() {
    const std::wstring path = tablePath();
    if (!util::fileExists(path)) {
        if (g_tableState == 0) util::log("filter: outfit covers: no swap table (%s)", util::toUtf8(path).c_str());
        g_tableState = -1;
        return;
    }
    std::vector<Swap> swaps;
    std::unordered_map<uint32_t, std::pair<std::string, std::string>> names;
    bool first = true;
    for (std::string line : util::readLines(path)) {
        if (first && line.size() >= 3 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);
        first = false;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#' || util::trim(line).empty()) continue;
        const std::vector<std::string> c = util::split(line, '\t');
        if (c.size() < 3) continue;
        const uint8_t set = setBit(util::trim(c[0]));
        uint32_t src = 0, dst = 0;
        if (!set || !hex32(c[1], &src) || !hex32(c[2], &dst)) continue;
        if (src == dst || !src || !dst) continue;
        swaps.push_back(Swap{src, dst, set});
        names.emplace(src, std::make_pair(c.size() > 3 ? c[3] : std::string(), c.size() > 4 ? c[4] : std::string()));
    }
    std::stable_sort(swaps.begin(), swaps.end(), [](const Swap& a, const Swap& b) { return a.src < b.src; });
    swaps.erase(std::unique(swaps.begin(), swaps.end(), [](const Swap& a, const Swap& b) { return a.src == b.src; }),
                swaps.end());
    // A replacement that is itself flagged would be swapped again by the second lookup: the table's maker never does
    // it, a hand edit might.
    std::set<uint32_t> srcs;
    for (const Swap& s : swaps) srcs.insert(s.src);
    swaps.erase(std::remove_if(swaps.begin(), swaps.end(), [&](const Swap& s) { return srcs.count(s.dst) != 0; }),
                swaps.end());
    if (swaps.empty()) {
        if (g_tableState == 0) util::log("filter: outfit covers: no swaps in %s", util::toUtf8(path).c_str());
        g_tableState = -1;
        return;
    }
    Swap* t = new Swap[swaps.size()];  // never freed: a game thread may be reading it until the process ends
    std::copy(swaps.begin(), swaps.end(), t);
    g_count = swaps.size();
    g_table.store(t, std::memory_order_release);
    g_names = std::move(names);
    g_loaded = int(swaps.size());
    g_tableState = 1;
    util::log("filter: outfit covers: %d swaps from %s", g_loaded, util::toUtf8(path).c_str());
}

// ==== the tick ========================================================================================================
uint8_t maskNow() {
    if (!aerofilter::enabled()) return 0;
    bool anyCut = false;
    for (const Cover& c : g_covers) anyCut = anyCut || c.mode == kInCutscenes;
    bool cut = false;
    if (anyCut) {
        if (!g_sceneCheck) {
            if (!g_sceneLogged) util::log("filter: outfit covers: no cutscene check set: In Cutscenes covers all the time");
            g_sceneLogged = true;
            cut = true;
        } else {
            cut = g_sceneCheck();
        }
    }
    uint8_t m = 0;
    for (const Cover& c : g_covers)
        if (c.mode == kAlways || (c.mode == kInCutscenes && cut)) m |= c.bit;
    return m;
}

void logSwaps(double now) {
    if (now < g_nextLog) return;
    g_nextLog = now + 2.0;
    for (std::atomic<uint32_t>& s : g_swapped) {
        const uint32_t h = s.load(std::memory_order_relaxed);
        if (!h || g_logged.count(h)) continue;
        g_logged.insert(h);
        if (g_logged.size() > 300) continue;  // enough to check the table by; the count goes on
        const auto it = g_names.find(h);
        util::log("filter: outfit swap %08X %s -> %s", h, it != g_names.end() ? it->second.first.c_str() : "",
                  it != g_names.end() ? it->second.second.c_str() : "");
    }
    const uint64_t lookups = g_lookups.load(std::memory_order_relaxed);
    if (lookups / 1000000 != g_lastLookups / 1000000)
        util::log("filter: outfit covers: %llu swaps in %llu kit lookups",
                  (unsigned long long)g_swaps.load(std::memory_order_relaxed), (unsigned long long)lookups);
    g_lastLookups = lookups;
}

std::string tableText() {
    if (g_state < 0) return "N/A";
    if (g_tableState < 0) return i18n::tr("Missing");
    if (g_tableState == 0) return "...";
    return util::fmt(i18n::tr("%d swaps loaded").c_str(), g_loaded);
}

}  // namespace

void setCutsceneCheck(bool (*playing)()) { g_sceneCheck = playing; }

void addRows(ui::Menu& page) {
    const bool ok = checkBuild();
    const std::string off = ok ? std::string() : " " + util::fmt(i18n::tr("Not available: %s.").c_str(), i18n::tr(g_why).c_str());
    for (Cover& c : g_covers) {
        page.list(c.label, &c.mode, {"Off", "In Cutscenes", "Always"},
                  i18n::tr(c.desc) + " " +
                      i18n::tr("In Cutscenes: only while a cutscene plays. Needs the swap table (Outfit Swap Table).") + off);
        if (!ok) page.na();
    }
    page.info("Outfit Swap Table",
              "kit-remap.tsv in the Aerosine folder: which garment is swapped for which. It is made from your own copy "
              "of the game's clothing data, so it doesn't come with Aerosine; without it the covers swap nothing. "
              "ViceHook.log lists what was swapped.",
              [] { return tableText(); });
    if (!ok) page.na();
}

void tick(double now) {
    static const bool passersBy = clothingRoom::passersBy();  // as this copy started with it: the row is for the next start
    if (g_state == 0 && !checkBuild()) return;
    if (g_state < 0) return;
    if (!g_patched && passersBy && !npcClothes::ready() && !npcClothes::failed()) return;  // its hook goes in first
    if (g_tableState != 1 && now >= g_nextLoad) {
        g_nextLoad = now + 10.0;  // a table put in place while the game runs is picked up
        loadTable();
    }
    if (g_tableState != 1) return;
    if (!g_at && !findLookup()) return;
    const uint8_t m = maskNow();
    g_mask.store(m, std::memory_order_relaxed);
    if (m && !g_patched && !install()) return;
#if defined(_WIN32) && defined(_MSC_VER)
    if (g_stub && g_toHook != (m != 0)) setSlot(m != 0);  // nothing on: the game's own path, this DLL not entered
#endif
    if (g_patched) logSwaps(now);
}

void reset() {
    uninstall();
    g_mask.store(0, std::memory_order_relaxed);
}

}  // namespace aerofilterkits

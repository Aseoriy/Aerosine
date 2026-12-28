// Aerosine - Scenes: skip the cutscene, its playback rate, and a log of the scenes the game plays. Ported from
// Saltline's Scenes page (crates/aseoriy-mods/src/scenes.rs and animscene.rs); its cutscene list, world events,
// restart and black-bar rows are not here (they don't work there either).
//
// How
//   A cutscene is an anim scene. A game script makes one with CREATE_ANIM_SCENE, which gives it an object: a header,
//   a vtable and the scene's handle (cell 2, [obj + 0x10]). Everything else a script does with the scene (Start,
//   SetRate, TriggerSkip, IsRunning...) goes through the object's methods, which aren't hashed natives. The anim scene
//   system's setup, which CREATE_ANIM_SCENE's code calls, binds each method by the joaat of its name (case kept) to a
//   handler with a native's calling convention (cell 0: the object): per method `mov edx, <hash>` ... `lea rcx,
//   [rip + handler]`. So:
//   1. ViceHook's nativeWatch shows every CREATE_ANIM_SCENE a game script makes: each scene's object is copied then.
//   2. CREATE_ANIM_SCENE's handler is found in the game's code by its id (every handler's cold block writes its own
//      64-bit id with `mov r64, imm64`), then the setup among the functions called around it, then the method handlers
//      in the setup. On 1.0.2.1 the cold block is the handler's own end, so the calls just in front of the id are looked
//      at first (1.2.1: before, only the handler's first bytes led there, and its compiler put an instruction between
//      them; a hook may also have changed them). A block set apart is still followed back through its `js`. No address
//      of a game build is written here; the search runs a slice per frame, once, a few frames after the start.
//   3. The scenes are polled (IsRunning, GetRate): one that starts running is the scene playing; skip and the rate
//      act on the newest of them. Saltline detours Start and SetRate instead; this port changes no game code.
//   4. The content filter (aero_filter.cpp) tags the scenes it cares about as they're made (setClassifier): those are
//      polled every frame, kept after they stop (a script may start the same scene again), and the filter skips,
//      aborts or speeds them through the functions at the end of this file.
// What keeps it from hurting anything: every read of game memory and every call into the game is under SEH, and a
// fault switches the page off for the session. Nothing is called until a script has made a scene.
#include "kerosene.h"
#include "aero_scenes.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace aeroscenes {
namespace {

constexpr uint64_t kCreateAnimScene = 0x6E60C14FB1196778ull;  // CREATE_ANIM_SCENE (1.0.2.1's own id)

// Jenkins one-at-a-time with the case kept: the method names' hash.
constexpr uint32_t joaatExact(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) {
        h += static_cast<uint8_t>(*s);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}
// The hashes the setup binds on 1.0.2.1 (Saltline's tests).
static_assert(joaatExact("Start") == 0xB72C5E85u, "joaat");
static_assert(joaatExact("TriggerSkip") == 0x7F293527u, "joaat");
static_assert(joaatExact("CanSkip") == 0x0B1756C0u, "joaat");
static_assert(joaatExact("SetRate") == 0xC786FD08u, "joaat");
static_assert(joaatExact("IsRunning") == 0x8EF931F5u, "joaat");

// IsFinished and WasSkipped (the content filter's, to tell a scene that ended early) aren't required.
enum Method { kStart, kIsRunning, kCanSkip, kTriggerSkip, kAbort, kGetRate, kSetRate, kIsFinished, kWasSkipped, kMethodCount };
const char* const kMethodNames[kMethodCount] = {"Start",  "IsRunning", "CanSkip",    "TriggerSkip", "Abort",
                                                "GetRate", "SetRate",  "IsFinished", "WasSkipped"};
static_assert(joaatExact("IsFinished") == 0x656E7CC9u, "joaat");
static_assert(joaatExact("WasSkipped") == 0xB88C8B66u, "joaat");

// ---- guarded memory (POD only: these hold __try) ---------------------------------------------------------------

bool peek(uintptr_t p, void* out, size_t n) {
    __try {
        memcpy(out, reinterpret_cast<const void*>(p), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool readable(uintptr_t p, uintptr_t* regionEnd) {
    MEMORY_BASIC_INFORMATION mi;
    if (!VirtualQuery(reinterpret_cast<const void*>(p), &mi, sizeof(mi))) return false;
    if (regionEnd) *regionEnd = reinterpret_cast<uintptr_t>(mi.BaseAddress) + mi.RegionSize;
    return mi.State == MEM_COMMIT && mi.Protect != 0 && !(mi.Protect & (PAGE_NOACCESS | PAGE_GUARD));
}

// The first place in [start, start + n) where the k bytes of key begin, or 0 (and *fault on a fault).
uintptr_t findBytes(uintptr_t start, size_t n, const uint8_t* key, size_t k, bool* fault) {
    __try {
        if (n < k || k == 0) return 0;
        const uint8_t* b = reinterpret_cast<const uint8_t*>(start);
        const uint8_t* last = b + (n - k);
        while (b <= last) {
            const uint8_t* h = static_cast<const uint8_t*>(memchr(b, key[0], static_cast<size_t>(last - b) + 1));
            if (!h) return 0;
            if (memcmp(h, key, k) == 0) return reinterpret_cast<uintptr_t>(h);
            b = h + 1;
        }
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (fault) *fault = true;
        return 0;
    }
}

// A script's string at `cell` (up to 160 printable bytes and a nul), cut to cap - 1. From the watcher: no C++ objects.
bool textAt(uint64_t cell, char* out, size_t cap) {
    out[0] = 0;
    if (cell < 0x10000 || cell >= 0x7FFFFFFF0000ull) return false;
    uintptr_t end = 0;
    if (!readable(static_cast<uintptr_t>(cell), &end)) return false;
    size_t n = static_cast<size_t>(end - cell);
    if (n > 160) n = 160;
    char buf[161];
    if (!peek(static_cast<uintptr_t>(cell), buf, n)) return false;
    size_t len = 0;
    while (len < n && buf[len]) ++len;
    if (len == 0 || len == n) return false;  // empty, or no nul within 160 bytes: not a name
    for (size_t i = 0; i < len; ++i)
        if (buf[i] < 0x20 || buf[i] > 0x7E) return false;
    if (len >= cap) len = cap - 1;
    memcpy(out, buf, len);
    out[len] = 0;
    return true;
}

// ---- the scenes the game's scripts make (nativeWatch, any game thread) ---------------------------------------------

struct Made {
    uint64_t obj[3];   // the object as made: header, vtable, the scene's handle
    uint64_t handle;   // what CREATE_ANIM_SCENE returned (the object's address)
    uint32_t hash;     // the scene's name hash
    char name[64];     // its name, when the script passed it as text
};
SRWLOCK g_qLock = SRWLOCK_INIT;
Made g_q[64];
int g_qn = 0;
volatile LONG g_qDropped = 0;

void watcher(uint64_t, const uint64_t* args, int argc, const uint64_t* ret) {
    if (!ret || !args || argc < 1) return;
    Made m;
    memset(&m, 0, sizeof(m));
    m.handle = ret[0];
    m.hash = static_cast<uint32_t>(args[0]);
    if (m.handle < 0x10000 || m.handle >= 0x7FFFFFFF0000ull || !peek(static_cast<uintptr_t>(m.handle), m.obj, sizeof(m.obj)))
        return;
    if (!m.obj[0] || !m.obj[1]) return;
    if (argc >= 2) textAt(args[1], m.name, sizeof(m.name));
    AcquireSRWLockExclusive(&g_qLock);
    if (g_qn < static_cast<int>(sizeof(g_q) / sizeof(g_q[0]))) g_q[g_qn++] = m;
    else InterlockedIncrement(&g_qDropped);
    ReleaseSRWLockExclusive(&g_qLock);
}

// ---- finding the methods in the game's code -------------------------------------------------------------------------

struct Sec { uintptr_t a; size_t n; };
std::vector<Sec> g_secs;           // the game image's code sections
int g_find = 0;                    // 0 not started, 1 searching, 2 ready, -1 not available
size_t g_secIdx = 0;
uintptr_t g_cur = 0;
std::vector<uintptr_t> g_idHits;   // `mov r64, imm64` with CREATE_ANIM_SCENE's id
std::string g_why;                 // why it isn't available
uintptr_t g_methods[kMethodCount] = {};
bool g_faulted = false;

const Sec* secOf(uintptr_t p) {
    for (const Sec& s : g_secs)
        if (p >= s.a && p < s.a + s.n) return &s;
    return nullptr;
}

bool loadSections() {
    const uintptr_t base = reinterpret_cast<uintptr_t>(getGameBase());
    if (!base) return false;
    uint32_t pe = 0, sig = 0;
    uint16_t count = 0, optSize = 0;
    if (!peek(base + 0x3C, &pe, 4) || pe < 0x40 || pe > 0x1000 || !peek(base + pe, &sig, 4) || sig != 0x00004550 ||
        !peek(base + pe + 4 + 2, &count, 2) || !peek(base + pe + 4 + 16, &optSize, 2))
        return false;
    const uintptr_t table = base + pe + 4 + sizeof(IMAGE_FILE_HEADER) + optSize;
    for (uint16_t i = 0; i < count && i < 96; ++i) {
        IMAGE_SECTION_HEADER sh;
        if (!peek(table + i * sizeof(sh), &sh, sizeof(sh))) return false;
        if (!(sh.Characteristics & IMAGE_SCN_MEM_EXECUTE) || !sh.Misc.VirtualSize) continue;
        g_secs.push_back(Sec{base + sh.VirtualAddress, sh.Misc.VirtualSize});
    }
    return !g_secs.empty();
}

void fail(const char* why) {
    g_find = -1;
    g_why = why;
    util::log("scenes: not available: %s", why);
}

// The `cmp dword [rcx+10h], 0` whose `js` lands just before `at` (the id's mov in the handler's cold block).
uintptr_t handlerNear(uintptr_t at) {
    const Sec* s = secOf(at);
    if (!s) return 0;
    const uintptr_t lo = at - s->a > 0x40000 ? at - 0x40000 : s->a;
    const uintptr_t hi = (s->a + s->n) - at > 0x40000 ? at + 0x40000 : s->a + s->n;
    static const uint8_t kCmp[4] = {0x83, 0x79, 0x10, 0x00};
    uintptr_t best = 0, bestGap = 0x100;
    for (uintptr_t p = lo; p + 10 <= hi;) {
        bool fault = false;
        const uintptr_t h = findBytes(p, hi - p, kCmp, 4, &fault);
        if (!h || fault) break;
        p = h + 1;
        uint8_t b[10];
        if (h + 10 > hi || !peek(h, b, sizeof(b))) continue;
        uintptr_t t = 0;
        if (b[4] == 0x0F && b[5] == 0x88) {
            int32_t rel;
            memcpy(&rel, b + 6, 4);
            t = static_cast<uintptr_t>(static_cast<intptr_t>(h + 10) + rel);
        } else if (b[4] == 0x78) {
            t = static_cast<uintptr_t>(static_cast<intptr_t>(h + 6) + static_cast<int8_t>(b[5]));
        } else {
            continue;
        }
        if (t <= at && at - t < bestGap) { best = h; bestGap = at - t; }
    }
    return best;
}

// The targets of the `call rel32` bytes in [at, at + len) that land in the game's code (a byte scan, not a decoder:
// a stray E8 gives a wrong target, which the setup check below turns down).
std::vector<uintptr_t> callTargets(uintptr_t at, size_t len) {
    std::vector<uintptr_t> out;
    std::vector<uint8_t> b(len);
    if (!peek(at, b.data(), len)) return out;
    for (size_t i = 0; i + 5 <= len; ++i) {
        if (b[i] != 0xE8) continue;
        int32_t rel;
        memcpy(&rel, &b[i + 1], 4);
        const uintptr_t t = static_cast<uintptr_t>(static_cast<intptr_t>(at + i + 5) + rel);
        if (secOf(t) && std::find(out.begin(), out.end(), t) == out.end()) out.push_back(t);
    }
    return out;
}

uintptr_t throughThunk(uintptr_t at) {
    uint8_t b[5];
    if (!peek(at, b, 5) || b[0] != 0xE9) return at;
    int32_t rel;
    memcpy(&rel, b + 1, 4);
    return static_cast<uintptr_t>(static_cast<intptr_t>(at + 5) + rel);
}

size_t spanOf(uintptr_t at, size_t want) {
    const Sec* s = secOf(at);
    if (!s) return 0;
    const size_t left = s->a + s->n - at;
    return left < want ? left : want;
}

// In the setup at `setup`, the handler bound to the method whose name hashes to `hash`: the first
// `lea rcx, [rip + d]` after `mov edx, hash`.
uintptr_t bound(uintptr_t setup, size_t span, uint32_t hash) {
    uint8_t key[5] = {0xBA};
    memcpy(key + 1, &hash, 4);
    const uintptr_t at = findBytes(setup, span, key, 5, nullptr);
    if (!at) return 0;
    const uintptr_t from = at + 5, end = setup + span;
    const size_t n = end - from < 0x100 ? end - from : 0x100;
    static const uint8_t kLea[3] = {0x48, 0x8D, 0x0D};
    const uintptr_t lea = findBytes(from, n, kLea, 3, nullptr);
    int32_t d = 0;
    if (!lea || !peek(lea + 3, &d, 4)) return 0;
    return static_cast<uintptr_t>(static_cast<intptr_t>(lea + 7) + d);
}

// Every method handler reads the scene's handle from its object early on: `mov rcx, [rax + 0x10]`.
bool readsHandle(uintptr_t h) {
    static const uint8_t kRead[4] = {0x48, 0x8B, 0x48, 0x10};
    return secOf(h) && findBytes(h, spanOf(h, 0xA0), kRead, 4, nullptr) != 0;
}

bool isSetup(uintptr_t s) {
    const size_t span = spanOf(s, 0x8000);  // the setup is about 0x5A00 bytes on 1.0.2.1
    return span && bound(s, span, joaatExact("Start")) && bound(s, span, joaatExact("SetRate")) &&
           bound(s, span, joaatExact("IsRunning"));
}

uintptr_t findSetup(uintptr_t from, size_t len) {
    for (uintptr_t t : callTargets(from, spanOf(from, len))) {
        const uintptr_t f = throughThunk(t);
        if (secOf(f) && isSetup(f)) return f;
        for (uintptr_t s : callTargets(f, spanOf(f, 0x200)))
            if (isSetup(s)) return s;
    }
    return 0;
}

void resolve() {
    if (g_idHits.empty()) return fail("CREATE_ANIM_SCENE's code wasn't found in this game build");
    for (uintptr_t m : g_idHits) {
        const Sec* s = secOf(m);
        if (!s) continue;
        const uintptr_t from = m - s->a > 0x100 ? m - 0x100 : s->a;  // the handler is 0x79 bytes on 1.0.2.1
        uintptr_t setup = findSetup(from, static_cast<size_t>(m - from));
        if (!setup) {
            const uintptr_t h = handlerNear(m);
            if (h) setup = findSetup(h, 0x300);
        }
        if (!setup) continue;
        const size_t span = spanOf(setup, 0x8000);
        std::string list;
        for (int i = 0; i < kMethodCount; ++i) {
            const uintptr_t at = bound(setup, span, joaatExact(kMethodNames[i]));
            g_methods[i] = at && readsHandle(at) ? at : 0;
            list += util::fmt("%s%s %s", i ? ", " : "", kMethodNames[i], g_methods[i] ? "found" : "missing");
        }
        const uintptr_t base = reinterpret_cast<uintptr_t>(getGameBase());
        util::log("scenes: anim scene setup at +%llX: %s", static_cast<unsigned long long>(setup - base), list.c_str());
        if (!g_methods[kIsRunning] || !g_methods[kGetRate] || !g_methods[kSetRate] ||
            (!g_methods[kTriggerSkip] && !g_methods[kAbort]))
            return fail("some of the game's scene methods weren't found");
        g_find = 2;
        return;
    }
    fail("the game's anim scene setup wasn't found from CREATE_ANIM_SCENE");
}

// A slice of the search per frame: 16 MB of the game's code, then the rest at once.
void findStep() {
    if (g_find == 0) {
        if (!loadSections()) return fail("the game image can't be read");
        g_find = 1;
        g_secIdx = 0;
        g_cur = g_secs[0].a;
    }
    if (g_find != 1) return;
    uint8_t key[8];
    memcpy(key, &kCreateAnimScene, 8);
    size_t budget = 16u << 20;
    while (budget && g_secIdx < g_secs.size()) {
        const Sec& s = g_secs[g_secIdx];
        const uintptr_t end = s.a + s.n;
        if (g_cur >= end) {
            if (++g_secIdx < g_secs.size()) g_cur = g_secs[g_secIdx].a;
            continue;
        }
        uintptr_t regionEnd = 0;
        if (!readable(g_cur, &regionEnd)) {
            g_cur = regionEnd > g_cur && regionEnd < end ? regionEnd : end;
            continue;
        }
        const uintptr_t limit = regionEnd < end ? regionEnd : end;
        const uintptr_t chunkEnd = limit - g_cur > budget ? g_cur + budget : limit;
        const uintptr_t searchEnd = limit - chunkEnd > 7 ? chunkEnd + 7 : limit;  // a hit across the chunk's end
        for (uintptr_t p = g_cur; p < chunkEnd;) {
            bool fault = false;
            const uintptr_t h = findBytes(p, searchEnd - p, key, 8, &fault);
            if (!h || fault || h >= chunkEnd) break;
            p = h + 1;
            uint8_t op[2];
            if (h - 2 >= s.a && peek(h - 2, op, 2) && (op[0] == 0x48 || op[0] == 0x49) && op[1] >= 0xB8 && op[1] <= 0xBF)
                g_idHits.push_back(h - 2);
        }
        budget -= budget < chunkEnd - g_cur ? budget : chunkEnd - g_cur;
        g_cur = chunkEnd;
    }
    if (g_secIdx >= g_secs.size()) resolve();
}

// ---- calling a method -----------------------------------------------------------------------------------------------

struct Ctx {  // what a native handler is given
    uint64_t* args;
    uint64_t* ret;
    int32_t argc;
    int32_t retc;
    uint64_t spare[8];
};

bool callRaw(uintptr_t fn, uint64_t* cells, int argc, uint64_t* ret) {
    Ctx c;
    memset(&c, 0, sizeof(c));
    c.args = cells;
    c.ret = ret;
    c.argc = argc;
    c.retc = 1;
    __try {
        reinterpret_cast<void (*)(Ctx*)>(fn)(&c);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Method m on the scene whose object is `obj` (a copy: the handlers only read its handle), with `n` cells after it.
bool call(Method m, const uint64_t obj[3], const uint64_t* extra, int n, uint64_t* out) {
    if (g_find != 2 || g_faulted || !g_methods[m]) return false;
    uint64_t copy[3] = {obj[0], obj[1], obj[2]};
    uint64_t cells[8] = {};
    cells[0] = reinterpret_cast<uint64_t>(copy);
    if (n > 7) n = 7;
    for (int i = 0; i < n; ++i) cells[1 + i] = extra[i];
    uint64_t ret[4] = {};
    if (!callRaw(g_methods[m], cells, n + 1, ret)) {
        g_faulted = true;
        g_why = "the game faulted in a scene method";
        util::log("scenes: AnimScene.%s faulted: the Scenes page is off for this session", kMethodNames[m]);
        return false;
    }
    if (out) *out = ret[0];
    return true;
}

float asFloat(uint64_t cell) {
    const uint32_t bits = static_cast<uint32_t>(cell);
    float f;
    memcpy(&f, &bits, 4);
    return f;
}
uint64_t ofFloat(float f) {
    uint32_t bits;
    memcpy(&bits, &f, 4);
    return bits;
}

// ---- the menu's state -----------------------------------------------------------------------------------------------

struct Scene {
    uint64_t id = 0;           // its own number (Tagged::id)
    int tag = 0;               // the content filter's tag (0: not its)
    uint64_t obj[3] = {};
    uint64_t handle = 0;
    uint32_t hash = 0;
    std::string name;
    double madeAt = 0;
    bool started = false;
    uint64_t seq = 0;          // order of starts: the newest is the scene playing
    float rate = 1.f;          // its rate when last looked at
    float scriptRate = 1.f;    // the rate the scripts gave it
    float lastSet = 1.f;       // the rate the menu set last
    bool rated = false;        // the menu's rate is on it
    float filterSpeed = 0.f;   // the content filter's speed on it (0: none, Playback Rate applies)
    bool running = false;      // IsRunning at the last look
    int starts = 0;
    double startedAt = 0, endedAt = 0;
};
std::deque<Scene> g_scenes;
uint64_t g_seq = 0;
uint64_t g_nextId = 0;
std::function<int(uint32_t, const std::string&)> g_classify;
float g_rate = 1.f;            // Playback Rate
float g_rateWas = 1.f;
bool g_log = false;            // Log Scenes
bool g_watching = false;
double g_nextPoll = 0;

void sceneLog(const std::string& line) {
    if (!g_log) return;
    FILE* f = nullptr;
    if (_wfopen_s(&f, (util::dataDir() + L"scenes.log").c_str(), L"ab") || !f) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    fprintf(f, "%02d:%02d:%02d.%03d %s\r\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, line.c_str());
    fclose(f);
}

void drain(double now) {
    Made got[64];
    int n = 0;
    AcquireSRWLockExclusive(&g_qLock);
    n = g_qn;
    if (n) memcpy(got, g_q, sizeof(Made) * n);
    g_qn = 0;
    ReleaseSRWLockExclusive(&g_qLock);
    for (int i = 0; i < n; ++i) {
        const Made& m = got[i];
        Scene s;
        memcpy(s.obj, m.obj, sizeof(s.obj));
        s.handle = m.handle;
        s.hash = m.hash;
        s.name = m.name[0] ? std::string(m.name) : util::fmt("#%08x", m.hash);
        s.madeAt = now;
        s.id = ++g_nextId;
        if (g_classify) s.tag = g_classify(m.hash, std::string(m.name));
        sceneLog(util::fmt("CREATE_ANIM_SCENE(0x%08x) -> 0x%llx scene 0x%llx %s%s", m.hash, static_cast<unsigned long long>(m.handle),
                           static_cast<unsigned long long>(m.obj[2]), s.name.c_str(),
                           s.tag ? util::fmt("  (content filter: tag %d)", s.tag).c_str() : ""));
        // A handle the game used again: the new scene replaces the old one's record.
        for (auto it = g_scenes.begin(); it != g_scenes.end();)
            it = it->obj[2] == s.obj[2] ? g_scenes.erase(it) : it + 1;
        if (g_scenes.size() >= 64) g_scenes.pop_front();
        g_scenes.push_back(std::move(s));
    }
    const LONG dropped = InterlockedExchange(&g_qDropped, 0);
    if (dropped) sceneLog(util::fmt("%ld scene(s) made in one frame weren't kept", static_cast<long>(dropped)));
}

// Scene s's rate when last looked at, and the rate kept on it: the content filter's speed, else the menu's Playback Rate,
// times the rate its scripts gave it. 1 when a rate was set.
int applyRate(Scene& s) {
    uint64_t rc = 0;
    if (!call(kGetRate, s.obj, nullptr, 0, &rc)) return 0;
    const float cur = asFloat(rc);
    s.rate = cur;
    const float mult = s.filterSpeed > 0.f ? s.filterSpeed : g_rate;
    const bool want = std::fabs(mult - 1.f) > 0.001f;
    if (!want && !s.rated) return 0;
    // First look, or the scripts set another rate since (a hold, a speed-up of their own): that's theirs.
    if (!s.rated || std::fabs(cur - s.lastSet) > 0.01f) s.scriptRate = cur;
    const float target = s.scriptRate > 0.f && std::isfinite(s.scriptRate) ? s.scriptRate * mult : s.scriptRate;
    int set = 0;
    if (std::fabs(cur - target) > 0.01f) {
        const uint64_t cell = ofFloat(target);
        if (call(kSetRate, s.obj, &cell, 1, nullptr)) {
            set = 1;
            s.rate = target;
        }
    }
    s.lastSet = target;
    s.rated = want;
    return set;
}

// The scenes looked at (every one, or only the content filter's tagged ones): started, ended, their rate. How many were
// set a rate.
int poll(double now, bool taggedOnly = false) {
    int set = 0;
    for (auto it = g_scenes.begin(); it != g_scenes.end();) {
        Scene& s = *it;
        if (taggedOnly && !s.tag) {
            ++it;
            continue;
        }
        uint64_t r = 0;
        if (!call(kIsRunning, s.obj, nullptr, 0, &r)) {
            if (g_faulted) return set;
            ++it;
            continue;
        }
        const bool running = (r & 0xFF) != 0;
        s.running = running;
        if (!running) {
            if (s.started) {
                sceneLog(util::fmt("ended: scene 0x%llx %s", static_cast<unsigned long long>(s.obj[2]), s.name.c_str()));
                if (!s.tag) {
                    it = g_scenes.erase(it);
                    continue;
                }
                // The content filter's: kept, in case its script starts it again.
                s.started = false;
                s.endedAt = now;
                s.rated = false;
                ++it;
                continue;
            }
            const double since = s.endedAt > s.madeAt ? s.endedAt : s.madeAt;
            if (now - since > 600) {  // not started (again) within 10 minutes: let go
                it = g_scenes.erase(it);
                continue;
            }
            ++it;
            continue;
        }
        if (!s.started) {
            s.started = true;
            s.seq = ++g_seq;
            s.rated = false;
            ++s.starts;
            s.startedAt = now;
            sceneLog(util::fmt("started: scene 0x%llx %s%s", static_cast<unsigned long long>(s.obj[2]), s.name.c_str(),
                               s.starts > 1 ? " (again)" : ""));
            if (g_log) util::notify("Scene: %s", s.name.c_str());
        }
        set += applyRate(s);
        ++it;
    }
    return set;
}

bool anyTagged() {
    for (const Scene& s : g_scenes)
        if (s.tag) return true;
    return false;
}

Scene* byId(uint64_t id) {
    for (Scene& s : g_scenes)
        if (s.id == id) return &s;
    return nullptr;
}

Scene* playing() {
    Scene* best = nullptr;
    for (Scene& s : g_scenes)
        if (s.started && (!best || s.seq > best->seq)) best = &s;
    return best;
}

bool usable(bool say) {
    if (g_find == 2 && !g_faulted && g_watching) return true;
    if (say) {
        if (!g_why.empty()) util::notify("Scenes aren't available: %s", i18n::tr(g_why).c_str());
        else util::notify("Still looking for the game's scene code: try again in a moment");
    }
    return false;
}

void skipNow() {
    if (!usable(true)) return;
    poll(util::now());
    Scene* s = playing();
    if (!s) return util::notify("No scene is playing");
    uint64_t can = 0;
    const bool canSkip = call(kCanSkip, s->obj, nullptr, 0, &can) && (can & 0xFF) != 0;
    const char* how = nullptr;
    if (canSkip && call(kTriggerSkip, s->obj, nullptr, 0, nullptr)) {
        how = "TriggerSkip";
    } else {
        const uint64_t zeros[3] = {0, 0, 0};
        if (call(kAbort, s->obj, zeros, 3, nullptr)) how = "Abort(0,0,0)";
    }
    if (!how) return util::notify("Couldn't skip the scene: the game's scene methods weren't found");
    util::log("scenes: skip on scene 0x%llx %s: CanSkip said %d, %s", static_cast<unsigned long long>(s->obj[2]), s->name.c_str(),
              canSkip ? 1 : 0, how);
    sceneLog(util::fmt("menu: skip on scene 0x%llx %s: CanSkip said %d, %s", static_cast<unsigned long long>(s->obj[2]),
                       s->name.c_str(), canSkip ? 1 : 0, how));
    util::notify("Skipped: %s", s->name.c_str());
}

void onRate() {
    if (!std::isfinite(g_rate) || g_rate <= 0.f) g_rate = 1.f;
    if (!usable(false)) return;  // kept: put on the scenes once the page works
    const int set = poll(util::now());
    if (std::fabs(g_rate - g_rateWas) > 0.001f) {
        util::log("scenes: playback rate x%.2f (was x%.2f), %d running scene(s) set", g_rate, g_rateWas, set);
        sceneLog(util::fmt("menu: playback rate x%.2f (was x%.2f), %d running scene(s) set", g_rate, g_rateWas, set));
        g_rateWas = g_rate;
    }
}

std::string nowText() {
    if (!usable(false)) return i18n::tr("none");
    const Scene* s = playing();
    if (!s) return i18n::tr("none");
    if (std::fabs(s->rate - 1.f) > 0.01f) return util::fmt("%s (x%.2f)", s->name.c_str(), s->rate);
    return s->name;
}

std::string statusText() {
    if (g_faulted || g_find == -1 || (!g_watching && !g_why.empty())) return i18n::tr("Not available");
    if (g_find == 2 && g_watching) return i18n::tr("Ready");
    return i18n::tr("Searching");
}

}  // namespace

int buildMenu() {
    const int id = ui::create("Scenes", "scenes");
    ui::get(id)
        .action("Skip the Scene",
                "Ends the cutscene playing now: the game's own skip when the scene allows one, else the scene is "
                "stopped.",
                [] { skipNow(); })
        .exp()
        .real("Playback Rate", &g_rate, 0.25f, 8.0f, 0.25f, "%.2fx",
              "How fast cutscenes play, now and as they start. The rest of the game keeps its speed, and a scene the "
              "game holds stays held.",
              [] { onRate(); })
        .exp()
        .noSave()  // always starts at 1x, as the game plays them
        .toggle("Log Scenes", &g_log,
                "Names each scene as it starts (a notification), and writes every scene the game makes, starts and "
                "ends to Aerosine\\scenes.log.")
        .info("Scene", "The cutscene playing now, by name (or its name hash), and its rate when it isn't 1x.",
              [] { return nowText(); })
        .info("Status",
              "Whether Aerosine found the game's scene code (it looks once, just after the game starts). "
              "ViceHook.log says what it found.",
              [] { return statusText(); });
    return id;
}

void tick(double now) {
    if (!g_watching && g_why.empty()) {
        // Once: every CREATE_ANIM_SCENE a game script makes (ViceHook 0.10.0 and later).
        using WatchFn = BOOL (*)(uint64_t, NativeWatcher);
        HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
        auto watch = vh ? reinterpret_cast<WatchFn>(reinterpret_cast<void*>(GetProcAddress(vh, "nativeWatch"))) : nullptr;
        if (!watch) {
            g_why = "this ViceHook.dll can't watch natives (0.10.0 and later can)";
            util::log("scenes: not available: %s", g_why.c_str());
            return;
        }
        if (!watch(kCreateAnimScene, &watcher)) {
            g_why = "ViceHook can't watch CREATE_ANIM_SCENE in this game build";
            util::log("scenes: not available: %s", g_why.c_str());
            return;
        }
        g_watching = true;
        util::log("scenes: watching CREATE_ANIM_SCENE");
    }
    if (!g_watching) return;
    if (g_find == 0 || g_find == 1) findStep();
    drain(now);
    if (g_find != 2 || g_faulted) return;
    if (now >= g_nextPoll) {
        g_nextPoll = now + 0.1;
        poll(now);
    } else if (anyTagged()) {
        poll(now, true);  // the content filter's scenes: every frame, so it acts on the frame one starts
    }
}

// ---- For the content filter ------------------------------------------------------------------------------------------

void setClassifier(std::function<int(uint32_t, const std::string&)> fn) { g_classify = std::move(fn); }

std::vector<Tagged> tagged() {
    std::vector<Tagged> out;
    for (const Scene& s : g_scenes) {
        if (!s.tag) continue;
        Tagged t;
        t.id = s.id;
        t.tag = s.tag;
        t.hash = s.hash;
        t.name = s.name;
        t.running = s.running;
        t.starts = s.starts;
        t.startedAt = s.startedAt;
        t.endedAt = s.endedAt;
        out.push_back(std::move(t));
    }
    return out;
}

bool ready() { return g_find == 2 && !g_faulted && g_watching; }
std::string status() { return statusText(); }
std::string why() { return g_why; }

bool hasMethod(const char* method) {
    if (g_find != 2 || g_faulted || !method) return false;
    for (int i = 0; i < kMethodCount; ++i)
        if (std::strcmp(kMethodNames[i], method) == 0) return g_methods[i] != 0;
    return false;
}

int ask(uint64_t id, const char* method) {
    const Scene* s = byId(id);
    if (!s || !method) return -1;
    for (int i = 0; i < kMethodCount; ++i) {
        if (std::strcmp(kMethodNames[i], method) != 0) continue;
        uint64_t r = 0;
        if (!call(static_cast<Method>(i), s->obj, nullptr, 0, &r)) return -1;
        return (r & 0xFF) != 0 ? 1 : 0;
    }
    return -1;
}

bool triggerSkip(uint64_t id) {
    const Scene* s = byId(id);
    return s && call(kTriggerSkip, s->obj, nullptr, 0, nullptr);
}

bool abort(uint64_t id) {
    const Scene* s = byId(id);
    const uint64_t zeros[3] = {0, 0, 0};
    return s && call(kAbort, s->obj, zeros, 3, nullptr);
}

void setSpeed(uint64_t id, float speed) {
    Scene* s = byId(id);
    if (!s) return;
    const float want = std::isfinite(speed) && speed > 0.f ? speed : 0.f;
    if (want == s->filterSpeed) return;
    s->filterSpeed = want;
    if (s->started && ready()) applyRate(*s);  // at once; poll keeps it on the scene
}

void log(const std::string& line) { sceneLog(line); }

bool anyPlaying(int exceptTag) {
    if (!ready()) return false;
    for (const Scene& sc : g_scenes)
        if (sc.started && sc.running && (!exceptTag || sc.tag != exceptTag)) return true;
    return false;
}

}  // namespace aeroscenes

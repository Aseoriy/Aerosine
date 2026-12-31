// Kerosene - entity creation that works when ViceHook's spawn* calls can't.
//
// GTA VI creates entities through async natives that need a token for the *calling script program's*
// create-task type (vicehook/docs/SPAWNING.md). ViceHook finds that program through the game's TLS
// block at gs:[0x58][16]. On VIctory builds where the game's TLS slot is a different one, ViceHook finds no
// program and every spawnVehicle / spawnPed fails with "no ... task type in this script program".
// Seen in game on 2026-12-02: slot 16 had no script context, slot 33 had the context, a program with
// 4 type ranges, and the vehicle / ped / object task types (tokens 32118 / 30611 / 30751).
//
// So Kerosene finds the slot itself: the TLS slot whose block has a script context at +0x1478 whose vtable
// and fn[4] lie in the game image, and whose fn[4] returns a program with type ranges. Everything after
// that is ViceHook's own sequence (spawn.cpp): token lookup, create native, pin the task with the engine's
// strong-handle helper, wait for status 5, read the entity at +0x28, release the pin. Addresses are for
// build 1.0.2.1 (the only build ViceHook supports).
#include "kerosene.h"

#ifdef _WIN32
#include <intrin.h>
#endif

namespace vspawn {
namespace {
constexpr uint32_t kBuild = 1794606036u;
constexpr uint64_t kPinRva = 0x381A110, kUnpinRva = 0x205D410;
constexpr uint64_t kVehicleTask = 0xB160382E3F59FF92ull, kPedTask = 0x50C400F33D4A0D55ull;
constexpr uint64_t kCreateVehicle = 0xE964952958DEF7B3ull, kCreatePed = 0x84FAC91ED5FE7B56ull;
// Objects (0.12.0, Spawn by Hash): the game's object create task and VI_CREATE_OBJECT_ASYNC (vicehook/docs/SPAWNING.md),
// as Kyuhl wrote it first for his Spooner (pull request #106).
constexpr uint64_t kObjectTask = 0x5A67CA801EB43EC7ull, kCreateObject = 0xB5D931480F975EE7ull;
constexpr int kMaxFrames = 300;
// 0.13.1: a create is waited for by time too, at least kMaxWaitS. 300 frames alone were 2 s at 144 FPS: a create the
// game was still busy with (streaming, or no room for one more ped with ~120 spawned) was given up on while it kept
// running, then asked for again (ViceHook's spawn*, then the caller's retry), and when room came back every one of
// them landed: animals and people nobody asked for (a report: three Florida Bobcats after Delete All).
constexpr double kMaxWaitS = 12.0;
constexpr double kLateWatchS = 600.0;  // a create given up on is watched this long for what it makes
constexpr int kGiveFrames = 90;  // an item give reports back within a few frames

uint64_t g_imgLo = 0, g_imgHi = 0;
int g_slot = -1;

bool readable(uint64_t p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000) {
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & 0xEE))
            return false;
    }
    return true;
}
uint64_t rd64(uint64_t p) { return readable(p, 8) ? *reinterpret_cast<uint64_t*>(p) : 0; }
uint32_t rd32(uint64_t p) { return readable(p, 4) ? *reinterpret_cast<uint32_t*>(p) : 0; }

bool imageRange() {
    if (g_imgHi) return true;
    uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    if (!readable(base, 0x400)) return false;
    uint32_t pe = rd32(base + 0x3C);
    uint32_t size = rd32(base + pe + 0x18 + 0x38);  // OptionalHeader.SizeOfImage
    if (!size) return false;
    g_imgLo = base;
    g_imgHi = base + size;
    return true;
}
bool inImage(uint64_t p) { return p >= g_imgLo && p < g_imgHi; }

// The game's TLS block for this OS thread (fibers can move between OS threads at WAIT: call each time).
#ifdef _WIN32
uint64_t blockAt(int slot) { return rd64(__readgsqword(0x58) + uint64_t(slot) * 8); }
#else
uint64_t blockAt(int) { return 0; }  // simulator: no game TLS, so creation falls back to ViceHook's calls
#endif

// The script program the task builder would use, through slot `slot`; 0 if that slot isn't the game's.
uint64_t programVia(int slot) {
    uint64_t blk = blockAt(slot);
    uint64_t ctx = blk ? rd64(blk + 0x1478) : 0;
    uint64_t vt = ctx && readable(ctx, 8) ? rd64(ctx) : 0;
    uint64_t f4 = vt && inImage(vt) ? rd64(vt + 0x20) : 0;
    if (!f4 || !inImage(f4)) return 0;
    uint64_t prog = reinterpret_cast<uint64_t (*)(uint64_t)>(f4)(ctx);
    uint32_t count = prog ? rd32(prog + 0x144) : 0;
    return (count > 0 && count <= 64 && readable(rd64(prog + 0x148), 24)) ? prog : 0;
}

uint64_t currentProgram() {
    if (!imageRange()) return 0;
    if (g_slot >= 0) {
        if (uint64_t p = programVia(g_slot)) return p;
    }
    for (int k = 0; k < 128; ++k) {
        if (uint64_t p = programVia(k)) {
            if (k != g_slot) util::log("spawn: the game's TLS slot is %d (ViceHook assumes 16)", k);
            g_slot = k;
            return p;
        }
    }
    return 0;
}

uint32_t tokenScan(uint64_t prog, uint64_t typeHash);
// Kept per program and type, found or not (0.13.1): a type a program doesn't have was searched for again on every
// spawn, a page check per 4 KiB of ~6 MB of type records, slow under Wine.
uint32_t tokenFor(uint64_t prog, uint64_t typeHash) {
    struct K { uint64_t prog, hash; uint32_t tok; };
    static std::vector<K> known;
    for (const K& k : known)
        if (k.prog == prog && k.hash == typeHash) return k.tok;
    const uint32_t t = tokenScan(prog, typeHash);
    if (known.size() > 256) known.clear();
    known.push_back({prog, typeHash, t});
    return t;
}
uint32_t tokenScan(uint64_t prog, uint64_t typeHash) {
    static uint64_t cProg = 0, cHash = 0;
    static uint32_t cTok = 0;
    if (prog == cProg && typeHash == cHash) return cTok;
    uint64_t tab = rd64(prog + 0x148);
    uint32_t count = rd32(prog + 0x144);
    for (uint32_t i = 0; i < count && i < 64; ++i) {
        uint64_t e = tab + i * 24ull;
        if (!readable(e, 24)) break;
        uint64_t recs = rd64(rd64(e) + 0x30);
        uint32_t base = rd32(e + 0x10), end = rd32(e + 0x14);
        if (!recs || end <= base || end - base > 200000) continue;
        for (uint32_t first = base; first < end; first += 1024) {
            uint32_t n = std::min<uint32_t>(1024, end - first);
            uint64_t blk = recs + uint64_t(first - base) * 136;
            if (!readable(blk, size_t(n) * 136)) break;
            for (uint32_t t = 0; t < n; ++t)
                if (*reinterpret_cast<uint64_t*>(blk + uint64_t(t) * 136 + 0x10) == typeHash) {
                    cProg = prog, cHash = typeHash, cTok = first + t;
                    return cTok;
                }
        }
    }
    return 0;
}

// ---- a program lent for one create call (0.13.1) ---------------------------------------------------------------------
// The create natives take a task type token of the *calling* script program: the game asks the current script thread
// (TLS block + 0x1478) for its program (its vtable's fn[4]) and looks the token up there. ViceHook runs plugins in the
// script thread that calls PLAYER_PED_ID on most frames. In a report from chapter 3 that was the only thread calling it,
// and its program imports no module that has the vehicle, ped or item create types: every vehicle and model change
// failed ("this script program has no vehicle task type"), ViceHook's own spawnVehicle the same.
// So, when the program has no token for a type, a program it imports (or the shared runtime program, which nearly every
// program imports) that has one is lent for the call: the thread's field fn[4] answers from is set to it, fn[4] is asked
// again to make sure it now answers with the lender, the create native is called, and the field is set back at once.
// All of it on this thread, inside the script's own native call: nothing else runs that script meanwhile. The thread
// (who owns what's made) stays the same. settings.ini spawn_borrow=1 lends for every create (to try it on any save).
constexpr uint32_t kLibName = 0x08D17348u;  // the shared runtime program (ViceHook's flow.cpp)
constexpr uint64_t kLibBases[] = {0x550000000ull, 0x548000000ull};  // where it and the type module have been seen

bool looksLikeProgram(uint64_t p) {
    if (!readable(p, 0x150)) return false;
    const uint32_t n = rd32(p + 0x144);
    return n > 0 && n <= 512 && readable(rd64(p + 0x148), 24);
}
// A program that has a token for `hash`: one `prog` imports (and the ones those import), then the shared runtime.
uint64_t lenderFor(uint64_t prog, uint64_t hash) {
    struct K { uint64_t prog, hash, lender; };
    static std::vector<K> known;
    for (const K& k : known)
        if (k.prog == prog && k.hash == hash) return k.lender;
    uint64_t found = 0;
    std::vector<uint64_t> seen{prog}, queue{prog};
    for (size_t qi = 0; qi < queue.size() && qi < 64 && !found; ++qi) {
        const uint64_t at = queue[qi];
        const uint64_t tab = rd64(at + 0x148);
        const uint32_t n = std::min<uint32_t>(rd32(at + 0x144), 512);
        for (uint32_t i = 0; i < n && !found; ++i) {
            const uint64_t e = tab + i * 24ull;
            if (!readable(e, 24)) break;
            const uint64_t imp = rd64(e);
            if (!imp || std::find(seen.begin(), seen.end(), imp) != seen.end() || !looksLikeProgram(imp)) continue;
            seen.push_back(imp);
            if (tokenFor(imp, hash)) found = imp;
            else queue.push_back(imp);
        }
    }
    for (uint64_t b : kLibBases)
        if (!found && b != prog && looksLikeProgram(b) && tokenFor(b, hash)) found = b;
    if (known.size() > 64) known.clear();
    known.push_back({prog, hash, found});
    return found;
}
// Where fn[4] reads the program from, once found: a field of the script thread (`second` < 0) or, one level down, of
// the block a thread field points at (in game it isn't the thread itself: the program changes with the function the
// script is running, so it's the VM's current frame, thread +0x48, which holds {function, program}).
struct LendPath { int first = -1, second = -1; };
LendPath g_lendPath;
bool g_borrowAlways = false, g_borrowRead = false;
// The program lent while it lives; set back when it goes (one create call).
struct Lend {
    uint64_t at = 0, was = 0;
    bool begin(uint64_t lender, std::string* why) {
        const uint64_t ctx = blockAt(g_slot) ? rd64(blockAt(g_slot) + 0x1478) : 0;
        const uint64_t vt = ctx && readable(ctx, 8) ? rd64(ctx) : 0;
        const uint64_t f4 = vt && inImage(vt) ? rd64(vt + 0x20) : 0;
        if (!f4 || !inImage(f4)) { *why = "the script thread can't be read"; return false; }
        auto ask = [&] { return reinterpret_cast<uint64_t (*)(uint64_t)>(f4)(ctx); };
        const uint64_t own = ask();
        if (!own) { *why = "the script thread has no program now"; return false; }
        // Only a field holding the program now is tried, and set back unless the game then answers with the lender.
        auto tryAt = [&](uint64_t a) {
            if (!readable(a, 8) || rd64(a) != own) return false;
            *reinterpret_cast<uint64_t*>(a) = lender;
            if (ask() == lender) {
                at = a;
                was = own;
                return true;
            }
            *reinterpret_cast<uint64_t*>(a) = own;
            return false;
        };
        // The block a thread field points at, if it may hold the frame: readable, not the game image, not a program
        // (a program is shared by every script running it: never written), not the thread itself.
        auto block = [&](int off) -> uint64_t {
            const uint64_t p = rd64(ctx + uint64_t(off));
            if (!p || p == ctx || p == own || inImage(p) || !readable(p, 0x100) || looksLikeProgram(p)) return 0;
            return p;
        };
        auto via = [&](const LendPath& lp) {
            if (lp.first < 0) return false;
            if (lp.second < 0) return tryAt(ctx + uint64_t(lp.first));
            const uint64_t p = block(lp.first);
            return p && tryAt(p + uint64_t(lp.second));
        };
        if (via(g_lendPath)) return true;
        auto found = [&](int f, int s2) {
            if (g_lendPath.first != f || g_lendPath.second != s2) {
                if (s2 < 0) util::log("spawn: the script thread keeps its program at +0x%X", f);
                else util::log("spawn: the script thread's program is at [thread +0x%X] +0x%X", f, s2);
            }
            g_lendPath = {f, s2};
            return true;
        };
        // The frame first (thread +0x48, ViceHook's flow.cpp), then the other thread fields, then the thread itself.
        std::vector<int> firsts{0x48};
        for (int off = 8; off < 0x100; off += 8)
            if (off != 0x48) firsts.push_back(off);
        for (int f : firsts) {
            const uint64_t p = block(f);
            if (!p) continue;
            for (int s2 = 0; s2 < 0x100; s2 += 8)
                if (tryAt(p + uint64_t(s2))) return found(f, s2);
        }
        for (int off = 8; off < 0x400; off += 8)
            if (tryAt(ctx + uint64_t(off))) return found(off, -1);
        // Not found: what's needed to find it is logged once (the routine's first bytes and the thread's fields).
        static bool dumped = false;
        if (!dumped) {
            dumped = true;
            std::string code, fields;
            for (int i = 0; i < 48; ++i) code += util::fmt("%02X", readable(f4 + uint64_t(i), 1) ? *reinterpret_cast<const uint8_t*>(f4 + uint64_t(i)) : 0);
            for (int off = 0x08; off < 0xA0; off += 8) fields += util::fmt(" +%02X=%llX", off, (unsigned long long)rd64(ctx + uint64_t(off)));
            util::log("spawn: lending: fn[4] at game+0x%llX (%s), program %llX, thread%s", (unsigned long long)(f4 - g_imgLo), code.c_str(),
                      (unsigned long long)own, fields.c_str());
        }
        *why = "the script thread's program couldn't be lent";
        return false;
    }
    ~Lend() {
        if (at) *reinterpret_cast<uint64_t*>(at) = was;
    }
};
// The token for `hash`, and the program to lend for the call (0: the program's own).
bool tokenOrLender(uint64_t& prog, uint64_t hash, const char* what, uint32_t* token, uint64_t* lender, std::string* why) {
    if (!g_borrowRead) {
        g_borrowRead = true;
        util::Ini ini;
        ini.load(util::dataDir() + L"settings.ini");
        g_borrowAlways = ini.geti("spawn_borrow", 0) != 0;
        if (g_borrowAlways) util::log("spawn: spawn_borrow=1: every create lends another program (a test)");
    }
    *lender = 0;
    *token = g_borrowAlways ? 0 : tokenFor(prog, hash);
    // The program is the one of the function the script is running when it calls PLAYER_PED_ID: a few frames on, it
    // may be in another that has the type (nothing changed for anyone whose program has it).
    for (int f = 0; f < 5 && !*token && !g_borrowAlways; ++f) {
        WAIT(0);
        if (const uint64_t p = currentProgram()) {
            prog = p;
            *token = tokenFor(prog, hash);
        }
    }
    if (*token) return true;
    const uint64_t l = lenderFor(prog, hash);
    *token = l ? tokenFor(l, hash) : 0;
    static std::vector<std::pair<uint64_t, uint64_t>> said;
    if (std::find(said.begin(), said.end(), std::make_pair(prog, hash)) == said.end()) {
        said.emplace_back(prog, hash);
        util::log("spawn: this script program (%08X) has no %s task type%s; %s", rd32(prog + 0x10), what, g_borrowAlways ? " asked for (spawn_borrow)" : "",
                  *token ? util::fmt("program %08X lends its (token %u) for the create", rd32(l + 0x10), *token).c_str()
                         : "no program it imports has one either");
    }
    if (!*token) {
        *why = util::fmt("this script program has no %s task type, and none it imports has", what);
        return false;
    }
    *lender = l;
    return true;
}

bool g_timedOut = false;  // the last create was given up on while the game still had it

// Creates given up on (0.13.1): still pinned (releasing a running task corrupted the heap in ViceHook's tests), watched
// every frame (tickLate) and, once the game finishes one, what it made is deleted: Kerosene said it couldn't spawn it,
// and nothing else knows of it.
struct Late {
    uint64_t holder[4] = {};
    double since = 0;
    std::string what;
};
std::vector<Late> g_late;

// Where a strong handle's object is now (the GC moves objects): heap context [block + 0x1470],
// slots at +0x1610, stride at +0x161C, each slot `object | 1 << 56`.
uint64_t resolveStrong(uint32_t handle) {
    uint64_t blk = blockAt(g_slot);
    uint64_t heap = blk ? rd64(blk + 0x1470) : 0;
    if (!heap) return 0;
    uint64_t slots = rd64(heap + 0x1610);
    uint32_t stride = rd32(heap + 0x161C);
    if (!slots || !stride) return 0;
    return rd64(slots + uint64_t((handle >> 4) & 0xFFFFFF) * stride) & 0x00FFFFFFFFFFFFFFull;
}

bool finish(uint64_t task, Entity* out, const char* what, std::string* why) {
    *out = Entity{};
    if (!readable(task, 0x40)) { *why = "the create native returned no task"; return false; }
    uint64_t holder[4] = {};
    reinterpret_cast<void (*)(void*, void*)>(g_imgLo + kPinRva)(holder, reinterpret_cast<void*>(task));
    uint32_t handle = uint32_t(holder[0]);
    if (!handle) { *why = "couldn't hold the task (pin gave no handle)"; return false; }
    const double deadline = util::now() + kMaxWaitS;
    for (int frame = 0; frame < kMaxFrames || util::now() < deadline; ++frame) {
        uint64_t at = resolveStrong(handle);
        if (at && readable(at, 0x40)) {
            const uint64_t* q = reinterpret_cast<const uint64_t*>(at);
            if (((q[2] >> 16) & 0xFF) == 5) {
                uint64_t err = q[4], a = q[5], b = q[6];
                reinterpret_cast<void (*)(void*, void*)>(g_imgLo + kUnpinRva)(holder, nullptr);  // only once done
                if (err) { *why = "the game refused it"; return false; }
                out->a = a;
                out->b = b;
                if (!out->valid()) { *why = "the task finished with no entity"; return false; }
                return true;
            }
        }
        WAIT(0);
    }
    // A running task must not be released (that corrupted the heap in ViceHook's tests): leave it pinned, and watch it
    // so what it makes when it finishes is taken away again (tickLate).
    *why = util::fmt("the game hadn't made it after %.0f s", kMaxWaitS);
    g_timedOut = true;
    Late l;
    memcpy(l.holder, holder, sizeof(holder));
    l.since = util::now();
    l.what = what;
    g_late.push_back(l);
    util::log("spawn: %s still being made by the game after %.0f s: not asked for again, and what it makes is removed "
              "when it lands (%zu waiting)", what, kMaxWaitS, g_late.size());
    return false;
}

bool ready(std::string* why) {
    if (getGameVersion() != kBuild) { *why = "only build 1.0.2.1 is known"; return false; }
    if (!imageRange()) { *why = "game image not found"; return false; }
    return true;
}
}  // namespace

bool vehicle(uint64_t key, Vector3 pos, float heading, Vehicle* out, std::string* why) {
    std::string w;
    g_timedOut = false;
    if (!why) why = &w;
    if (!ready(why)) return false;
    uint64_t prog = currentProgram();
    if (!prog) { *why = "no script program found on any TLS slot"; return false; }
    uint32_t token = 0;
    uint64_t lender = 0;
    if (!tokenOrLender(prog, kVehicleTask, "vehicle", &token, &lender, why)) return false;
    // ViceHook's block (spawn.cpp): model +0x00, -1 at +0x1C, position +0x20, heading +0x30, flags 0x10100 +0x38,
    // -1.0f at +0x54, then the cancel token (0) and the type token.
    // (+0x08 is the game's per-model field: 0 works; a mod kit hash there never finishes, tested 2026-12-06. +0x1C
    // doesn't pick a version either: versions are presets, applied after creation, vehpresets.cpp.)
    uint64_t cells[14] = {key, 0, 0, 0xFFFFFFFF00000000ull};
    memcpy(&cells[4], &pos, 12);
    memcpy(&cells[6], &heading, 4);
    cells[7] = 0x10100;
    cells[10] = 0xBF80000000000000ull;
    cells[13] = token;
    uint64_t task = 0;
    {
        Lend lend;
        if (lender && !lend.begin(lender, why)) return false;
        nativeInit(kCreateVehicle);
        for (uint64_t c : cells) nativePush64(c);
        task = nativeCall()[0];
    }  // the program set back
    return finish(task, out, "vehicle", why);
}

bool ped(uint64_t key, Vector3 pos, float heading, Ped* out, std::string* why) {
    std::string w;
    g_timedOut = false;
    if (!why) why = &w;
    if (!ready(why)) return false;
    uint64_t prog = currentProgram();
    if (!prog) { *why = "no script program found on any TLS slot"; return false; }
    uint32_t token = 0;
    uint64_t lender = 0;
    if (!tokenOrLender(prog, kPedTask, "ped", &token, &lender, why)) return false;
    // The game's own calls: model, position, heading, true, false, true, (unread), per-call u64 (0 works),
    // -15793149, true, two cells {0, managed object} (0, 0 work), type token.
    uint64_t cells[14] = {key, 0, 0, 0, 1, 0, 1, 0, 0, static_cast<uint32_t>(-15793149), 1, 0, 0, token};
    memcpy(&cells[1], &pos, 16);
    memcpy(&cells[3], &heading, 4);
    uint64_t task = 0;
    {
        Lend lend;
        if (lender && !lend.begin(lender, why)) return false;
        nativeInit(kCreatePed);
        for (uint64_t c : cells) nativePush64(c);
        task = nativeCall()[0];
    }
    return finish(task, out, "ped", why);
}

// An object (a prop): ViceHook's call (spawn.cpp spawnObject), through the slot found here. The game's own calls: model,
// position, false, true, (unread), false, false, 0, the cancel token, the type token.
bool object(uint64_t key, Vector3 pos, Object* out, std::string* why, bool dynamic) {
    std::string w;
    g_timedOut = false;
    if (!why) why = &w;
    if (!ready(why)) return false;
    uint64_t prog = currentProgram();
    if (!prog) { *why = "no script program found on any TLS slot"; return false; }
    uint32_t token = 0;
    uint64_t lender = 0;
    if (!tokenOrLender(prog, kObjectTask, "object", &token, &lender, why)) return false;
    uint64_t cells[11] = {key, 0, 0, 0, 1, 0, 0, 0, 0, 0, token};
    memcpy(&cells[1], &pos, 16);
    // 0.14.1: cell 6 sits where GTA V's CREATE_OBJECT has "dynamic" (network, script host, dynamic). The game's own
    // calls pass false, and every prop made that way stayed static (no physics) in game whatever was done after:
    // Spooner's props hung in the air when let go (ViceHook.log: frozen 0, static 1 after waking them twice).
    cells[6] = dynamic ? 1 : 0;
    uint64_t task = 0;
    {
        Lend lend;
        if (lender && !lend.begin(lender, why)) return false;
        nativeInit(kCreateObject);
        for (uint64_t c : cells) nativePush64(c);
        task = nativeCall()[0];
    }
    return finish(task, out, "object", why);
}

// Give an inventory item (weapons are items for the story characters, whose inventory is persistent):
// VI_GIVE_ITEM_TO_PED_ASYNC (ped, 48-byte item block, cancel token, type token) -> task. The block is the one the
// scripts fill (ScriptHook VI's notes): +0x10 item hash, +0x18 count | -1 << 32, +0x24 reason "DEFAULT", +0x28 1.
bool giveItemRaw(const Ped& p, uint32_t item, uint64_t c3, uint64_t c4, uint64_t c5, std::string* why);
bool giveItem(const Ped& p, uint32_t item, int count, std::string* why) {
    return giveItemRaw(p, item, uint64_t(uint32_t(count)) | (0xFFFFFFFFull << 32), 0xE4DF46D5ull << 32, 1, why);
}
bool giveItemRaw(const Ped& p, uint32_t item, uint64_t c3, uint64_t c4, uint64_t c5, std::string* why) {
    const uint64_t none[2] = {0, 0};
    return giveItemRawTo(p, none, item, c3, c4, c5, why);
}
// The block's first 16 bytes (0.13.0): an inventory item's GUID, tried as where the item goes (a weapon part onto its
// gun, research/weapons/CATALOG.md); zeros for the character, as every give before.
bool giveItemRawTo(const Ped& p, const uint64_t parent[2], uint32_t item, uint64_t c3, uint64_t c4, uint64_t c5, std::string* why) {
    std::string w;
    if (!why) why = &w;
    if (failsafe::inventoryGone() && game::leadOf(p) >= 0) return !failsafe::inventoryGone(why);  // 0.15.5 (#454): never into an inventory that lost everything
    if (!ready(why)) return false;
    uint64_t prog = currentProgram();
    if (!prog) { *why = "no script program found on any TLS slot"; return false; }
    uint32_t token = 0;
    uint64_t lender = 0;
    if (!tokenOrLender(prog, kVehicleTask, "item (its report)", &token, &lender, why)) return false;
    uint64_t b[6] = {parent[0], parent[1], item, c3, c4, c5};
    nativeInit(0xF6B90B9A3B4F8493ull);
    nativePush64(p.a);
    nativePush64(p.b);
    for (uint64_t c : b) nativePush64(c);
    nativePush64(0);
    nativePush64(token);
    uint64_t task = 0;
    {
        Lend lend;
        if (lender && !lend.begin(lender, why)) return false;
        task = nativeCall()[0];
    }
    if (!readable(task, 0x40)) { *why = "no task came back"; return false; }
    uint64_t holder[4] = {};
    reinterpret_cast<void (*)(void*, void*)>(g_imgLo + kPinRva)(holder, reinterpret_cast<void*>(task));
    if (!uint32_t(holder[0])) return true;
    for (int frame = 0; frame < kGiveFrames; ++frame) {
        uint64_t at = resolveStrong(uint32_t(holder[0]));
        uint32_t st = at && readable(at, 0x40) ? uint32_t((reinterpret_cast<const uint64_t*>(at)[2] >> 16) & 0xFF) : 0;
        if (frame < 2) util::log("give item %08X: frame %d status %u", item, frame, st);
        if (st >= 5) {
            reinterpret_cast<void (*)(void*, void*)>(g_imgLo + kUnpinRva)(holder, nullptr);
            if (st != 5) *why = util::fmt("status %u", st);
            return st == 5;
        }
        WAIT(0);
    }
    *why = "still running";
    return true;
}

// 0.13.0: a quantity of an item (cards, documents, consumables, tools, treasures, weapon parts). The block, as the
// game's request builder reads it (0x192DA80, read in game_scarlett_master.exe 1.0.2.1): +0x10 item, +0x14 a bundle id
// (0: none), +0x18 the quantity mode (0 the item's default quantity times +0x1C, 1 exactly +0x1C, 2 a fill, 3 and 4
// infinite ammo and clip: weapons), +0x1C the quantity, +0x24 the reason, +0x28 the landing (0 add, 1 swap, 2 store),
// +0x2C kept on the request. giveItem's "count | -1 << 32" is mode `count` with a quantity of -1: one-of-a-kind items
// (weapons, clothing) don't mind, but anything counted got -1 of itself, which adds nothing (status 5 all the same).
bool giveQuantity(const Ped& p, const uint64_t parent[2], uint32_t item, int quantity, uint64_t landing, std::string* why) {
    const uint64_t modeAndQuantity = 1ull | (uint64_t(uint32_t(std::max(1, quantity))) << 32);
    return giveItemRawTo(p, parent, item, modeAndQuantity, 0xE4DF46D5ull << 32, landing, why);
}

int slot() { return g_slot; }

bool lastTimedOut() { return g_timedOut; }
size_t pendingLate() { return g_late.size(); }

// Every frame, script thread (0.13.1): the creates given up on. One the game has finished is let go of, and what it
// made deleted; one still running after kLateWatchS stays pinned and is no longer watched.
void tickLate(double now) {
    if (g_late.empty() || !g_imgLo) return;
    for (size_t i = 0; i < g_late.size();) {
        Late& l = g_late[i];
        const uint64_t at = resolveStrong(uint32_t(l.holder[0]));
        bool drop = now - l.since > kLateWatchS;
        if (at && readable(at, 0x40)) {
            const uint64_t* q = reinterpret_cast<const uint64_t*>(at);
            if (((q[2] >> 16) & 0xFF) == 5) {
                const uint64_t err = q[4];
                Entity e;
                e.a = q[5];
                e.b = q[6];
                reinterpret_cast<void (*)(void*, void*)>(g_imgLo + kUnpinRva)(l.holder, nullptr);
                const bool made = !err && e.valid() && game::exists(e);
                const bool gone = made && game::deleteEntity(e);
                util::log("spawn: the %s given up on %.0f s ago was made after all: %s", l.what.c_str(), now - l.since,
                          !made ? "nothing to remove" : gone ? "removed" : "couldn't be removed");
                drop = true;
            }
        }
        if (drop) g_late.erase(g_late.begin() + long(i));
        else ++i;
    }
}

// Diagnostics (0.13.1): whether the script Kerosene runs in can create vehicles, peds and objects now: by its own task
// types, by a program it imports (lent for the call), or not at all.
std::string status() {
    std::string why;
    if (!ready(&why)) return why;
    const uint64_t prog = currentProgram();
    if (!prog) return i18n::tr("ViceHook's own calls (no script program found)");
    std::string out;
    const std::pair<uint64_t, const char*> kinds[] = {{kVehicleTask, "vehicles"}, {kPedTask, "peds"}, {kObjectTask, "objects"}};
    for (const auto& k : kinds) {
        const char* how = tokenFor(prog, k.first) ? "yes" : lenderFor(prog, k.first) ? "lent" : "NO";
        out += util::fmt("%s%s %s", out.empty() ? "" : ", ", i18n::tr(k.second).c_str(), i18n::tr(how).c_str());
    }
    return out;
}

}  // namespace vspawn

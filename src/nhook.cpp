// Kerosene - hooks on single natives of the game's scripts (the Here menus): a jump at the start of a native's handler, checked first, to
// a stub of ours, and a way on to the game's own. Taken out again on unload. Game build 1.0.2.1 only.
#include "kerosene.h"

#ifdef _MSC_VER
#include <intrin.h>
#include <cstring>
namespace nhook {
namespace {
bool readable(uint64_t p, size_t n) {
    if (p < 0x10000 || p > 0x00007FFFFFFFFFFFull || p + n < p) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000)
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) ||
            !(mi.Protect & 0xEE))
            return false;
    return true;
}
// The two shapes these handlers start with; every byte up to the first jump is position independent.
//   push rsi; sub rsp, NN; cmp dword [rcx+10h], 0; mov rsi, rcx                      (12 bytes, then js rel32)
//   push rsi; push rdi; sub rsp, NN; cmp dword [rcx+10h], 0; mov rsi, rcx            (13 bytes, then js rel8)
//   push rsi; push rdi; push rbx; sub rsp, NN; cmp ...; mov rsi, rcx                 (14 bytes, 5A40EA054C33F259)
// In general: one to four one-byte pushes (rsi, rdi, rbx, rbp), then exactly those three instructions, then the js.
int prologue(const uint8_t* p) {
    int i = 0;
    while (i < 4 && (p[i] == 0x56 || p[i] == 0x57 || p[i] == 0x53 || p[i] == 0x55)) ++i;
    if (!i) return 0;
    if (!(p[i] == 0x48 && p[i + 1] == 0x83 && p[i + 2] == 0xEC)) return 0;  // sub rsp, imm8
    i += 4;
    if (!(p[i] == 0x83 && p[i + 1] == 0x79 && p[i + 2] == 0x10 && p[i + 3] == 0x00)) return 0;  // cmp dword [rcx+10h], 0
    i += 4;
    if (!(p[i] == 0x48 && p[i + 1] == 0x89 && p[i + 2] == 0xCE)) return 0;  // mov rsi, rcx
    i += 3;
    if (!(p[i] == 0x78 || (p[i] == 0x0F && p[i + 1] == 0x88))) return 0;  // js
    return i >= 12 && i <= 15 ? i : 0;
}
// All 16 bytes at `at` in one go, and only while they are still `was`: a game thread sees the old start or the new one, never half of each,
// and a jump another mod put there since isn't written over. False: they were something else.
bool swap16(uint8_t* at, const uint8_t* was, const uint8_t* now) {
    if (reinterpret_cast<uintptr_t>(at) & 15) return false;
    DWORD old = 0;
    if (!VirtualProtect(at, 16, PAGE_EXECUTE_READWRITE, &old)) return false;
    alignas(16) int64_t w[2], n[2];
    memcpy(w, was, 16);
    memcpy(n, now, 16);
    const bool done = _InterlockedCompareExchange128(reinterpret_cast<volatile int64_t*>(at), n[1], n[0], w) != 0;
    DWORD tmp = 0;
    VirtualProtect(at, 16, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), at, 16);
    return done;
}

// One handler of its own for a feature, by RVA. From a script fiber: the script that calls natives right then is this one.
// The game's handler jumps to a cell here, and the cell to the stub. The cells' page is never freed: should another mod have put its jump over
// ours, our bytes can't be taken out any more, and the cell then leads to the game's own code, also once this DLL is gone.
struct Cell { uint8_t jump[8]; void* to; uint8_t own[32]; };  // jmp [to]; the game's first bytes and the way back into its handler
static_assert(sizeof(Cell) == 48);
struct Extra { uint32_t rva = 0; uint8_t* at = nullptr; uint8_t was[16] = {}, ours[16] = {}; int stolen = 0; bool on = false, buried = false; };
Extra g_extra[24];
Cell* g_cells = nullptr;
}  // namespace
bool attach(uint32_t rva, void (*stub)(void*), void (**original)(void*)) {
    const uint8_t* base = static_cast<const uint8_t*>(getGameBase());
    if (!base || getGameVersion() != KEROSENE_GAME_BUILD || !stub || !original) return false;
    int slot = -1;
    for (int i = 0; i < 24; ++i) {
        Extra& h = g_extra[i];
        if ((h.on || h.buried) && h.rva == rva) {
            if (h.buried) {  // still there under another mod's jump: the cell leads to the stub again
                *original = reinterpret_cast<void (*)(void*)>(&g_cells[i].own[0]);
                InterlockedExchangePointer(&g_cells[i].to, reinterpret_cast<void*>(stub));
                h.buried = false;
                h.on = true;
            }
            return true;
        }
        if (slot < 0 && !h.on && !h.buried) slot = i;
    }
    if (slot < 0) return false;
    if (!g_cells) g_cells = static_cast<Cell*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!g_cells) return false;
    Extra& h = g_extra[slot];
    h.rva = rva;
    h.at = const_cast<uint8_t*>(base) + rva;
    if (!readable(reinterpret_cast<uint64_t>(h.at), 16)) return false;
    memcpy(h.was, h.at, 16);
    h.stolen = prologue(h.was);
    if (!h.stolen) {
        util::log("nhook: game+0x%X doesn't start as a native handler does: left alone", rva);
        return false;
    }
    Cell& c = g_cells[slot];
    const uint8_t jump[8] = {0xFF, 0x25, 2, 0, 0, 0, 0x90, 0x90};  // jmp [rip+2]: `to`
    memcpy(c.jump, jump, 8);
    memcpy(c.own, h.was, size_t(h.stolen));
    const uint8_t back[6] = {0xFF, 0x25, 0, 0, 0, 0};
    memcpy(c.own + h.stolen, back, 6);
    const uint64_t rest = reinterpret_cast<uint64_t>(h.at) + uint64_t(h.stolen);
    memcpy(c.own + h.stolen + 6, &rest, 8);
    c.to = reinterpret_cast<void*>(stub);
    FlushInstructionCache(GetCurrentProcess(), &c, sizeof c);
    *original = reinterpret_cast<void (*)(void*)>(&c.own[0]);
    memcpy(h.ours, h.was, 16);
    const uint8_t in[12] = {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0};  // mov rax, cell; jmp rax
    memcpy(h.ours, in, 12);
    const uint64_t to = reinterpret_cast<uint64_t>(&c);
    memcpy(h.ours + 2, &to, 8);
    if (!swap16(h.at, h.was, h.ours)) return false;
    h.on = true;
    util::log("nhook: game+0x%X goes through Aerosine now (%d bytes moved)", rva, h.stolen);
    return true;
}
namespace {
bool out(Extra& h) {  // true: the game's own bytes are back
    const bool own = swap16(h.at, h.ours, h.was);
    if (!own) InterlockedExchangePointer(&g_cells[&h - g_extra].to, g_cells[&h - g_extra].own);
    h.buried = !own;
    h.on = false;
    return own;
}
}  // namespace
void detach(uint32_t rva) {
    for (Extra& h : g_extra)
        if (h.on && h.rva == rva) util::log(out(h) ? "nhook: game+0x%X is the game's own again" : "nhook: game+0x%X has another mod's jump over ours: straight through from now on", rva);
}

// Unloading: the game's bytes back, whatever else happens (no natives).
void shutdown() {
    for (Extra& h : g_extra)
        if (h.on) out(h);
}
}  // namespace nhook
#else
namespace nhook {
bool attach(uint32_t, void (*)(void*), void (**)(void*)) { return false; }
void detach(uint32_t) {}
void shutdown() {}
}  // namespace nhook
#endif

// Kerosene - the left hand in Nails Anywhere is a mix of up to four clips. The game builds a figure's pose on a stack: a clip player puts its
// clip on it, a blend makes one of the upper two. PLAY_ENTITY_SCRIPTED_ANIM only ever gives a figure one player for the hands, held at one
// place; where that player puts its clip on the stack, several go on and are blended.
// Game build 1.0.2.1 only. Runs on the game's animation threads: no natives, no waiting.
#include "hand_mix.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <safetyhook.hpp>

namespace handMix {
namespace {
constexpr uintptr_t kPut = 0x4FBAE50;  // (player, stack, 0, 0)
constexpr uint8_t kFirst[] = {0x48, 0x83, 0xEC, 0x38, 0x48, 0x89, 0xC8, 0x48, 0x8B, 0x09, 0x48, 0x85, 0xC9, 0x74, 0x22, 0xC5, 0xFA, 0x10, 0x50, 0x38};
struct Clip { void** table; };
struct Player { Clip* clip; uint8_t a[0x30]; float time; uint8_t b[8]; float step; };
static_assert(offsetof(Player, time) == 0x38 && offsetof(Player, step) == 0x44);
struct Stack { void** table; };
float length(Clip* c) { return reinterpret_cast<float (*)(Clip*)>(c->table[4])(c); }
void blend(Stack* s, float upper) { reinterpret_cast<void (*)(Stack*, float)>(s->table[1])(s, upper); }

struct Known { std::atomic<Clip*> clip{nullptr}; std::atomic<float> length{0.f}; };
Known g_known[kClips];
SafetyHookInline g_hook;
std::atomic<bool> g_learn{false}, g_on{false};
std::atomic<int> g_inside{0};
std::atomic<unsigned> g_shown{0}, g_seq{0};
std::atomic<float> g_place[kClips], g_share[kClips];  // guarded by g_seq: odd while they are written

bool near_(float a, float b) { return std::fabs(a - b) < 1e-5f; }  // the game goes from place to time and back
bool mixed(const Player* p, Stack* s, uint64_t c, uint64_t d) {
    Clip* const clip = p->clip;
    if (!clip) return false;
    if (g_learn.load(std::memory_order_relaxed)) {
        const float len = length(clip);
        if (len > 0.f)
            for (int i = 0; i < kClips; ++i)
                if (near_(p->time / len, learnAt(i))) {
                    g_known[i].length = len;
                    g_known[i].clip = clip;
                }
    }
    if (!g_on.load(std::memory_order_acquire) || clip != g_known[0].clip.load(std::memory_order_relaxed) || !near_(p->time / g_known[0].length.load(), kHost)) return false;
    float place[kClips], share[kClips];
    for (int tries = 0; tries < 8; ++tries) {
        const unsigned a = g_seq.load(std::memory_order_acquire);
        for (int i = 0; i < kClips; ++i) { place[i] = g_place[i].load(std::memory_order_relaxed); share[i] = g_share[i].load(std::memory_order_relaxed); }
        std::atomic_thread_fence(std::memory_order_acquire);
        if (!(a & 1) && a == g_seq.load(std::memory_order_relaxed)) break;
    }
    float sum = 0.f;
    for (int i = 0; i < kClips; ++i) {
        if (!(share[i] > 0.0005f)) continue;
        Player mine{};
        mine.clip = g_known[i].clip.load();
        if (!mine.clip) continue;
        mine.time = place[i] * g_known[i].length.load();
        g_hook.call<void>(&mine, s, c, d);
        if (sum > 0.f) blend(s, share[i] / (sum + share[i]));
        sum += share[i];
    }
    if (!(sum > 0.f)) return false;
    g_shown.fetch_add(1, std::memory_order_relaxed);
    return true;
}
void put(const Player* p, Stack* s, uint64_t c, uint64_t d) {
    g_inside.fetch_add(1);
    if (!mixed(p, s, c, d)) g_hook.call<void>(p, s, c, d);
    g_inside.fetch_sub(1);
}
}  // namespace

bool install(uintptr_t gameBase) {
    if (g_hook) return bool(g_hook.enable());  // (one that remove() had to keep)
    const auto at = reinterpret_cast<void*>(gameBase + kPut);
    if (!gameBase || memcmp(at, kFirst, sizeof kFirst) != 0) return false;
    auto h = safetyhook::create_inline(at, reinterpret_cast<void*>(&put), safetyhook::InlineHook::StartDisabled);
    if (!h) return false;
    g_hook = std::move(h);
    return bool(g_hook.enable());
}
void remove() {
    forget();
    if (!g_hook) return;
    (void)g_hook.disable();
    for (int i = 0; i < 200 && g_inside.load() > 0; ++i) Sleep(1);  // a thread may still be on its way through
    Sleep(5);
    if (g_inside.load() == 0) g_hook = {};  // else it stays, switched off: that thread still goes on through it
}
bool knows(int clip) {
    if (clip < 0 || clip >= kClips) return false;
    const bool yes = g_known[clip].clip.load() != nullptr;
    if (!yes) g_learn = true;
    return yes;
}
void forget() {
    g_on = false;
    for (Known& k : g_known) k.clip = nullptr;
}
void set(const Part (&parts)[kClips]) {
    g_seq.fetch_add(1, std::memory_order_acq_rel);
    for (int i = 0; i < kClips; ++i) { g_place[i].store(parts[i].place, std::memory_order_relaxed); g_share[i].store(parts[i].share, std::memory_order_relaxed); }
    g_seq.fetch_add(1, std::memory_order_release);
    for (int i = 0; i < kClips; ++i) if (!knows(i)) return;
    g_learn = false;
    g_on.store(true, std::memory_order_release);
}
void off() { g_on = false; }
unsigned shown() { return g_shown; }
}  // namespace handMix

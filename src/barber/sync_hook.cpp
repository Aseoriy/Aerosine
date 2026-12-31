// Kerosene - the Here menus: you stay where you are, the hook. Compiled with C++23 for SafetyHook (as drivetrain/vehicle_audio.cpp).
#include "sync_hook.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <safetyhook.hpp>

namespace barberSync {
namespace {
constexpr uintptr_t kSync = 0x5557E0;  // FUN_1405557E0(component, u32): applies a pending placement to the entity
constexpr uint8_t kFirst[16] = {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x40, 0x02, 0x00, 0x00, 0xC5, 0x78, 0x29};  // in 1.0.2.1
SafetyHookInline g_hook;
std::atomic<uint64_t> g_entity{0};
std::atomic<bool> g_armed{false};
std::atomic<bool> g_replaced{false};

uint64_t detour(uint64_t c, uint64_t a2, uint64_t a3, uint64_t a4) {
    const uint64_t e = g_entity.load();
    if (g_armed.load() && c && e && (*reinterpret_cast<const uint64_t*>(c + 8) & ~0xFull) == e) {
        float cx, cy, ex, ey;
        uint32_t cs, es;
        std::memcpy(&cx, reinterpret_cast<const void*>(c + 0x70), 4);
        std::memcpy(&cy, reinterpret_cast<const void*>(c + 0x74), 4);
        std::memcpy(&cs, reinterpret_cast<const void*>(c + 0x7C), 4);
        std::memcpy(&ex, reinterpret_cast<const void*>(e + 0x70), 4);
        std::memcpy(&ey, reinterpret_cast<const void*>(e + 0x74), 4);
        std::memcpy(&es, reinterpret_cast<const void*>(e + 0x7C), 4);
        const float dx = cx - ex, dy = cy - ey;
        if (cs != es || dx * dx + dy * dy > 25.0f) {  // a target in another sector or more than 5 m away: the exit warp
            // skip the placement entirely, so Jason stays like Lucia (whose exit has none); replacing it set him down in the
            // air and missed the game's second try
            g_replaced = true;
            return 0;
        }
    }
    return g_hook.call<uint64_t>(c, a2, a3, a4);
}
}  // namespace

bool install(uintptr_t gameBase) {
    if (g_hook) return true;
    uint8_t now[16] = {};  // another build, or another mod's jump: left alone
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(gameBase + kSync), now, sizeof now, nullptr) || std::memcmp(now, kFirst, sizeof now) != 0) return false;
    auto h = safetyhook::create_inline(reinterpret_cast<void*>(gameBase + kSync), reinterpret_cast<void*>(&detour), safetyhook::InlineHook::StartDisabled);
    if (!h) return false;
    g_hook = std::move(h);  // in its place before it goes on: the game may call it at once
    if (g_hook.enable()) return true;
    g_hook = {};
    return false;
}
void arm(uint64_t playerEntity) { g_entity = playerEntity; g_replaced = false; g_armed = playerEntity != 0; }
void disarm() { g_armed = false; }
void remove() { disarm(); g_hook = {}; }
bool takeReplaced() { return g_replaced.exchange(false); }
}  // namespace barberSync

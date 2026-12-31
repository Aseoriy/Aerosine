// Kerosene - Mod Shop Anywhere: the parts of all mod shops in one.
#include "here_modshop.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <cstddef>

namespace nativeWardrobe {
namespace {
// The trades of all mod shops, each with its own exclusive builds: street, lowrider, donk, muscle, hot rod, track, high-end, off-road,
// Willie's paint jobs, wraps, the plain workshop, chopper, street bikes, off-road bikes.
constexpr uint32_t kVccTrades[] = {10, 4, 0, 5, 3, 7, 2, 6, 41, 40, 9, 12, 14, 13};
// All shops in one: the menu asks the game for the parts of each slot with a list of trades (its shop's own and the common ones).
// While that menu runs, the question names the trades of all shops. Only our copy of the list differs, no game data changes.
constexpr uint32_t kPartsForSlotRva = 0x4A84430;  // (vehicle, slot, trades, out)
void (*g_partsForSlot)(void*) = nullptr;
bool g_allShops = false;
void partsForSlotAll(void* ctx);
void partsForSlotStub(void* ctx) {
    auto* c = static_cast<nhook::Call*>(ctx);
    if (g_allShops && c && c->count >= 0 && c->args && modshopExtras::partsFor(ctx, partsForSlotAll)) return;
    partsForSlotAll(ctx);
}
void partsForSlotAll(void* ctx) {
    struct Trades { uint64_t type; uint32_t count, room, stride, pad; uint64_t more[2]; uint32_t kind[64]; };  // as a script array
    static_assert(offsetof(Trades, kind) == 0x28);
    auto* c = static_cast<nhook::Call*>(ctx);
    const uint64_t was = g_allShops && c && c->count >= 0 && c->args ? c->args[3] : 0;
    const uint32_t n = was ? read<uint32_t>(was + 8) : 0;
    if (!n || n > 32 || read<uint32_t>(was + 0x10) != 4) return g_partsForSlot(ctx);
    Trades all{};
    all.type = read<uint64_t>(was);
    all.stride = 4;
    auto add = [&](uint32_t kind) {
        for (uint32_t i = 0; i < all.count; ++i) if (all.kind[i] == kind) return;
        if (all.count < 64) all.kind[all.count++] = kind;
    };
    for (uint32_t i = 0; i < n; ++i) add(read<uint32_t>(was + 0x28 + 4ull * i));
    for (const uint32_t trade : kVccTrades) add(trade);
    all.room = all.count;
    c->args[3] = reinterpret_cast<uint64_t>(&all);
    g_partsForSlot(ctx);
    c->args[3] = was;
}
}  // namespace
bool allShops(bool on) {
    if (on) g_allShops = nhook::attach(kPartsForSlotRva, partsForSlotStub, &g_partsForSlot);
    else if (g_allShops) { g_allShops = false; nhook::detach(kPartsForSlotRva); }
    return g_allShops;
}
}  // namespace nativeWardrobe
#endif

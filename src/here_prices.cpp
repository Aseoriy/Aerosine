// Kerosene - what the Here menus sell is free: the cash prices of the item database at 0 while a menu runs, the game's own back after it.
// The purchase takes an item's price from there, not from the answer the shop's script shows. An item without a price can't be bought at
// all, so the entry stays and only its amount is 0.
//   game+0x1907320(item, index) finds a price: a binary search in the table at *(game+0xABB9AA8) (+0x30 entries, +0x38 u16 count; a second one
//   at +0x48 / +0x50). An entry (0x28 bytes): {u32 item, ..., +0x18 its prices, +0x20 u16 how many}. A price (0x30 bytes): {u32 currency, ...,
//   +0x10 its amounts, +0x18 u16 how many}. An amount: {u32 7C407083, u32 the number}.
// Game build 1.0.2.1 only.
#include "kerosene.h"

#ifdef _MSC_VER
#include <windows.h>

namespace herePrices {
namespace {
constexpr uint32_t kDatabaseRva = 0xABB9AA8u;
constexpr uint32_t kCash = 0xC96FEC6Bu, kCash2 = 0x039094F0u;  // the second one: some of the mod shops' prices ("reset finish" among them)
constexpr uint32_t kAmountTag = 0x7C407083u;
struct Saved { uint32_t* at; uint32_t was; };
constexpr int kSavedMax = 40000;
Saved g_saved[kSavedMax];
int g_savedCount = 0;
bool g_bothCash = false;
bool readable(uint64_t p, size_t n) {
    if (p < 0x10000) return false;
    MEMORY_BASIC_INFORMATION m{};
    if (!VirtualQuery(reinterpret_cast<const void*>(p), &m, sizeof(m)) || m.State != MEM_COMMIT) return false;
    if (m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
    return p + n <= reinterpret_cast<uint64_t>(m.BaseAddress) + m.RegionSize;
}
// The same question for the ~100,000 places of the item database: Windows is asked once for each stretch of memory, not each time
// (that alone held the game for 2 to 3 s at every opening). The answer holds for one walk only.
uint64_t g_okFrom = 0, g_okTo = 0;
bool readableNear(uint64_t at, size_t size) {
    if (at >= g_okFrom && at + size <= g_okTo) return true;
    if (!readable(at, size)) return false;
    MEMORY_BASIC_INFORMATION m{};
    if (!VirtualQuery(reinterpret_cast<const void*>(at), &m, sizeof(m))) return false;
    g_okFrom = reinterpret_cast<uint64_t>(m.BaseAddress);
    g_okTo = g_okFrom + m.RegionSize;
    return true;
}
int cashAmounts(const uint8_t* rec, uint32_t** out, int max) {
    if (!readableNear(uint64_t(rec), 0x1A)) return 0;
    const uint32_t currency = *reinterpret_cast<const uint32_t*>(rec);
    if (currency != kCash && !(g_bothCash && currency == kCash2)) return 0;
    const uint64_t arr = *reinterpret_cast<const uint64_t*>(rec + 0x10);
    const int count = *reinterpret_cast<const uint16_t*>(rec + 0x18);
    if (count <= 0 || count > max || !readableNear(arr, size_t(count) * 8)) return 0;
    int n = 0;
    for (int i = 0; i < count; ++i)
        if (*reinterpret_cast<const uint32_t*>(arr + i * 8) == kAmountTag) out[n++] = reinterpret_cast<uint32_t*>(arr + i * 8 + 4);
    return n;
}
// every record of one table: cash amounts to 0 (saved first); returns how many
int zeroTable(uint64_t entries, uint32_t count) {
    int n = 0;
    __try {
        for (uint32_t i = 0; i < count; ++i) {
            const uint8_t* e = reinterpret_cast<const uint8_t*>(entries + uint64_t(i) * 0x28);
            const uint64_t recs = *reinterpret_cast<const uint64_t*>(e + 0x18);
            const uint32_t rc = *reinterpret_cast<const uint16_t*>(e + 0x20);
            for (uint32_t r = 0; r < rc && g_savedCount < kSavedMax; ++r) {
                uint32_t* found[8];
                const int k = cashAmounts(reinterpret_cast<const uint8_t*>(recs + uint64_t(r) * 0x30), found, 8);
                for (int j = 0; j < k && g_savedCount < kSavedMax; ++j) {
                    if (*found[j] == 0) continue;
                    g_saved[g_savedCount++] = {found[j], *found[j]};
                    *found[j] = 0;
                    ++n;
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return n;
}
int dbFreeOn() {
    if (g_savedCount) return 0;
    uint64_t db = 0;
    __try {
        db = *reinterpret_cast<const uint64_t*>(static_cast<const uint8_t*>(getGameBase()) + kDatabaseRva);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    if (!readable(db, 0x58)) return -1;
    g_okFrom = g_okTo = 0;
    int n = 0;
    n += zeroTable(*reinterpret_cast<const uint64_t*>(db + 0x30), *reinterpret_cast<const uint16_t*>(db + 0x38));
    n += zeroTable(*reinterpret_cast<const uint64_t*>(db + 0x48), *reinterpret_cast<const uint16_t*>(db + 0x50));
    return n;
}
bool putBack(const Saved& s) {
    __try {
        if (*s.at == 0) *s.at = s.was;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace
void free(bool bothCash) {
    g_bothCash = bothCash;
    util::log("Here: free: %d cash prices at 0 while the menu runs", dbFreeOn());
}
void restore() {
    if (!g_savedCount) return;
    const int n = g_savedCount;
    int lost = 0;
    for (int i = 0; i < n; ++i) lost += putBack(g_saved[i]) ? 0 : 1;  // (one that can't be written doesn't keep the rest at 0)
    g_savedCount = 0;
    util::log("Here: free: %d prices back%s", n - lost, lost ? util::fmt(", %d gone with their table", lost).c_str() : "");
}
bool on() { return g_savedCount > 0; }
}  // namespace herePrices
#else
namespace herePrices {
void free(bool) {}
void restore() {}
bool on() { return false; }
}  // namespace herePrices
#endif

// Kerosene - which base part a gun wears: the standard one or a unique variant's. No game here: tests/gun_base_test.cpp.
//
// 0.15.0 (#413): a gun's own slot can hold both. Every attachment sits on the standard one (a variant's has no slots), so
// with the variant on and the standard one off (Lucia's Girardi ES9 as the Quarter Mile ES9, in game), parts went on
// and were never seen, and Saved Weapons and Loadouts wrote the standard one down for it.
#pragma once
#include <cstdint>
#include <vector>

namespace gunbase {
struct Base { uint32_t item; bool fitted; bool variant; };  // what the gun's own slot holds; variant: a unique one of this gun
// The unique variant the gun wears instead of its standard base part, 0 when it wears the standard one. Other parts in
// that slot (a fresh KZ-59 has three there) and a variant marked fitted beside a fitted standard one don't count.
inline uint32_t wornVariant(uint32_t standard, const std::vector<Base>& held) {
    uint32_t v = 0;
    bool has = false;
    for (const Base& b : held) {
        if (b.item == standard && b.fitted) return 0;
        has = has || b.item == standard;
        if (b.variant && b.fitted && !v) v = b.item;
    }
    return has ? v : 0;  // without a standard one there's nothing to put back
}
// A gun that was just given can come without any base part, and then it can't be seen (Hawk & Little Morgan, in game 24 Dec 2026).
// Only an empty slot counts: whatever is in it, fitted or not, is how the player has their gun.
inline bool missing(uint32_t standard, const std::vector<Base>& held) { return standard && held.empty(); }
}  // namespace gunbase

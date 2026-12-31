// Another mod's hook over a game function (0.15.5, #579): the money items found without calling the hooked lookup
// (src/item_lookup.h), and which jump over a function counts as a hook (src/foreign_hook.h).
#include "../src/foreign_hook.h"
#include "../src/item_lookup.h"

#include <cstdio>

int main() {
    int failed = 0;
    auto check = [&](bool ok, const char* what) {
        printf("%s %s\n", ok ? "ok  " : "FAIL", what);
        failed += !ok;
    };

    // The lookup's code in 1.0.2.1 (from RVA 0x02EB6CA0), and the same with a hook over its first five bytes.
    const uint32_t at = 0x02EB6CA0;
    uint8_t code[0x79] = {0x56, 0x57, 0x66, 0x85, 0xD2, 0x74, 0x6D, 0x0F, 0xB7, 0xD2, 0xC1, 0xE2};
    for (const item_lookup::Code& c : item_lookup::kReads) std::memcpy(code + (c.rva - at), c.b, sizeof c.b);
    auto known = [&] {
        for (const item_lookup::Code& c : item_lookup::kReads)
            if (std::memcmp(code + (c.rva - at), c.b, sizeof c.b) != 0) return false;
        return true;
    };
    check(known(), "the game's own lookup");
    const uint8_t hook[5] = {0xE9, 0x10, 0x20, 0x30, 0x40};
    std::memcpy(code, hook, 5);
    check(known(), "hooked by another mod (WardrobeStudio): Cash & Bank still works");
    std::memset(code, 0x90, 14);
    check(known(), "a hook of 14 bytes too");
    code[0x4D + 7] = 0x40;
    check(!known(), "other code there: locked");
    for (const item_lookup::Code& c : item_lookup::kReads) check(c.rva >= at + 14, "what's compared is past a hook's bytes");

    struct Def { uint64_t none; uint32_t type; } cash{0, 0x7C407083}, hat{0, 0x11111111};
    struct Item { uint8_t a[0x38]; const Def* def; uint32_t variant; } one{}, two{}, three{}, bare{};
    static_assert(offsetof(Item, def) == item_lookup::kDef && offsetof(Item, variant) == item_lookup::kVariant && offsetof(Def, type) == item_lookup::kDefHash, "an item");
    one.def = &hat, one.variant = 5;
    two.def = &cash, two.variant = 5;
    three.def = &cash, three.variant = 7;
    const Item* list[] = {&bare, &one, &two, &three};
    const uint64_t l = reinterpret_cast<uint64_t>(list);
    auto is = [&](uint64_t got, const Item* want) { return got == reinterpret_cast<uint64_t>(want); };
    check(is(item_lookup::find(l, 4, cash.type, 5), &two) && is(item_lookup::find(l, 4, cash.type, 7), &three), "the cash of that variant");
    check(is(item_lookup::find(l, 4, cash.type, item_lookup::kAnyVariant), &two), "any variant: the first cash");
    check(!item_lookup::find(l, 4, cash.type, 9) && !item_lookup::find(l, 2, cash.type, 5) && !item_lookup::find(l, 0, cash.type, 5), "none there: none");

    // Body Shape's setter, with Heavy Weight's hook on it.
    const uint8_t set[16] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x58};
    uint8_t now[16];
    std::memcpy(now, set, 16);
    const uint64_t where = 0x140000000ull;
    check(!foreign_hook::target(now, set, 16, where), "the game's own bytes: no hook");
    std::memcpy(now, hook, 5);
    check(foreign_hook::target(now, set, 16, where) == where + 5 + 0x40302010, "a jump over the first five: a hook, and where it leads");
    const uint8_t back[5] = {0xE9, 0xF0, 0xFF, 0xFF, 0xFF};
    std::memcpy(now, back, 5);
    check(foreign_hook::target(now, set, 16, where) == where - 11, "one that leads back works too");
    now[1] = 0x01;
    now[2] = now[3] = now[4] = 0;
    check(!foreign_hook::target(now, set, 16, where), "into itself: no");
    std::memcpy(now, hook, 5);
    now[12] ^= 1;
    check(!foreign_hook::target(now, set, 16, where), "another function behind the jump: no");
    now[12] ^= 1;
    check(!foreign_hook::target(now, set, 11, where), "too few of the game's bytes left: no");
    now[0] = 0x90;
    check(!foreign_hook::target(now, set, 16, where), "changed some other way: no");
    // The text lookup, with ViceHook's own hook on it: Kerosene's texts go on top.
    const uint8_t text[16] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x78};
    std::memcpy(now, text, 16);
    check(foreign_hook::at(now, text, 16) == foreign_hook::At::Game, "the text lookup as the game has it");
    std::memcpy(now, hook, 5);
    check(foreign_hook::at(now, text, 16) == foreign_hook::At::Jump, "the text lookup with another mod's jump: still known");
    check(foreign_hook::at(now, set, 16) == foreign_hook::At::Other, "a jump over another function isn't it");
    now[0] = 0x90;
    check(foreign_hook::at(now, text, 16) == foreign_hook::At::Other, "changed some other way: left alone");
    printf("%s\n", failed ? "foreign hook: FAILED" : "foreign hook: all passed");
    return failed ? 1 : 0;
}

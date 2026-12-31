// Kerosene - an item in the game's item list, found as the game's own lookup at RVA 0x02EB6CA0 finds it (1.0.2.1), without
// calling it (0.15.5, #579). Another mod can have hooked that one (WardrobeStudio does): its first bytes are a jump then, and the
// answer is what that mod makes of it. For money only what's really in the list counts. No game calls in here, so
// tests/foreign_hook_test.cpp runs it as it is.
#pragma once
#include <cstdint>

namespace item_lookup {
constexpr uint32_t kAnyVariant = 0xA1212100u;
constexpr uint64_t kDef = 0x38, kDefHash = 0x08, kVariant = 0x40;  // item: -> definition, whose +8 is the type; its variant

// Where the lookup reads those three, past the bytes a hook changes: this shows that the items are laid out as below.
struct Code { uint32_t rva; uint8_t b[12]; };
constexpr Code kReads[] = {
    {0x02EB6CED, {0x4A, 0x8B, 0x04, 0x19, 0x48, 0x8B, 0x70, 0x38, 0x48, 0x8D, 0x7E, 0x08}},  // mov rax,[rcx+r11]; mov rsi,[rax+38]; lea rdi,[rsi+8]
    {0x02EB6D00, {0x44, 0x39, 0x07, 0x75, 0x06, 0x44, 0x39, 0x48, 0x40, 0x74, 0x0B, 0x49}},  // cmp [rdi],r8d; jne; cmp [rax+40],r9d
};

// The first item of that type and variant, 0: none. Plain reads: the caller catches a fault.
inline uint64_t find(uint64_t items, uint16_t count, uint32_t type, uint32_t variant) {
    for (uint32_t k = 0; k < count; ++k) {
        const uint64_t item = *reinterpret_cast<const uint64_t*>(items + k * 8ull);
        const uint64_t def = *reinterpret_cast<const uint64_t*>(item + kDef);
        if (!def || *reinterpret_cast<const uint32_t*>(def + kDefHash) != type) continue;
        if (variant == kAnyVariant || *reinterpret_cast<const uint32_t*>(item + kVariant) == variant) return item;
    }
    return 0;
}
}  // namespace item_lookup

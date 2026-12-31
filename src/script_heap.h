// Kerosene - where the game's script objects live: the short-term heap or not. No game here: tests/script_heap_test.cpp.
//
// Mod Shop Anywhere waits until the collector has moved its controller out of the short-term heap, since only then its address
// stays. 0.15.5 asked that with one launcher's own address, so on others (Tequila) the wait never ended and the shop "doesn't work
// here" (#638). The game asks it itself in some 3000 places (game+0x7CD4B0 is one): the short-term heap starts at the address in
// game+0xABCE178 and is 2 MiB long, wherever the launcher put it. ViceHook's old_space (+0xABCE1E8) can't tell them apart: the game
// sets it to the same start (game+0x5B53BB9).
#pragma once
#include <cstdint>

namespace scriptheap {
constexpr uint64_t kYoungAt = 0xABCE178;   // in the game's image: where the short-term heap starts
constexpr uint64_t kYoungSize = 0x200000;  // lea rcx,[young+1FFFFF]

// The object stays where it is: there is one, the heap is known, and it isn't in the short-term heap.
constexpr bool settled(uint64_t object, uint64_t young) { return object && young && object - young >= kYoungSize; }
// Worth a look as an object's address (the read itself can't fault): no small number, and on 8 bytes as every object is.
constexpr bool plausible(uint64_t p) { return p >= 0x10000 && p < 0x7FFFFFFF0000 && (p & 7) == 0; }
}  // namespace scriptheap

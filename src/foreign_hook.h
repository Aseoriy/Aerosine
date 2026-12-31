// Kerosene - another mod's hook over a game function that Kerosene calls (0.15.5, #579). A hook made with MinHook, which
// ViceHook's mods get from it, is a jump over the function's first five bytes; the rest stays the game's. No game calls in here,
// so tests/foreign_hook_test.cpp runs it as it is.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace foreign_hook {
constexpr size_t kJump = 5;
// Where such a jump leads: `now` is what's at `at`, `want` the game's own bytes, n of them. 0: it isn't one, or too few of
// the game's bytes are left to know the function by. Whether there's code at that place is the caller's to check.
inline uint64_t target(const uint8_t* now, const uint8_t* want, size_t n, uint64_t at) {
    if (n < kJump + 7 || now[0] != 0xE9 || want[0] == 0xE9 || std::memcmp(now + kJump, want + kJump, n - kJump) != 0) return 0;
    int32_t rel = 0;
    std::memcpy(&rel, now + 1, 4);
    const uint64_t to = at + kJump + int64_t(rel);
    return to >= at && to < at + n ? 0 : to;  // not back into itself
}
// What's there now: the game's own code, such a jump over it, or something else.
enum class At { Other, Game, Jump };
inline At at(const uint8_t* now, const uint8_t* want, size_t n) {
    return std::memcmp(now, want, n) == 0 ? At::Game : target(now, want, n, 0x100000000ull) ? At::Jump : At::Other;
}
}  // namespace foreign_hook

// Which base part a gun wears (0.15.0, #413, src/gun_base.h): the standard one, or a unique variant that hides its parts.
#include "../src/gun_base.h"

#include <cstdio>

int main() {
    using gunbase::Base;
    using gunbase::wornVariant;
    constexpr uint32_t kStd = 0xC4EEF685u, kQuarterMile = 0xF823D5F4u, kSandStorm = 0x026F10C5u;
    int failed = 0;
    auto check = [&](bool ok, const char* what) {
        printf("%s %s\n", ok ? "ok  " : "FAIL", what);
        failed += !ok;
    };
    check(wornVariant(kStd, {{kStd, false, false}, {kQuarterMile, true, true}}) == kQuarterMile,
          "Lucia's ES9 as in the log: the Quarter Mile is on, the standard one isn't");
    check(wornVariant(kStd, {{kQuarterMile, true, true}, {kStd, false, false}}) == kQuarterMile, "the same in the other order");
    check(wornVariant(kStd, {{kStd, true, false}}) == 0, "an ordinary gun");
    check(wornVariant(kStd, {{kStd, false, false}}) == 0, "an ordinary gun with nothing marked fitted");
    check(wornVariant(kStd, {{kQuarterMile, true, true}, {kStd, true, false}}) == 0, "both marked fitted: the standard one is the one shown");
    check(wornVariant(kStd, {{kStd, true, false}, {kQuarterMile, false, true}, {kSandStorm, false, true}}) == 0, "variants owned but off");
    check(wornVariant(kStd, {{kStd, false, false}, {0x11111111u, true, false}, {0x22222222u, true, false}}) == 0,
          "other parts in the gun's own slot (a fresh KZ-59) are left alone");
    check(wornVariant(kStd, {{kQuarterMile, true, true}}) == 0, "no standard one on the gun: nothing to put back");
    check(wornVariant(kStd, {}) == 0, "nothing read");
    using gunbase::missing;
    check(missing(kStd, {}), "a fresh gun without a base part: it gets one");
    check(!missing(0, {}), "none known for this gun: left alone");
    check(!missing(kStd, {{kStd, false, false}, {kQuarterMile, true, true}}), "the player's unique variant stays on");
    check(!missing(kStd, {{kQuarterMile, true, true}}) && !missing(kStd, {{kStd, false, false}}) && !missing(kStd, {{kStd, true, false}}), "anything in the slot is left alone");
    printf("%s\n", failed ? "gun base: FAILED" : "gun base: all passed");
    return failed ? 1 : 0;
}

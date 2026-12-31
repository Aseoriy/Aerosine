// Which script objects have left the short-term heap (src/script_heap.h, #638), with the addresses of real logs.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\script_heap_test.cpp /Fe:build\script_heap_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/script_heap_test.cpp -o build/script_heap_test
#include "../src/script_heap.h"

#include <cstdio>

int main() {
    int failed = 0;
    auto check = [&](bool ok, const char* what) {
        printf("%s %s\n", ok ? "ok  " : "FAIL", what);
        failed += !ok;
    };
    using scriptheap::kYoungSize;
    using scriptheap::settled;
    // "vcc: made" is a new object, "the story's" scope one that has been there since the load. The logs don't have the heap's
    // start: every start on 64 KiB (the game's own page) that has the new object in the short-term heap and the scope not.
    struct Log { const char* what; uint64_t made, scope; };
    constexpr Log logs[] = {{"Tequila, ViceHook", 0x264981458, 0x264BDE620},
                            {"Tequila, VISE", 0x263BA1448, 0x263E0E620},
                            {"Tequila native (#638)", 0x17EDC1498, 0x17F02E620}};
    for (const Log& l : logs) {
        int starts = 0, wrong = 0;
        for (uint64_t young = (l.made - kYoungSize + 0x10000) & ~0xFFFFull; young <= l.made; young += 0x10000) {
            if (l.scope - young < kYoungSize) continue;
            ++starts;
            wrong += settled(l.made, young) || !settled(l.scope, young);
        }
        printf("     %s: %d possible starts\n", l.what, starts);
        check(starts > 0 && !wrong, "a new controller waits, a long-lived object is settled");
        check(!(l.scope > 0x283A00000ull), "the old check never let this launcher through");
    }
    // Vodka Continued, where it was made: the old limit is the end of a short-term heap at 283800000
    constexpr uint64_t vodka = 0x283800000;
    check(vodka + kYoungSize == 0x283A00000, "the old limit was one launcher's end of the short-term heap");
    check(!settled(vodka, vodka) && !settled(vodka + kYoungSize - 8, vodka), "the first and the last place are short-term");
    check(settled(vodka + kYoungSize, vodka), "the first place behind it isn't");
    check(settled(vodka - 8, vodka), "a long-term heap below the short-term one works too");
    check(!settled(0, vodka) && !settled(vodka + kYoungSize, 0), "no object, or no heap yet: not settled");
    // The figures' search (here_modshop_values.cpp) looked from 200000000 to 300000000 only
    check(scriptheap::plausible(0x17F02E620), "objects below 200000000 are looked at (#638)");
    check(!scriptheap::plausible(0) && !scriptheap::plausible(0xFFFF) && !scriptheap::plausible(0x17F02E624) && !scriptheap::plausible(~7ull),
          "numbers that are no address aren't");
    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed ? 1 : 0;
}

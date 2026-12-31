// The health and stamina under the maximum when a training level moves it (src/training_rewards.h, 0.15.6, #617).
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\training_rewards_test.cpp /Fe:build\training_rewards_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/training_rewards_test.cpp -o build/training_rewards_test
#include "../src/training_rewards.h"

#include <cstdio>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

struct Ranks { int max, base; };
static void move(Ranks& r, int by) {
    const int max = r.max + by;
    r.base = training::movedBase(r.max, r.base, max);
    r.max = max;
}

int main() {
    using training::movedBase;
    {   // the report: a locked level the game takes, and the lock gives back, again and again
        Ranks r{95, 95};
        for (int i = 0; i < 6; ++i) {
            move(r, -10);
            CHECK(r.max == 85 && r.base == 85, "a level lost: both 10 lower");
            move(r, 10);
            CHECK(r.max == 95 && r.base == 95, "and given back: both as they were");
        }
    }
    {
        Ranks r{95, 65};
        move(r, -10);
        CHECK(r.max == 85 && r.base == 55, "30 missing before, 30 missing after a level lost");
        move(r, 10);
        CHECK(r.max == 95 && r.base == 65, "down and up again: back at the start");
        move(r, 30);
        CHECK(r.max == 125 && r.base == 95, "three levels at once keep the 30 too");
        move(r, -30);
        CHECK(r.max == 95 && r.base == 65, "and back");
    }
    CHECK(movedBase(85, 95, 95) == 95, "more than the maximum counts as full: up");
    CHECK(movedBase(85, 95, 75) == 75, "more than the maximum counts as full: down");
    CHECK(movedBase(95, 95, 95) == 95 && movedBase(95, 65, 95) == 65, "the maximum didn't move: neither does the rank");
    CHECK(movedBase(95, 5, 85) == 0, "never below 0");
    CHECK(movedBase(95, 0, 105) == 10, "0 is a rank like any other");
    CHECK(movedBase(5, 5, 0) == 0, "a maximum of 0");
    CHECK(movedBase(-1, 50, 95) == -1 && movedBase(0, 0, 95) == -1, "the old maximum isn't known");
    CHECK(movedBase(95, -1, 105) == -1, "the old rank isn't known");
    CHECK(movedBase(95, 95, -1) == -1, "the new maximum isn't known");
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}

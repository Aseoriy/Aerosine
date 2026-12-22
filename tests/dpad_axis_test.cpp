// D-pad axis lock (src/dpad_axis.h, 0.14.5): a d-pad rolled to the side while it holds Down doesn't page the list.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\dpad_axis_test.cpp /Fe:build\dpad_axis_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/dpad_axis_test.cpp -o build/dpad_axis_test
#include "../src/dpad_axis.h"

#include <cstdio>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

using dpad::Down;
using dpad::Left;
using dpad::Right;
using dpad::Up;

static void step(dpad::AxisLock& a, bool up, bool down, bool left, bool right) {
    const bool held[4] = {up, down, left, right};
    a.frame(held);
}

int main() {
    {
        dpad::AxisLock a;
        step(a, false, true, false, false);
        CHECK(a.allowed(Down), "Down alone moves the menu");
        step(a, false, true, false, true);
        CHECK(a.allowed(Down) && !a.allowed(Right), "Down held, the thumb rolls onto Right: still Down, no page jump");
        step(a, false, true, false, true);
        CHECK(a.allowed(Down) && !a.allowed(Right), "...for as long as both are held");
        step(a, false, false, false, true);
        CHECK(!a.allowed(Right), "Down let go with Right still held from the roll: not a press of Right");
        step(a, false, false, false, false);
        step(a, false, false, false, true);
        CHECK(a.allowed(Right), "Right pressed again on its own pages, as before");
        step(a, false, false, false, true);
        CHECK(a.allowed(Right), "held, it keeps paging to the bottom");
        step(a, false, true, false, true);
        CHECK(a.allowed(Right) && !a.allowed(Down), "paging with Right, a roll onto Down doesn't step a row");
    }
    {
        dpad::AxisLock a;
        step(a, false, true, true, false);
        CHECK(a.allowed(Down) && !a.allowed(Left), "Down and Left from rest in the same frame: up / down wins");
    }
    {
        dpad::AxisLock a;
        step(a, false, true, false, false);
        // A quick tap of Right while Down is held, caught only as a press (the d-pad never read held in a frame).
        step(a, false, true, false, false);
        CHECK(!a.allowed(Right), "a press of Right while Down is held doesn't page");
        step(a, false, false, false, false);
        CHECK(a.allowed(Right), "with nothing held, a press of Right pages");
    }
    {
        dpad::AxisLock a;
        step(a, true, false, false, false);
        step(a, true, false, true, false);
        step(a, false, false, true, false);
        step(a, false, false, false, false);
        step(a, false, false, true, false);
        CHECK(a.allowed(Left), "Up then a roll onto Left: Left works again once let go and pressed");
        step(a, false, false, true, false);
        step(a, false, false, false, false);
        step(a, false, true, false, false);
        CHECK(a.allowed(Down), "after Left, Down works at once");
    }
    {
        dpad::AxisLock a;
        step(a, false, true, false, true);
        a.clear();
        step(a, false, false, false, true);
        CHECK(a.allowed(Right), "clear() forgets the roll");
        CHECK(a.allowed(-1) && a.allowed(4), "directions outside 0..3 are never blocked");
    }
    std::printf("dpad_axis_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}

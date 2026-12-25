// Turning a camera with the cursor's own steps (src/mouse_turn.h).
//   cl /std:c++17 /EHsc /W4 /WX tests\mouse_turn_test.cpp
#include "../src/mouse_turn.h"
#include <cstdio>

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) {
    ok ? ++g_pass : ++g_fail;
    if (!ok) printf("FAILED: %s\n", what);
}
using mouseturn::Step;
using mouseturn::Turn;
static bool is(const Step& s, bool back, float dx, float dy) { return s.putBack == back && s.dx == dx && s.dy == dy; }

int main() {
    {
        Turn t;
        check(is(t.frame(false, 5, 5, 0.f), false, 0, 0), "off: the cursor is left alone");
        check(is(t.frame(true, -900, 40, 0.f), true, 0, 0), "switched on with the cursor anywhere: no jump");
        t.rests(1280, 720);
        check(is(t.frame(true, 1280, 720, 0.f), false, 0, 0), "a still mouse");
        check(is(t.frame(true, 1290, 700, 0.f), true, 10, -20), "a movement (Vodka, NativeAim = 0: the game's camera stays)");
        t.rests(1279, 720);  // put back a pixel off (a scaled screen)
        check(is(t.frame(true, 1279, 720, 0.f), false, 0, 0), "put back a pixel off: no drift");
        t.frame(false, 0, 0, 0.f);
        check(is(t.frame(true, 300, 300, 0.f), true, 0, 0), "on again after the menu or Alt+Tab: no jump");
    }
    {
        Turn t;
        t.frame(true, 100, 100, 0.f);
        t.rests(100, 100);
        check(is(t.frame(true, 130, 100, 0.05f), true, 0, 0) && t.games(), "the game's camera turns with the mouse: not twice");
        check(is(t.frame(true, 101, 100, 0.0005f), true, 0, 0), "nor on a slow movement after it");
        bool any = false;
        for (int i = 0; i < 9; ++i) any = any || t.frame(true, 120, 100, 0.f).dx != 0.f;
        check(!any, "a few frames without it aren't the end of it");
        check(t.frame(true, 120, 100, 0.f).dx == 20.f, "the layer stopped turning it: the cursor's steps from then on");
    }
    {
        Turn t;
        t.frame(true, 0, 0, 0.f);
        t.rests(0, 0);
        check(is(t.frame(true, 0, 0, 0.3f), false, 0, 0) && !t.games(), "the game's camera turning by itself says nothing about the mouse");
        check(t.frame(true, 5, 0, 0.001f).dx == 5.f, "a slight sway of it neither");
    }
    printf("mouse_turn_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}

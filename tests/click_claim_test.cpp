// Whose a left click in Spooner Mode is (src/click_claim.h).
//   cl /std:c++17 /EHsc /W4 /WX tests\click_claim_test.cpp
#include "../src/click_claim.h"
#include <cstdio>

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) {
    ok ? ++g_pass : ++g_fail;
    if (!ok) printf("FAILED: %s\n", what);
}

int main() {
    {
        clicks::Claim c;
        bool any = false;
        for (int i = 0; i < 20; ++i) any = any || c.layers(true);
        check(!any, "the layer has the mouse: every click is the Spooner's");
    }
    {
        clicks::Claim c;
        check(!c.layers(true), "a click that works");
        check(c.layers(false), "the layer let go: one click is its own, to take the mouse back");
        bool any = false;
        for (int i = 0; i < 20; ++i) any = any || c.layers(false);
        check(!any, "it didn't take it back: the clicks are the Spooner's again, not lost for good");
        check(!c.layers(true) && !c.layers(false) && !c.layers(false), "the mouse held now and then: no more clicks lost");
    }
    {
        clicks::Claim c;
        c.focusLost();
        check(c.layers(false), "after Alt+Tab the first click gives the mouse back (0.12.0)");
        check(!c.layers(true), "and the next is the Spooner's");
        c.focusLost();
        check(c.layers(false) && !c.layers(false), "each Alt+Tab: one click");
        c.focusLost();
        check(!c.layers(true), "back with the mouse already held: no click lost");
        check(c.layers(false), "and the layer still has its one");
    }
    printf("click_claim_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}

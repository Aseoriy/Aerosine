// The last safety net under the shop menus where you stand (src/look_guard.h, 0.15.5, #446): a look without a head or a body, or with most
// of it gone, is broken; for how long it has to be; what goes back on, and what is done with the clothes from before the menu.
// MSVC: cl /nologo /std:c++17 /O2 /EHsc /W4 /WX tests\look_guard_test.cpp /Fe:build\look_guard_test.exe
#include "../src/look_guard.h"

#include <cstdio>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

int main() {
    using namespace lookguard;
    CHECK(judge({true, true, true, 40}, 40) == Is::Whole, "a whole look");
    CHECK(judge({true, false, true, 40}, 40) == Is::Broken, "no head");
    CHECK(judge({true, true, false, 40}, 40) == Is::Broken, "no body");
    CHECK(judge({true, true, true, 19}, 40) == Is::Broken, "fewer than half of it left");
    CHECK(judge({true, true, true, 20}, 40) == Is::Whole, "half of it left can be a choice");
    CHECK(judge({true, true, true, 1}, 0) == Is::Whole, "nothing known from before: only the head and the body count");
    CHECK(judge({true, true, true, 3}, 11) == Is::Whole, "a look of a few pieces only isn't judged by their number");
    CHECK(judge({false, false, false, 0}, 40) == Is::Unknown, "one that can't be read isn't broken");
    Since s;
    CHECK(!s(Is::Broken, 10.0, 0.5), "not at once");
    CHECK(!s(Is::Broken, 10.4, 0.5), "not between two steps of a purchase");
    CHECK(!s(Is::Unknown, 10.6, 0.5), "never on a frame that can't be read");
    CHECK(s(Is::Broken, 10.7, 0.5), "after half a second, a frame that can't be read in between");
    CHECK(!s(Is::Whole, 10.8, 0.5) && !s(Is::Broken, 10.9, 0.5) && !s(Is::Broken, 11.3, 0.5) && s(Is::Broken, 11.4, 0.5), "whole in between: counted anew");
    CHECK(comesBack(false, true, false, false), "what fell off goes back on");
    CHECK(!comesBack(true, true, false, false), "clothes don't: the wardrobe has them");
    CHECK(!comesBack(false, true, true, false), "nothing goes on twice");
    CHECK(!comesBack(false, true, false, true), "a new hairstyle isn't replaced by the old one");
    CHECK(comesBack(false, false, false, true), "a tattoo doesn't take another one's place");
    CHECK(clothes(false, true, true, true) == Clothes::Wait, "someone else now: the clothes wait");
    CHECK(clothes(true, true, true, false) == Clothes::PutOn, "right after the menu they go back on");
    CHECK(clothes(true, false, false, true) == Clothes::PutOn, "later too, while there's nothing on");
    CHECK(clothes(true, false, true, false) == Clothes::Nothing && clothes(true, true, false, false) == Clothes::Nothing, "dressed by the game since: nothing is changed");
    // 0.15.5: what the parlour's menu puts on you, and what has to be on once it's closed. 1-9 clothes, 20-29 tattoos
    const auto P = [](std::vector<uint32_t> v) { std::vector<Piece> o; for (const uint32_t i : v) o.push_back({i, i < 10, i < 10}); return o; };
    using V = std::vector<uint32_t>;
    const std::vector<Piece> before = P({1, 2, 20, 21}), mid = P({9, 20, 21});  // 9: the underwear
    CHECK(extras(before, mid, P({9, 3, 20, 25})) == V{3}, "the menu's pants, and neither the underwear nor a new tattoo");
    CHECK(extras(before, {}, P({9, 3})).empty() && extras({}, mid, P({9, 3})).empty(), "nothing known from then: nothing is said to be the menu's");
    CHECK(!undressed(P({9, 3, 20}), mid, {}, {}) && undressed(P({9, 3, 20}), mid, {}, {3}), "still undressed with the menu's pants on");
    CHECK(!undressed(P({9, 4, 20}), mid, {}, {3}), "dressed by someone else since");
    CHECK(wanted({}, before, mid, P({9, 3, 20, 21}), true, false, {}, {}) == (V{1, 2, 20, 21}), "the clothes come back, the menu's pants don't stay");
    CHECK(wanted({}, before, mid, P({9, 20, 21}), true, false, {20}, {}) == (V{1, 2, 21}), "a removed tattoo stays off, also when it's back on by now");
    CHECK(wanted({}, before, mid, P({9, 25}), true, true, {20}, {}) == (V{1, 2, 21, 25}), "and when they fell apart");
    CHECK(wanted({}, before, mid, P({9, 20, 21, 25}), true, false, {}, {}) == (V{1, 2, 20, 21, 25}), "a new one stays on");
    CHECK(wanted({}, before, mid, P({9, 20, 21}), true, false, {}, {25}) == (V{1, 2, 20, 21, 25}), "one put on that fell off comes back");
    CHECK(wanted({1, 2, 20, 21, 25}, before, mid, P({9, 26}), false, false, {25}, {26}) == (V{1, 2, 20, 21, 26}), "a later try: bought A, then B in its place");
    CHECK(wanted({1, 2, 20}, before, mid, P({9}), false, false, {}, {}) == (V{1, 2, 20}), "a try that failed doesn't shorten the list");
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}

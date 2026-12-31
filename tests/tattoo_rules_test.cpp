// Tattoo Anywhere's decisions (0.15.5): Remove, a press that led to nothing, what comes back after a purchase, and what comes off the copy.
#include "../src/tattoo_rules.h"

#include <cstdio>

int main() {
    using namespace tattoorules;
    int failed = 0;
    auto check = [&](bool ok, const char* what) {
        printf("%s %s\n", ok ? "ok  " : "FAIL", what);
        failed += !ok;
    };
    const uint32_t A = 0xA1, B = 0xB2;
    {
        RemoveKey k;
        bool any = false;
        for (double t = 0; t < 2; t += 0.1) any = any || k.press(true, A, true, true, false, t);
        check(!any, "remove: a button still down as the menu opens does nothing");
        k.press(false, A, true, true, false, 2.0);
        check(k.press(true, A, true, true, false, 2.1), "remove: a press takes it off");
        check(!k.press(true, A, true, true, false, 2.2), "remove: once, however long it's held");
        k.press(false, B, true, true, false, 3.0);
        check(!k.press(true, B, true, true, false, 3.05) && !k.press(true, B, true, true, false, 3.5), "remove: not the tile the cursor reached a moment ago");
        k.press(false, B, false, true, false, 4.0);
        check(!k.press(true, B, false, true, false, 4.1) && !k.press(true, B, true, true, false, 4.2), "remove: not one you don't wear");
        k.press(false, B, true, false, false, 5.0);
        check(!k.press(true, B, true, false, false, 5.1) && !k.press(true, B, true, true, false, 5.2), "remove: not a press in Kerosene's own menu");
        k.press(false, B, true, true, true, 6.0);
        check(!k.press(true, B, true, true, true, 6.1) && k.press(false, B, true, true, false, 6.6), "remove: a press while Kerosene is busy counts after it");
        k.press(true, B, false, true, true, 6.8);
        check(!k.press(false, B, true, true, false, 6.9), "remove: nor one that became yours only after the press");
        k.press(true, B, true, false, true, 6.92);
        check(!k.press(false, B, true, true, false, 6.95), "remove: nor one meant for Kerosene's menu, closed since");
        k.press(true, B, true, true, true, 7.0);
        check(!k.press(false, A, true, true, false, 7.1), "remove: never for another tile than the one it was pressed on");
        k.press(false, A, true, true, true, 8.0);
        k.press(true, A, true, true, true, 8.1);
        check(!k.press(false, A, true, true, false, 11.2), "remove: a press from long ago is over");
    }
    {
        Press p;
        std::set<uint32_t> on;
        const auto worn = [&on](uint32_t i) { return on.count(i) != 0; };
        p.start(A);
        check(!p.failed(A, false, false, false, worn, 0) && !p.failed(A, false, false, false, worn, 5), "press: what was marked as the page came isn't a press");
        check(p.stuck(A, A, false) && !p.stuck(A, B, false) && !p.stuck(A, A, true), "press: its mark goes, or the tile takes no press");
        p.failed(0, false, false, false, worn, 6);
        check(!p.stuck(0, A, false) && !p.failed(A, false, false, false, worn, 6.1) && p.failed(A, false, false, false, worn, 6.4) == A, "press: marked worn, not on you: nothing happens, so Kerosene puts it on");
        check(!p.failed(A, false, false, false, worn, 6.5), "press: once");
        p.start(0);
        p.failed(A, false, true, false, worn, 10);
        check(!p.failed(A, false, true, false, worn, 11), "press: the game puts it on: waited for");
        on.insert(A);
        check(!p.failed(A, false, true, false, worn, 11.2) && !p.failed(A, false, false, false, worn, 15), "press: it's on: done");
        on.clear();
        check(!p.failed(A, false, false, false, worn, 16) && !p.failed(A, false, false, false, worn, 20), "press: gone later without a press: not put on again");
        p.start(0);
        p.failed(A, false, true, false, worn, 20);
        check(!p.failed(0, false, true, false, worn, 20.5) && p.failed(0, false, true, false, worn, 21.6) == A, "press: the cursor went on: still waited for");
        p.start(0);
        p.failed(A, true, false, false, worn, 30);
        check(!p.failed(A, true, false, false, worn, 33) && !p.failed(A, false, true, true, worn, 33.1) && !p.failed(A, false, false, false, worn, 33.4) &&
                  p.failed(A, false, false, false, worn, 33.7) == A, "press: a purchase, its second half and the two steps are waited for");
        p.start(0);
        p.done(A);
        check(!p.failed(A, false, false, false, worn, 40) && !p.failed(A, false, false, false, worn, 44), "press: one you took off doesn't come back by its mark");
        check(!p.failed(A, false, true, false, worn, 45) && p.failed(A, false, true, false, worn, 46.6) == A, "press: pressed again it does");
    }
    {
        Watch w;
        w.see({A}, 0);
        check(w.fresh.empty() && !w.due(false, false, 9), "watch: what you came with isn't new");
        w.see({}, 1);
        check(!w.due(false, false, 1.5) && !w.due(true, false, 9) && !w.due(false, true, 9), "watch: gone: the new one may still come");
        w.see({B}, 1.6);
        check(!w.due(false, false, 1.7) && w.due(true, true, 1.9) && w.gone.count(A) && w.fresh == std::vector<uint32_t>{B}, "watch: the new one is on, then the rest is looked at");
        Watch lost;
        lost.see({A}, 0);
        lost.see({}, 1);
        check(lost.due(false, false, 3.1), "watch: gone and nothing came: it's put back");
        lost.see({A}, 4);
        check(lost.gone.empty(), "watch: back by itself");
        lost.ours(A, false);
        lost.ours(B, true);
        lost.see({B}, 5);
        check(!lost.due(false, false, 9), "watch: what Kerosene did is no purchase");
        Watch two;
        two.see({}, 0);
        two.see({B}, 1);
        two.see({B, A}, 1.1);
        check(two.fresh == std::vector<uint32_t>({B, A}), "watch: two in a row stay in their order");
        two.see({A}, 1.2);
        check(two.fresh == std::vector<uint32_t>{A}, "watch: one that went again isn't new");
    }
    {
        Watch w;
        w.see({A, B}, 0);
        w.see({}, 1);
        w.see({A, B}, 1.05);
        check(w.fresh.empty() && w.gone.empty() && !w.due(false, false, 9), "watch: read by half for a moment: none of yours is new, none makes room for another");
        w.ours(B, false);
        w.see({A}, 2);
        w.see({A, B}, 3);
        check(w.fresh == std::vector<uint32_t>{B}, "watch: one you took off and put on again is new");
        w.see({A}, 3.1);
        w.see({A, B}, 3.2);
        check(w.fresh == std::vector<uint32_t>{B}, "watch: and still is when it went for a moment");
    }
    {
        Watch w;
        w.brought = {A, B};
        w.see({A}, 0);
        w.see({A, B}, 0.1);
        check(w.fresh.empty(), "watch: one you came with, seen a moment later than the rest, isn't new");
        w.see({A}, 1);
        w.see({A, 0xC3}, 1.6);
        w.take();
        w.see({A, B}, 3);
        check(w.fresh == std::vector<uint32_t>{B}, "watch: and is, when it comes back after another one");
        Watch late;
        late.brought = {A};
        late.see({B}, 0);
        late.see({A, B}, 20);
        check(late.fresh == std::vector<uint32_t>{A}, "watch: nor one that only comes long after the menu opened");
        Watch off;
        off.brought = {A};
        off.see({B}, 0);
        off.ours(A, false);
        off.see({A, B}, 1);
        check(off.fresh == std::vector<uint32_t>{A}, "watch: nor does it count as brought once it was taken off");
    }
    {
        Watch w;
        w.see({A}, 0);
        w.see({B}, 1);
        w.take();
        check(w.fresh.empty() && w.gone.empty() && !w.due(false, false, 9), "watch: a job has it: not twice");
        w.closed();
        check(w.fresh == std::vector<uint32_t>{B} && w.gone.count(A), "watch: the menu closed in the middle of that job: put right after it");
        w.take();
        w.done();
        w.closed();
        check(w.fresh.empty() && w.gone.empty(), "watch: closed after it: nothing left to do");
    }
    check(cameOn(true, true, true, true, false) == Came::Keep, "came on: pressed again after you took it off: it stays");
    check(cameOn(true, true, false, true, false) == Came::Off && cameOn(true, false, false, true, false) == Came::Off, "came on: one you took off came back with a kept look: off again");
    check(cameOn(true, true, false, true, true) == Came::Leave && cameOn(true, false, false, false, false) == Came::Leave && cameOn(false, true, true, true, false) == Came::Leave,
          "came on: tried on, or gone again: left alone");
    check(comesBack(false, false, false), "after a purchase: one nothing took the place of comes back, in the inventory or not");
    check(!comesBack(false, true, false), "after a purchase: not one you took off");
    check(!comesBack(false, false, true), "after a purchase: not one that can't be worn with what's on");
    check(!comesBack(true, false, false), "after a purchase: not one that's on");

    check(goesForGood(false, true, false) && goesForGood(false, false, true), "after a purchase: a piercing another one replaced isn't marked worn any more, nor a tattoo that went");
    check(!goesForGood(false, false, false) && !goesForGood(true, true, true), "after a purchase: a piercing that just went, or one that's on, is left alone");

    check(markFor(false, true, true) == -1, "tile: owned, marked worn, not on you: the mark goes");
    check(markFor(true, true, false) == 1 && markFor(true, true, true) == 0 && markFor(false, true, false) == 0, "tile: on you: Applied");
    check(markFor(false, false, true) == 0 && markFor(true, false, false) == 0, "tile: not yours: left alone");

    check(offCopy(A, true, false, B, 0), "copy: one you took off comes off it too");
    check(!offCopy(A, true, false, A, 0) && offCopy(A, true, false, A, A), "copy: not while it's looked at, unless you took it off just now");
    check(!offCopy(A, false, false, B, 0) && !offCopy(A, true, true, B, 0), "copy: nothing else");
    const uint32_t pants = 0x5D8591E7;
    const std::set<uint32_t> came{A, B, pants}, yours{A};
    check(!trying({{A, false, false}, {pants, true, false}}, came, yours), "copy: the menu's pants aren't something tried on");
    check(!trying({{B, false, true}}, came, yours), "copy: nor is one that has to come off");
    check(trying({{B, false, false}}, came, yours), "copy: another tattoo is");

    check(clothesOff(1, false, 1.1) && !clothesOff(1, false, 1.05), "clothes: off you at once between the steps");
    check(!clothesOff(1, true, 2.5) && clothesOff(1, true, 3), "clothes: not in the middle of a replacement, but not for ever");
    Tries t;
    int n = 0;
    bool last = false;
    for (double s = 0; s < 4; s += 0.05) if (t.go(s)) { ++n; last = t.last(); }
    check(n == 6 && last, "tries: six, then a pause");
    check(t.go(9), "tries: and again after it");
    Tries each, seldom;
    n = 0;
    for (double s = 100; s < 110; s += 1) n += each.go(s);
    check(n == 6, "tries: once a second is too often as well");
    Tries once;
    once.go(100);
    check(!once.over(101) && once.over(111) && !each.over(109) && each.over(130), "tries: what is gone for a moment isn't forgotten, only after a quiet while");
    n = 0;
    for (double s = 100; s < 160; s += 3) n += seldom.go(s);
    check(n == 20, "tries: now and then isn't: each tattoo bought may bring them");
    {
        // the page takes no press on an owned one: the button alone tells
        const auto run = [&](uint32_t markAfter, bool running, bool busy, double upTo) {
            ApplyKey k;
            k.press(false, A, true, true, 0, false, false, 0);
            uint32_t got = 0;
            for (double t = 1; t < upTo; t += 0.02) if (const uint32_t g = k.press(t < 1.1, A, true, true, t > 1.01 ? markAfter : 0, running && t > 1.01 && t < 1.3, busy, t)) got = got ? 0xBAD : g;
            return got;
        };
        check(run(0, false, false, 9) == A, "apply: a press the page doesn't take is Kerosene's, once");
        check(run(A, true, false, 9) == 0 && run(A, false, false, 9) == 0, "apply: one the page took is the page's");
        check(run(0, false, false, 1.25) == 0, "apply: the page gets its moment first");
        check(run(0, false, true, 9) == 0, "apply: Kerosene busy for too long: not out of the blue later");
        check(run(B, true, false, 9) == A, "apply: pressed while the page was still at another one: after it");
        ApplyKey k;
        uint32_t got = 0;
        for (double t = 0; t < 2; t += 0.05) got |= k.press(true, A, true, true, 0, false, false, t);
        check(!got, "apply: a button still down as the page opens does nothing");
        k.press(false, A, true, true, A, false, false, 3);
        k.press(true, A, true, true, A, false, false, 3.1);
        for (double t = 3.15; t < 5; t += 0.05) got |= k.press(false, A, true, true, A, false, false, t);
        check(got == A, "apply: a tile still marked from before takes no press either");
        got = 0;
        k.press(false, B, false, true, 0, false, false, 6);
        k.press(true, B, false, true, 0, false, false, 6.5);
        k.press(false, B, true, false, 0, false, false, 7);
        k.press(true, B, true, false, 0, false, false, 7.5);
        for (double t = 7.6; t < 9; t += 0.05) got |= k.press(false, B, true, true, 0, false, false, t);
        check(!got, "apply: nothing for one that's on you, nor for a press in Kerosene's own menu");
        k.press(false, A, true, true, 0, false, false, 10);
        k.press(true, A, true, true, 0, false, false, 10.2);
        for (double t = 10.25; t < 11; t += 0.05) got = got ? got : k.press(false, B, true, true, 0, false, false, t);
        check(got == A, "apply: the cursor moved on right after the press: still the one that was pressed");
    }
    {
        // three tiles pressed one after the other while Kerosene is still at the first: all three, in that order
        ApplyKey k;
        const uint32_t C = 0xC3;
        std::vector<uint32_t> got;
        double busyTill = 0;
        for (double t = 0; t < 14; t += 0.02) {
            const uint32_t under = t < 1.6 ? A : t < 2.2 ? B : C;
            const bool down = (t > 1 && t < 1.1) || (t > 1.8 && t < 1.9) || (t > 2.4 && t < 2.5);
            if (const uint32_t g = k.press(down, under, true, true, 0, false, t < busyTill, t)) got.push_back(g), busyTill = t + 3;
        }
        check(got == std::vector<uint32_t>{A, B, C} && !k.late, "apply: several pressed one after the other all go on, in that order");
        k = {};
        k.press(false, A, true, true, 0, false, true, 0);
        k.press(true, A, true, true, 0, false, true, 1);
        for (double t = 1.1; t < 20; t += 0.1) k.press(false, A, true, true, 0, false, true, t);
        check(k.late == 1 && k.wants.empty(), "apply: one given up is said");
    }
    {
        GaveBack g;
        check(!g.tried(A, 0), "put back: the first time");
        g.gave(A, 0);
        check(g.tried(A, 2.1) && !g.tried(B, 2.1) && !g.tried(A, 30), "put back: not again right away, but after it held");
        g.gave(A, 30), g.gave(A, 60);
        check(g.tried(A, 900), "put back: three times at most");
        Missing m;
        const std::set<uint32_t> a{A}, none;
        check(!m.sure(a, false) && !m.sure(a, false) && !m.sure(none, false) && !m.sure(a, false) && !m.sure(a, false) && !m.sure(a, true) && !m.sure(a, false) &&
              !m.sure(a, false) && !m.sure(a, false) && m.sure(a, false), "gone: only four times in a row, and not in the middle of a new look");
    }
    check(giveBack(false, false, 1) && !giveBack(true, false, 1), "after a purchase: put back once, never again and again");
    check(!giveBack(false, true, 1) && giveBack(false, true, 5), "after a purchase: gone for one on the same part of you is replaced, a whole look gone isn't");
    printf("%s\n", failed ? "tattoo rules: FAILED" : "tattoo rules: all passed");
    return failed ? 1 : 0;
}

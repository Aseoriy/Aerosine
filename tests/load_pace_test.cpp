// The pace the Anywhere menus load at (src/load_pace.h, 0.15.6), on a model of the game made from frames measured in game: the mod shop's
// pages are some 70,000 points at 0.014 ms each, on top of a frame the graphics card makes in its own time.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\load_pace_test.cpp /Fe:build\load_pace_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/load_pace_test.cpp -o build/load_pace_test
#include "../src/load_pace.h"

#include <cstdio>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

struct Run { double seconds, worst, mean; int frames; };
// `spare`: how much script work fits in a usual frame unseen, because the graphics card takes longer anyway.
static Run open(double usual, double spare, double msPerPoint, double work, const loadPace::Limits& l, bool uneven, int fixed = 0) {
    loadPace::Usual before;
    for (int i = 0; i < 40; ++i) before.add(uneven ? (i % 2 ? usual * 1.6 : usual * 0.4) : usual);
    if (uneven) before = {};
    if (uneven) for (int i = 0; i < 40; ++i) before.add(usual + (i % 3 - 1) * usual * 0.15);
    loadPace::Pace p;
    int points = p.start(l, before.ms());
    Run r{0, 0, 0, 0};
    while (work > 0 && r.seconds < 60) {
        if (fixed) points = fixed;
        const double extra = points * msPerPoint;
        double ms = usual + (std::max)(0.0, extra - spare);
        if (uneven) ms += (r.frames % 2 ? 0.35 : -0.35) * usual;
        work -= points;
        r.seconds += ms / 1000;
        r.worst = (std::max)(r.worst, ms);
        ++r.frames;
        points = p.next(ms, r.seconds);
    }
    r.mean = r.seconds * 1000 / r.frames;
    return r;
}

int main() {
    const loadPace::Limits shop{200, 7000, 28.0, 21.0};
    struct { const char* what; double usual, spare, perPoint; bool uneven; double longer = 1.45, wait = 3.6; } pcs[] = {
        {"41 fps, the graphics card is the limit (measured)", 24, 8, 0.014, false}, {"the same, uneven frames", 24, 8, 0.014, true},
        {"30 fps", 33, 8, 0.016, false}, {"30 fps, a slow processor is the limit", 33, 0, 0.02, false, 1.5, 5.2},  // 1.4 s of work whatever the pace
        {"60 fps", 16.6, 4, 0.011, false}, {"60 fps, uneven", 16.6, 2, 0.011, true}, {"144 fps", 7, 1, 0.008, false}};
    for (const auto& pc : pcs) {
        const Run old = open(pc.usual, pc.spare, pc.perPoint, 70000, shop, pc.uneven, 7000), own = open(pc.usual, pc.spare, pc.perPoint, 70000, shop, pc.uneven, 350),
                  now = open(pc.usual, pc.spare, pc.perPoint, 70000, shop, pc.uneven);
        std::printf("%-52s 0.15.5 %.1f s worst %3.0f ms | the game's %.1f s | now %.1f s, worst %3.0f ms, mean %.1f of %.1f ms\n", pc.what, old.seconds, old.worst, own.seconds,
                    now.seconds, now.worst, now.mean, pc.usual);
        CHECK(now.worst < pc.usual * 1.9 + 5, "no frame anywhere near twice as long as usual");
        CHECK(now.mean < pc.usual * pc.longer + 3, "the picture stays about as smooth as it was");
        CHECK(now.seconds < pc.wait, "and the shop is there in a few seconds");
        CHECK(now.seconds < own.seconds, "sooner than at the game's own pace");
    }
    {   // the lists of the other menus: cheaper points
        const loadPace::Limits lists{400, 4000, 100.0, 60.0};
        const Run r = open(24, 8, 0.004, 90000, lists, false);
        CHECK(r.seconds < 1.5 && r.worst < 34, "cheap lists still go in quickly");
    }
    {
        const Run r = open(24, 8, 0.014, 400000, shop, false);
        CHECK(r.seconds < 14, "a car with far more parts doesn't wait for ever");
    }
    {
        loadPace::Usual u;
        CHECK(u.ms() == 33.0, "nothing known yet: 30 frames a second");
        for (int i = 0; i < 31; ++i) u.add(i % 10 == 0 ? 400 : 20);
        CHECK(u.ms() == 20.0, "hitches before the opening don't count as usual");
        loadPace::Pace p;
        const int first = p.start(shop, u.ms());
        for (int i = 0; i < 60; ++i) p.next(20, 0.02 * i);
        const int quick = p.points();
        CHECK(quick > first * 4 && quick <= 7000, "frames stay short: the pace goes up, no further than 0.15.5's");
        CHECK(p.next(200, 1) <= quick / 2 + 1, "one long frame: half at once");
        for (int i = 0; i < 40; ++i) p.next(200, 1);
        CHECK(p.points() == int(21.0 * 20), "never below the fewest");
        CHECK(p.next(0, 1) == int(21.0 * 20), "a frame without a time changes nothing");
        for (int i = 0; i < 12; ++i) p.next(20, 1);
        const int found = p.points();
        p.settle();
        for (int i = 0; i < 300; ++i) p.next(20, 0);
        CHECK(p.points() == found, "open: no faster than what went well while it loaded");
    }
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}

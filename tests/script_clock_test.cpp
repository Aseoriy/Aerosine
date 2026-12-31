// Pause Mission Timers' clock (src/script_clock.h, 0.15.5): what the game's scripts are told through a pause, after it and
// while it catches up, and when it does which.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\script_clock_test.cpp /Fe:build\script_clock_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/script_clock_test.cpp -o build/script_clock_test
#include "../src/script_clock.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace scriptclock;
static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)
static bool about(double a, double b) { return std::fabs(a - b) < 0.35; }

// The game's clock in frames of 5 to 40 ms. In each one the scripts ask before the menu's turn and after it.
struct World {
    Rule r;
    int32_t now = 1000000, seen = 0, alive = 1000000;
    bool any = false, back = false;  // back: a script saw its clock go back
    void ask() {
        const int32_t s = told(r, now, alive);
        back = back || (any && s < seen);
        any = true;
        seen = s;
    }
    void one(Mode m) {
        ask();
        if (m != r.mode || again(r, now) || lapsed(r, now, alive)) {  // the menu's turn, as in mtimers.cpp
            r = next(r, m, now, alive);
            ask();  // a script between the two
        }
        alive = now;
        ask();
    }
    void run(int32_t ms, Mode m) {
        one(m);
        for (const int32_t end = now + ms; now < end;) now = std::min(end, now + 5 + std::rand() % 36), one(m);
    }
    // The menu has no turn (it hangs), the scripts go on.
    void hang(int32_t ms) {
        for (const int32_t end = now + ms; now < end;) now = std::min(end, now + 5 + std::rand() % 36), ask();
    }
    int64_t late() const { return behind(r, now, alive); }
};
static void clockTests() {
    {
        World w;
        w.run(5000, Mode::Keep), w.run(5000, Mode::CatchUp);
        CHECK(w.seen == w.now && !w.back, "never paused: the game's own");
    }
    {   // a countdown of 90 s, paused for 3 minutes after 20 s
        World w;
        w.one(Mode::Keep);
        const int32_t end = w.seen + 90000;
        w.run(20000, Mode::Keep), w.run(180000, Mode::Hold);
        CHECK(end - w.seen == 70000 && w.late() == 180000, "paused: the countdown keeps its 70 s");
        w.run(30000, Mode::Keep);
        CHECK(end - w.seen == 40000 && w.late() == 180000, "30 s after the pause it has 40 s");
        w.run(100000, Mode::CatchUp);
        CHECK(w.late() == 155000, "100 s of catching up take 25 s off");
        w.run(620000, Mode::CatchUp);
        CHECK(w.late() == 0 && w.seen == w.now, "caught up after 12 minutes: the game's own again");
        CHECK(!w.back, "it never went back");
    }
    {
        World w;
        w.one(Mode::Keep);
        int64_t held = 0;
        bool stood = true;
        for (int i = 0; i < 200; ++i) {
            const int32_t from = w.now, at = w.seen;
            w.run(1 + std::rand() % 4000, Mode::Hold);
            stood = stood && w.seen == at;
            held += w.now - from;
            w.run(1 + std::rand() % 4000, Mode::Keep);
        }
        CHECK(stood && w.late() == held && !w.back, "on and off 200 times: behind by exactly the time it was held");
    }
    {
        World w;
        w.run(40000, Mode::Hold), w.one(Mode::CatchUp);
        const int32_t at = w.seen;
        for (int i = 0; i < 8000; ++i) ++w.now, w.one(Mode::CatchUp);
        CHECK(w.seen - at == 10000, "8 s in steps of 1 ms are 10 s for the scripts: a quarter faster at any frame rate");
        const int32_t late = w.now - 16;
        w.one(Mode::Keep);
        CHECK(w.now - told(w.r, w.now, w.alive) == 38000 && told(w.r, late, w.alive) == w.seen, "an ask with the time of the frame before gets what the rule began with, not less");
        for (Mode m : {Mode::Hold, Mode::CatchUp, Mode::Keep}) w.now += 5000, w.one(m), w.back = w.back || told(w.r, w.now - 16, w.alive) < w.seen;
        CHECK(!w.back, "whatever the rule: no ask goes back");
        w.run(400000, Mode::CatchUp);
        CHECK(w.seen == w.now && !w.back, "and it never gets past the game's");
    }
    {
        World w;
        w.run(60000, Mode::Hold);
        w.now = 500;  // an ask before the menu's turn too
        w.ask(), w.back = false;
        w.one(Mode::Hold);
        CHECK(w.seen == 500 && w.late() == 0, "the game's clock began again: nothing to be behind of");
        w.run(2000000, Mode::Hold);
        CHECK(w.seen == 500, "and it's held from there");
    }
    {   // the menu hangs in a pause: the clock can't stand still for good
        World w;
        w.run(5000, Mode::Hold);
        const int32_t at = w.seen;
        w.hang(kLapse);
        CHECK(w.seen == at, "no turn for 10 s: still held");
        w.hang(60000);
        CHECK(w.seen == at + 60000 && w.late() == 15000 && !w.back, "after that the scripts' clock goes on from where it stood");
        w.run(5000, Mode::Hold);
        CHECK(w.seen == at + 60000 && w.late() == 20000 && !w.back, "the menu is back: held again from there, never back");
        w.run(5000, Mode::Keep), w.hang(60000), w.one(Mode::Keep);
        CHECK(w.late() == 20000 && !w.back, "switched off, a menu without a turn changes nothing");
        for (int i = 0; i < 300; ++i) w.one(Mode::Hold), w.hang(std::rand() % 13000);
        CHECK(!w.back, "turns up to 13 s apart: never back");
    }
    {
        World w;
        w.now = w.alive = 2147480000;
        w.run(3000, Mode::Hold), w.run(600, Mode::Keep);
        CHECK(w.seen == 2147480600 && !w.back, "close to the largest number the clock can show");
    }
}

// Ten looks a second, with the switch and a mission from second a to b.
struct Span { double a, b; };
struct Got { double hold = 0, keep = 0, up = 0, offAt = -1; int offs = 0; };
static Got drive(const std::vector<Span>& on, const std::vector<Span>& mission, double secs) {
    auto in = [](const std::vector<Span>& s, double t) { for (const Span& x : s) if (t >= x.a && t < x.b) return true; return false; };
    Watch w;
    Got g;
    bool was = false, itself = false;  // itself: it went off by itself and stays off until it's switched on again
    for (int i = 0; i < int(secs * 10); ++i) {
        const double t = i / 10.0;
        const bool want = in(on, t);
        if (want != was) was = want, itself = false;
        const Step s = step(w, want && !itself, in(mission, t), t);
        if (s.goOff) itself = true, ++g.offs, g.offAt = t;
        (s.mode == Mode::Hold ? g.hold : s.mode == Mode::Keep ? g.keep : g.up) += 0.1;
    }
    return g;
}
static void ruleTests() {
    Got g = drive({{20, 80}}, {{0, 200}}, 400);
    CHECK(about(g.hold, 60) && g.offs == 0, "in a mission: held while it's on");
    CHECK(about(g.up, 400 - 200 - kOver), "off again: it catches up only when the mission is over");
    g = drive({{20, 1000}}, {{0, 200}}, 1000);
    CHECK(g.offs == 1 && about(g.offAt, 200 + kOver) && about(g.up, 1000 - 200 - kOver), "left on: goes off with the mission");
    g = drive({{20, 150}}, {{0, 60}, {65, 300}}, 400);
    CHECK(g.offs == 0 && about(g.hold, 130), "a restart, 5 s without a mission: stays on");
    g = drive({{10, 40}, {60, 90}}, {{0, 100}}, 200);
    CHECK(g.offs == 0 && about(g.hold, 60), "on twice in one mission");
    g = drive({{10, 5000}}, {{100, 130}}, 1000);
    CHECK(g.offs == 1 && about(g.offAt, 130 + kOver), "on before the mission: goes off with its end");
    g = drive({{10, 130}}, {}, 1000);
    CHECK(g.offs == 0 && about(g.hold, 120) && about(g.up, 1000 - 130 - kKeepUnseen), "no mission seen: held, then kept 5 minutes");
    g = drive({{10, 5000}}, {}, 5000);
    CHECK(g.offs == 1 && about(g.offAt, 10 + kUnseen) && about(g.hold, kUnseen), "no mission seen: goes off after 10 minutes");
    g = drive({{10, 9000}}, {{0, 9000}}, 9000);
    CHECK(g.offs == 1 && about(g.offAt, 10 + kLongest) && about(g.up, 0), "in a mission: goes off after 30 minutes, and is kept");
    g = drive({{20, 80}}, {{0, 100}, {150, 400}}, 400);
    CHECK(about(g.up, 150 - 100 - kOver), "a new mission while it catches up: kept again, no countdown runs faster");
}

int main() {
    clockTests();
    ruleTests();
    std::printf("script_clock_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}

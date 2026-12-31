// Match PC Clock's and Faster Clock's rules (src/pc_clock.h, 0.15.5): a game clock at the pace it's given, against a PC's.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\pc_clock_test.cpp /Fe:build\pc_clock_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/pc_clock_test.cpp -o build/pc_clock_test
#include "../src/pc_clock.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace pcclock;
static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

struct World {
    State s;
    double now = 1000, game = 9 * 3600, pc = 15 * 3600, speed = 1;  // speed: slow motion
    int pace = kGamePace, day = 0, sets = 0, want = kRealPace;
    double most = 0;  // the furthest the clock went between two looks
    bool match = true, frozen = false, busy = false, waits = false, stops = false;
    void go(double secs, double by = 0.25) {
        for (double end = now + secs; now < end - 1e-9;) {
            now += by;
            pc = std::fmod(pc + by, double(kDay));
            const double was = game;
            if (!frozen && !stops) game += by * speed * 60000.0 / pace;
            while (game >= kDay) game -= kDay, ++day;
            const Do d = step(s, {now, int(game), pace, frozen, busy || stops}, want, match ? int(pc) : -1);
            if (d.level) game -= std::fmod(game, 60.0);
            if (d.pace) {  // the game keeps the milliseconds it has counted of the minute
                const double part = std::fmod(game, 60.0);
                game += part * pace / d.pace - part;
                pace = d.pace;
            }
            most = std::max(most, std::fmod(game - was + kDay, double(kDay)));
            if (d.time >= 0) game = d.time, ++sets;
            waits = d.waits;
        }
    }
    bool same() const { return std::abs(apart(int(game), int(pc))) <= kNear + 1; }
};

int main() {
    {
        World w;
        w.go(0.25);
        CHECK(w.pace == kRealPace && w.sets == 0, "on: the PC's pace at once");
        w.go(0.25);
        CHECK(w.same() && w.sets == 1, "and its time at the next look");
        w.go(3 * 86400.0);
        CHECK(w.same() && w.day == 3 && w.sets == 1, "three days: three midnights, and the time never had to be set again");
        w.speed = 0.5;
        w.go(3600);
        CHECK(w.same() && w.sets > 300, "slow motion: kept up with");
    }
    for (int at = kDay - 400; at < kDay + 400; at += 7) {  // around midnight, the two up to a minute apart
        World w;
        w.pc = at % kDay;
        w.game = ((at + (at * 13) % 120 - 60) % kDay + kDay) % kDay;
        const bool before = w.game > kDay / 2;
        w.go(1200);
        if (!w.same() || w.day != (before && at + 1200 > kDay ? 1 : 0)) { CHECK(false, "near midnight: the right time and the right day"); break; }
    }
    CHECK(true, "near midnight");
    {
        World w;
        w.go(10);
        w.game = 3 * 3600;
        const int sets = w.sets;
        w.go(kQuiet - 1);
        CHECK(w.sets == sets && w.waits && w.pace == kGamePace, "the game set the time: it keeps it, at its own pace");
        w.go(2);
        CHECK(w.same() && w.pace == kRealPace, "30 s later the PC's");
        for (int i = 0; i < 100; ++i) w.game = std::fmod(w.game + 300, double(kDay)), w.go(0.25);
        CHECK(w.waits && w.sets == sets + 1, "the hours pass in a scene: nothing set against it");
        w.go(kQuiet + 1);
        CHECK(w.same(), "and the PC's time after it");
        w.stops = true, w.game = 0, w.go(4000);
        CHECK(w.game == 0 && w.waits, "a clock the game stopped stays");
        w.stops = false, w.go(kQuiet + 1);
        CHECK(w.same(), "until it runs again");
        w.busy = true, w.go(100);
        CHECK(w.waits && w.pace == kGamePace, "a mission: the game's own pace");
        w.busy = false, w.go(kQuiet + 1);
        w.pace = 700, w.go(100);
        CHECK(w.waits && w.pace == 700, "a pace somebody else set stays");
        w.pace = kGamePace, w.go(kQuiet + 1);
        CHECK(w.same() && w.pace == kRealPace, "until it's the game's own again");
        w.pace = kGamePace, w.go(0.25);
        CHECK(!w.waits && w.pace == kRealPace, "the pace alone put back (a script's reset): ours again at once");
    }
    {
        World w;
        w.go(10), w.frozen = true, w.go(5000);
        CHECK(!w.same() && w.sets == 1, "Freeze Clock: nothing is set");
        w.frozen = false, w.go(0.25);
        CHECK(w.same(), "off: the PC's time at once");
        w.frozen = w.busy = true, w.go(10);
        CHECK(w.waits && w.pace == kGamePace, "a mission while Freeze Clock is on: the game's own pace, should the mission let its clock run");
        w.frozen = w.busy = false, w.go(kQuiet + 1);
        CHECK(giveBack(w.s, w.pace) == kGamePace && giveBack(w.s, w.pace) == 0, "off: the game's own pace, once");
        State s;
        s.ours = kRealPace;
        CHECK(giveBack(s, 700) == 0, "a pace somebody else set isn't touched");
    }
    for (int perSecond : {1, 2, 5, 10, 20})
        for (double by : {0.25, 0.4, 3.0}) {
            World w;
            w.match = false, w.want = 1000 / perSecond, w.game = 0;
            w.go(by), w.game = 0, w.s.last = -1;
            const int day = w.day;
            w.go(600, by);
            const double passed = (w.day - day) * double(kDay) + w.game;
            CHECK(std::fabs(passed - 600.0 * 60 * perSecond) < 400 * by * perSecond && !w.waits && w.sets == 0, "Faster Clock: the minutes it says, no time set, never taken for the game's doing");
        }
    for (int from = 0; from < 60; from += 7) {  // in game, 2026-12-29: 20 minutes a second, put on at any second of the minute
        World w;
        w.match = false, w.want = 50, w.game = 9 * 3600 + 50 * 60 + from;
        w.go(0.25);
        const double start = w.game;
        w.most = 0;
        w.go(5);
        CHECK(!w.waits && w.pace == 50 && std::fabs(w.game - start - 6000) < 400 && w.most <= 301, "20 minutes a second from the first second on, evenly");
        for (double hitch : {0.4, 0.9, 1.2}) {  // the game's clock goes on by more than the time between two looks
            w.game += hitch * 60000 / w.pace;
            w.go(0.25);
        }
        CHECK(!w.waits && w.pace == 50, "a hitch isn't the game's doing");
        w.want = 1000, w.go(5), w.want = 50, w.most = 0, w.go(5);
        CHECK(!w.waits && w.pace == 50 && w.most <= 301, "another speed: no jump and no wait");
        w.game = std::fmod(w.game + 3 * 3600, double(kDay)), w.go(0.25);
        CHECK(w.waits && w.pace == kGamePace, "the game goes three hours on: its own pace");
    }
    std::printf("pc_clock_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}

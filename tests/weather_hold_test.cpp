// The rules that keep a weather you picked with a launcher's weather fix running (src/weather_hold.h, 0.15.6, #644), against a
// stand-in for that fix: a lock that stands unchanged in free roam for 15, 30 or 120 s is let go of.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\weather_hold_test.cpp /Fe:build\weather_hold_test.exe /Fo:build\
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/weather_hold_test.cpp -o build/weather_hold_test
#include "../src/weather_hold.h"

#include <algorithm>
#include <cstdio>

using namespace weatherhold;
static int g_fail = 0, g_pass = 0;
#define CHECK(c, ...) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL (line %d): ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

constexpr int kCycle = 1, kScript = 99;  // weathers: the game's own, a script's. A pick: any other

struct Game {
    int forced = -1, shown = kCycle;
    bool frozen = false, mission = false, clockRuns = true;
};

// The weather fix in the launcher, called after each of the game's weather updates. Two sorts: the first only compares while it
// counts, Tequila's compares always, and leaves a lock alone that comes back within 10 s of its release.
struct Fix {
    bool tequila = false;
    double limit = 30, last = -1, sum = 0, releasedAt = -1e9;
    int type = -2, oldType = -1, releases = 0;
    bool froze = false, oldFroze = false, spared = false;
    void update(Game& g, double now) {
        const double dt = last < 0 ? 0 : std::min(now - last, 0.25);
        last = now;
        const bool lock = g.forced >= 0 || g.frozen, counts = lock && !g.mission;
        if ((counts || tequila) && (g.forced != type || g.frozen != froze)) type = g.forced, froze = g.frozen, sum = 0;
        if (tequila && lock && g.forced == oldType && g.frozen == oldFroze && now - releasedAt < 10) spared = true;
        if (!counts) { sum = 0; if (!tequila) type = -2, froze = false; return; }
        if (spared && tequila) return;
        if (g.clockRuns) sum += dt;
        if (sum < limit) return;
        oldType = g.forced, oldFroze = g.frozen, releasedAt = now;
        g.forced = -1, g.frozen = false, g.shown = kCycle;
        sum = 0, type = -2, froze = false, ++releases;
    }
};

// What weather.cpp does with the rules, by the same names.
struct Kerosene {
    Game& g;
    State hold;
    int cur = -1, flips = 0, backs = 0;
    bool keep = false, fixed = true, addon = false;  // fixed: false is 0.15.5. addon: its weather.frozen is still in the game
    double check = 0, longest = 0;
    void setFrozen(bool on, double now) { g.frozen = on; start(hold, now); }
    void apply(int w, double now) {
        cur = w;
        g.forced = g.shown = w;
        if (keep || hold.flipped) setFrozen(keep, now);
        start(hold, now);
        check = now + 0.5;
    }
    void keepRow(bool on, double now) { keep = on; setFrozen(on, now); }
    void release(double now) { keep = false; cur = -1; setFrozen(false, now); g.forced = -1; g.shown = kCycle; }
    void settle(double now) { if (hold.flipped) setFrozen(keep, now); }
    void tick(double now) {
        if (fixed && cur >= 0 && due(hold, now)) {
            const double since = hold.since;
            if (step(hold, now, !g.mission && g.forced == cur && !addon)) {
                g.frozen = flag(hold, keep);
                if (hold.flipped) ++flips; else longest = std::max(longest, now - since);
            }
        }
        if (cur < 0 || !keep || now < check || g.shown == cur) return;
        check = now + 0.5;
        g.forced = g.shown = cur;
        ++backs;
        if (!hold.flipped) g.frozen = true;
    }
};

struct World {
    Game g;
    Fix fix;
    Kerosene k{g, {}};
    double now = 1000, nextTick = 1000, nextUpdate = 1000, tickEvery, updateEvery, uneven = 0, wrong = 0;
    unsigned seed = 7;
    World(double ticks = 30, double updates = 30, double limit = 30, bool tequila = false) : tickEvery(1 / ticks), updateEvery(1 / updates) {
        fix.limit = limit, fix.tequila = tequila;
    }
    World(const World&) = delete;
    double vary() { seed = seed * 1103515245u + 12345u; return 1 + uneven * (((seed >> 16) & 1023) / 511.5 - 1); }
    void one() {  // whichever comes first
        const double was = now;
        const bool other = k.cur >= 0 && g.shown != k.cur;
        if (nextTick <= nextUpdate) now = nextTick, k.tick(now), nextTick += tickEvery * vary();
        else now = nextUpdate, fix.update(g, now), nextUpdate += updateEvery * vary();
        if (other) wrong += now - was;  // seconds with another weather than the pick
    }
    void go(double secs) { for (const double end = now + secs; std::min(nextTick, nextUpdate) < end;) one(); }
    void hitch(double secs) { now += secs, nextTick += secs, nextUpdate += secs; }
    bool flipped() { for (int i = 0; i < 100000 && !k.hold.flipped; ++i) one(); return k.hold.flipped; }  // on to the next flip
};

int main() {
    for (const bool tequila : {false, true}) for (const double limit : {15.0, 30.0, 120.0}) for (const bool keep : {false, true}) {
        World w(30, 30, limit, tequila);  // 0.15.5: the bug
        w.k.fixed = false;
        if (keep) w.k.keepRow(true, w.now);
        w.k.apply(5, w.now);
        w.go(limit - 1);
        const int early = w.fix.releases;
        w.go(2);
        CHECK(!early && w.fix.releases == 1, "without the fix: let go of after %.0f s (keep %d, tequila %d)", limit, keep, tequila);
        w.go(10 * limit);
        CHECK(keep ? w.k.backs >= 1 && w.g.shown == 5 : w.g.shown == kCycle, "and it's put back with Keep, gone without");
        if (keep && !tequila) CHECK(w.fix.releases >= 10, "over and over (%d)", w.fix.releases);
    }

    // An hour at each limit. Ticks and the game's updates a second: as many of each, more updates, more ticks
    const double rates[][2] = {{10, 10}, {30, 30}, {60, 60}, {144, 144}, {28, 30}, {36, 30}, {20, 60}, {48, 144}, {10, 144}, {60, 30}, {144, 30}, {144, 11}};
    for (const bool tequila : {false, true}) for (const double limit : {15.0, 30.0, 120.0}) for (const bool keep : {false, true})
        for (const auto& r : rates) for (const double uneven : {0.0, 0.6}) {
            if (uneven > 0 && r[1] < 12) continue;  // uneven, 10 updates a second are 6 at times
            World w(r[0], r[1], limit, tequila);
            w.uneven = uneven;
            if (keep) w.k.keepRow(true, w.now);
            w.k.apply(5, w.now);
            w.go(3600);
            CHECK(!w.fix.releases && w.g.shown == 5 && w.g.forced == 5 && !w.k.backs, "an hour: %d releases (limit %.0f, keep %d, tequila %d, %.0f ticks, %.0f updates, uneven %.1f)",
                  w.fix.releases, limit, keep, tequila, r[0], r[1], uneven);
            const double most = std::max(kFlip, kFlipTicks * (1 + uneven) / r[0]) + (1 + uneven) / r[0] + 1e-6;
            CHECK(w.k.flips > 3600 / (kEvery + 1) && w.k.longest <= most, "every few seconds, no longer than it needs (%d, %.3f s)", w.k.flips, w.k.longest);
        }

    for (const bool keep : {false, true}) for (const double secs : {0.3, 2.0, 40.0}) {  // hitches, pauses and loads: neither ticks nor updates
        World w(30, 30, 15);
        if (keep) w.k.keepRow(true, w.now);
        w.k.apply(5, w.now);
        for (int i = 0; i < 400; ++i) {
            if (i % 2) w.flipped(); else w.go(1.7);
            w.hitch(secs);
            w.go(0.04);  // the first tick after it
            if (i % 2) CHECK(w.k.hold.flipped || w.g.frozen == keep, "a hitch in a flip: over soon after it");
            w.go(0.2);
            if (i % 2) CHECK(!w.k.hold.flipped && w.g.frozen == keep, "and the flag is as it should be");
        }
        CHECK(!w.fix.releases && w.g.shown == 5, "hitches of %.1f s: never let go of", secs);
    }

    for (const bool keep : {false, true}) {  // whatever comes in the middle of a flip
        const auto during = [keep](const char* what, bool after, auto act) {
            World w(30, 30, 15);
            if (keep) w.k.keepRow(true, w.now);
            w.k.apply(5, w.now);
            CHECK(w.flipped() && w.g.frozen != keep, "a flip under way");
            act(w);
            CHECK(!w.k.hold.flipped && w.g.frozen == after, "%s in a flip: the flag is %d at once (keep %d)", what, after, keep);
            w.go(2);
            CHECK(w.g.frozen == after, "%s: and it stays (keep %d)", what, keep);
        };
        during("Keep This Weather", !keep, [keep](World& w) { w.k.keepRow(!keep, w.now); });
        during("another weather (a pick, Snow, Random Weather)", keep, [](World& w) { w.k.apply(6, w.now); });
        during("the same weather again", keep, [](World& w) { w.k.apply(5, w.now); });
        during("Back to Normal, Snow Off, Turn Everything Off", false, [](World& w) { w.k.release(w.now); });
        during("a reload or another copy of Kerosene", keep, [](World& w) { w.k.settle(w.now); });
        during("a mission", keep, [](World& w) { w.g.mission = true; w.go(2 * w.tickEvery); });
        during("a script's weather", keep, [keep](World& w) { w.g.forced = kScript; if (!keep) w.g.shown = kScript; w.go(2 * w.tickEvery); });
        during("an addon", keep, [](World& w) { w.k.addon = true; w.go(2 * w.tickEvery); });

        World w(30, 30, 15);  // missions
        if (keep) w.k.keepRow(true, w.now);
        w.k.apply(5, w.now);
        for (int i = 0; i < 50; ++i) {
            w.go(3 + i * 0.37);
            w.g.mission = true;
            w.go(0.2);
            const int flips = w.k.flips;
            w.go(60);
            CHECK(w.k.flips == flips && w.g.frozen == keep, "in a mission the flag is left alone");
            w.g.mission = false;
        }
        CHECK(!w.fix.releases && w.g.shown == 5, "after a mission: held again in time (keep %d)", keep);
    }

    {   // a script puts its own weather in place of a plain pick: the launcher's fix lets go of that one as it always does
        World w(30, 30, 30);
        w.k.apply(5, w.now);
        w.go(20);
        w.g.forced = w.g.shown = kScript;
        w.go(0.2);
        const int flips = w.k.flips;
        w.go(29);
        CHECK(w.k.flips == flips && !w.g.frozen && !w.fix.releases, "a script's own weather: the flag is left alone");
        w.go(2);
        CHECK(w.fix.releases == 1 && w.g.shown == kCycle, "and it isn't held for the script");
    }
    {   // an addon's flag is in the game: left alone until undo.cpp has taken it out
        World w(30, 30, 15);
        w.k.addon = w.g.frozen = true;
        w.k.apply(5, w.now);
        w.go(10);
        CHECK(!w.k.flips && w.g.frozen, "an addon has the flag: left alone");
        w.k.addon = w.g.frozen = false;
        w.go(600);
        CHECK(w.k.flips > 100 && !w.fix.releases, "taken out: ours is held");
    }
    {   // the way back with Keep This Weather, should something change it all the same
        World w(30, 30, 1e9);
        w.k.keepRow(true, w.now), w.k.apply(5, w.now);
        w.go(10);
        w.g.forced = w.g.shown = kScript, w.g.frozen = false;
        w.wrong = 0;
        w.go(5);
        CHECK(w.k.backs == 1 && w.g.shown == 5 && w.g.forced == 5 && w.wrong <= w.tickEvery + 1e-6, "put back on the next tick (%.3f s)", w.wrong);
        const int backs = w.k.backs;
        for (int i = 0; i < 300; ++i) w.g.forced = w.g.shown = kScript, w.go(1 / 30.0);
        CHECK(w.k.backs - backs <= 21, "a script that sets its own every frame: twice a second at most (%d in 10 s)", w.k.backs - backs);
    }
    std::printf("weather_hold_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}

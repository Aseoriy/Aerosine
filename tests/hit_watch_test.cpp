// Auto Repair's hit watch (src/hit_watch.h, 0.14.5: #384): a crash is seen by the speed it loses, and repaired once.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\hit_watch_test.cpp /Fe:build\hit_watch_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/hit_watch_test.cpp -o build/hit_watch_test
#include "../src/hit_watch.h"

#include <algorithm>
#include <cstdio>
#include <functional>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

// Runs `seconds` of frames `fps` a second, the car's speed given by speed(t); returns how many repairs were due.
static int run(std::function<float(double)> speed, double seconds, double fps) {
    hits::Watch w;
    int repairs = 0;
    for (double t = 0; t <= seconds; t += 1.0 / fps) repairs += w.frame(speed(t), t) ? 1 : 0;
    return repairs;
}

int main() {
    for (double fps : {60.0, 30.0, 14.0, 10.0}) {
        char what[160];
        auto say = [&](const char* s) { std::snprintf(what, sizeof what, "%.0f fps: %s", fps, s); return what; };
        // Cruising, and the ordinary ways a car slows down or speeds up: nothing to repair.
        CHECK(run([](double) { return 25.f; }, 10, fps) == 0, say("cruising at 90 km/h: no repair"));
        CHECK(run([](double t) { return t < 2 ? 25.f : float(std::max(0.0, 25.0 - (t - 2) * 10.0)); }, 10, fps) == 0,
              say("hard braking (1 g) to a stop: no repair"));
        CHECK(run([](double t) { return t < 2 ? 25.f : float(std::max(0.0, 25.0 - (t - 2) * 15.0)); }, 10, fps) == 0,
              say("an emergency stop (1.5 g): no repair"));
        CHECK(run([](double t) { return float(std::min(60.0, t * 8.0)); }, 10, fps) == 0,
              say("full throttle from a standstill: no repair"));
        CHECK(run([](double t) { return t < 3 ? 10.f : 40.f; }, 10, fps) == 0,
              say("Speed Boost (a jump in speed): no repair"));
        // A crash: from 25 m/s to nearly nothing in a tenth of a second.
        CHECK(run([](double t) { return t < 3 ? 25.f : t < 3.1 ? 12.f : 1.f; }, 10, fps) == 1,
              say("a crash into a wall: one repair"));
        // A crash that tumbles on: several hits close together, one repair after the last.
        CHECK(run([](double t) {
                  if (t < 3) return 30.f;
                  if (t < 3.3) return 18.f;
                  if (t < 3.6) return 14.f;
                  if (t < 3.9) return 4.f;
                  return 0.f;
              }, 10, fps) == 1,
              say("a crash that rolls on for a second: one repair, at the end"));
        // Two separate crashes far apart: one repair each.
        CHECK(run([](double t) {
                  if (t < 2) return 20.f;
                  if (t < 4) return 1.f;
                  if (t < 6) return 20.f;
                  return 1.f;
              }, 10, fps) == 2,
              say("two crashes four seconds apart: two repairs"));
        // A slow bump in a car park: under kMinSpeed, left to the health check.
        CHECK(run([](double t) { return t < 3 ? 2.f : 0.f; }, 10, fps) == 0, say("a parking tap at 7 km/h: no repair"));
    }
    {
        hits::Watch w;
        CHECK(!w.frame(25.f, 1.0) && !w.frame(1.f, 1.05) && w.pending() && w.hits() == 1, "a hit is pending");
        CHECK(!w.frame(1.f, 1.5), "not before the car has settled");
        CHECK(w.frame(1.f, 1.85) && !w.pending(), "then the repair is due, once");
        CHECK(!w.frame(1.f, 2.5), "and not again");
        w.reset();
        CHECK(!w.pending() && w.hits() == 0, "reset forgets it");
        // A long gap between frames (the game paused, a load) is no measure of anything.
        CHECK(!w.frame(25.f, 10.0) && !w.frame(0.f, 12.0) && !w.pending(), "a 2 s gap with the speed gone: no hit");
    }
    std::printf("hit_watch_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}

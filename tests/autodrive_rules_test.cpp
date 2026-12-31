// Auto Drive's speed for the bends ahead (0.15.5), on made-up routes.
#include "../src/autodrive_rules.h"

#include <cstdio>

int main() {
    using namespace driverules;
    int failed = 0;
    auto check = [&](bool ok, const char* what, float v = 0) {
        printf("%s %s (%.1f)\n", ok ? "ok  " : "FAIL", what, v);
        failed += !ok;
    };
    const Grip fast{6.f, 3.5f};
    const Pt north{0, 1};
    const std::vector<Pt> straight{{0, 0}, {0, 100}, {0, 1000}};
    Ahead a = look(straight, {1, 10}, north, 25, fast);
    check(a.known && a.limit > 100 && std::fabs(a.left - 990) < 1 && std::fabs(a.off - 1) < 0.1f, "a straight road: no limit", a.limit);

    const std::vector<Pt> corner{{0, 0}, {0, 300}, {300, 300}};
    a = look(corner, {0, 10}, north, 25, fast);
    check(a.limit > 25, "a corner 290 m away: not yet at 90 km/h", a.limit);
    a = look(corner, {0, 200}, north, 25, fast);
    check(a.limit < 26 && a.limit > 18, "100 m before it: starting to slow down", a.limit);
    a = look(corner, {0, 280}, north, 9, fast);
    check(a.limit < 11 && a.limit > 6 && a.bendTurn > 60, "at the corner: 25 to 40 km/h", a.limit);
    a = look(corner, {4, 297}, {0.7f, 0.7f}, 8, fast);
    check(a.limit < 15, "half way round: still slow", a.limit);
    a = look(corner, {30, 300}, {1, 0}, 9, fast);
    check(a.limit > 40, "round it: free again", a.limit);
    // the whole approach, driven: at the speed it says, braking 3.5 m/s2 at most, it's down to the corner's speed in time
    {
        float v = 25, y = 0, worst = 0;
        for (int i = 0; i < 400 && y < 292; ++i) {
            const float want = look(corner, {0, y}, north, v, fast).limit;
            worst = std::max(worst, v - want);
            v = std::max(std::min(v, want), v - 3.5f * 0.25f), v = std::min(25.f, v);
            y += v * 0.25f;
        }
        check(v < 10 && worst < 2.5f, "driven up to it: slow enough at the corner", v);
    }
    // a long curve of 40 m radius: sqrt(6 * 40) = 15.5 m/s; one of 300 m radius: over 100 km/h
    auto arc = [](float r, float step) {
        std::vector<Pt> p{{0, -200}};
        for (float t = 0; t < 1.5f; t += step / r) p.push_back({r - r * std::cos(t), r * std::sin(t)});
        return p;
    };
    a = look(arc(40, 5), {0, -1}, north, 15, fast);
    check(a.limit > 13 && a.limit < 18, "a curve of 40 m", a.limit);
    a = look(arc(300, 40), {0, -1}, north, 27, fast);
    check(a.limit > 27, "a wide curve with points 40 m apart: full speed", a.limit);
    a = look({{0, 0}, {0, 60}, {3.5f, 75}, {3.5f, 300}}, {0, 0}, north, 20, fast);
    check(a.limit > 14, "a lane further right isn't a corner", a.limit);
    a = look(straight, {0, 500}, {0, -1}, 20, fast);
    check(a.limit <= 9, "pointing away from the route: slow until it has turned round", a.limit);
    a = look(straight, {400, 500}, north, 20, fast);
    check(!a.known && a.limit >= kNoLimit, "nowhere near the route: not known");
    a = look({{0, 100}, {0, 300}}, {2, 20}, north, 25, fast);
    check(a.known && a.off < 1 && a.limit > 25 && std::fabs(a.left - 280) < 2, "the first point left is 80 m ahead: on the route all the same", a.off);
    a = look({{0, 100}, {0, 300}}, {60, 60}, {1, 0}, 25, fast);
    check(a.known && a.off > 50, "driving away beside it: off the route", a.off);
    a = look({{0, 0}}, {0, 0}, north, 20, fast);
    check(!a.known, "no route");
    a = look({{0, 0}, {0, 0}, {0, 0}}, {0, 0}, {0, 0}, 20, fast);
    check(!a.known, "points on top of each other");
    a = look({{0, 0}, {0, 100}, {0, 0}}, {0, 90}, north, 10, fast);
    check(a.known && a.limit >= kSlowest && a.limit < 12, "a U-turn: slow, never below 18 km/h", a.limit);

    check(nextSpeed(25, 9, 25, 0.75f) == 9 && nextSpeed(9, 25, 25, 0.75f) == 9.75f && nextSpeed(24.8f, kNoLimit, 25, 0.75f) == 25 &&
          nextSpeed(25, kNoLimit, 20, 0.75f) == 20, "slower at once, faster step by step, never over yours");
    check(crashed(20, 12) && !crashed(20, 17) && !crashed(3, 0), "a hit, not braking");
    {
        const Push how{6.5f, 4.f};
        auto one = [&](Pt at, Pt vel, float speed) { return traffic({0, 0}, north, speed, {{at, vel}}, how).limit; };
        check(one({0, 80}, {0, 14}, 25) > 25, "a slower car 80 m ahead: full speed", one({0, 80}, {0, 14}, 25));
        check(one({0, 14}, {0, 14}, 25) < 22 && one({0, 14}, {0, 14}, 25) > 16, "close behind it: slower, still faster than it", one({0, 14}, {0, 14}, 25));
        check(one({3.5f, 14}, {0, 14}, 25) >= kNoLimit, "in the next lane: past it");
        check(one({0, 30}, {}, 25) < 20 && one({0, 30}, {}, 25) > 10, "one that stands 30 m ahead: braking", one({0, 30}, {}, 25));
        check(one({0, 8}, {}, 6) < 6, "right behind it: slow", one({0, 8}, {}, 6));
        check(one({-3.5f, 40}, {0, -15}, 25) >= kNoLimit && one({0, 40}, {0, -15}, 25) < 25, "an oncoming one only counts in this lane");
        check(one({-20, 30}, {15, 0}, 20) < 20 && one({20, 30}, {15, 0}, 20) >= kNoLimit && one({0, -10}, {0, 30}, 20) >= kNoLimit,
              "one that crosses: braked for when it would be there, not when it's gone; never for one behind", one({-20, 30}, {15, 0}, 20));
        // driven up behind one at 50 km/h that never makes room: no hard hit
        float me = 0, v = 25, it = 60, bump = 0;
        for (int i = 0; i < 80; ++i) {
            const float want = std::min(25.f, traffic({0, me}, north, v, {{{0, it}, {0, 14}}}, how).limit);
            v = std::max(std::min(v + 1, want), v - 7 * 0.25f), me += v * 0.25f, it += 14 * 0.25f;
            if (it - me < 4.8f) { bump = std::max(bump, v - 14), me = it - 4.8f; }
        }
        check(bump < 2.f, "one that never makes room: at most a touch", bump);
        // and up to one that stands
        me = 0, v = 25, bump = 0;
        for (int i = 0; i < 120; ++i) {
            const float want = std::min(25.f, traffic({0, me}, north, v, {{{0, 100}, {}}}, how).limit);
            v = std::max(std::min(v + 1, want), v - 7 * 0.25f), me += v * 0.25f;
            if (100 - me < 4.8f) { bump = std::max(bump, v), me = 95.2f; }
        }
        check(bump < 2.f, "up to one that stands: at most a touch", bump);
    }
    {
        Patience p;
        bool any = false;
        for (double t = 0; t < 2.4; t += 0.25) any = any || p.pushing(t, 0, true, 2.5);
        check(!any && p.pushing(2.6, 0, true, 2.5) && p.pushing(6, 5, false, 2.5) && !p.pushing(9, 10, false, 2.5), "waits 2.5 s behind a standing car, then goes round it");
        Patience q;
        for (double t = 0; t < 20; t += 0.25) any = any || q.pushing(t, 8, true, 2.5);
        check(!any, "one that's moving is followed");
    }
    {
        Away w;
        const Ahead back = look(straight, {0, 500}, {0, -1}, 5, fast), on = look(straight, {0, 500}, north, 5, fast);
        bool any = false;
        for (double t = 0; t < 7.9; t += 0.25) any = any || w.ignore(t, back, 5);
        check(!any && w.ignore(8.5, back, 5) && w.ignore(20, on, 5) && !w.ignore(24, on, 5), "driving away from the route for 8 s: not slowed for it any more");
        Away x;
        for (double t = 0; t < 30; t += 0.25) any = any || x.ignore(t, on, 5);
        check(!any, "on its way: never");
    }
    printf("%s\n", failed ? "FAILED" : "all ok");
    return failed != 0;
}

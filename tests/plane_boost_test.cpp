// A plane's boosts go off with the brake and come back with the throttle (0.15.0, #404, #353, src/plane_boost.h).
#include "../src/plane_boost.h"

#include <cstdio>
#include <limits>

int main() {
    int failed = 0;
    auto check = [&](bool ok, const char* what) {
        printf("%s %s\n", ok ? "ok  " : "FAIL", what);
        failed += !ok;
    };
    {
        planeboost::Hold h;
        check(h.frame(true, 0.f, 0.f), "a plane just entered: boosted");
        check(h.frame(true, 0.f, 1.f), "full throttle: boosted");
        check(h.frame(true, 0.f, 0.f), "throttle let go, no brake yet: still boosted, as before");
        check(!h.frame(true, 1.f, 0.f), "#353: full brake, no throttle: stock at once");
        bool stayed = true;
        for (int i = 0; i < 600; ++i) stayed = stayed && !h.frame(true, i % 40 < 20 ? 1.f : 0.f, 0.f);
        check(stayed, "tapping the brake on the way down: stock the whole time");
        check(!h.frame(true, 0.f, 0.f), "brake let go, rolling out: still stock");
        check(h.frame(true, 0.f, 1.f), "throttle again: boosted at once");
    }
    {
        planeboost::Hold h;
        check(!h.frame(true, 1.f, 1.f), "both held: the brake wins");
        check(h.frame(true, 0.f, 1.f), "brake let go with the throttle held: boosted");
        check(h.frame(true, 0.1f, 0.f), "a finger resting on the brake changes nothing");
        h.frame(true, 1.f, 0.f);
        check(!h.frame(true, 0.f, 0.1f), "nor one resting on the throttle");
        const float nan = std::numeric_limits<float>::quiet_NaN();
        check(!h.frame(true, nan, nan), "a reading that isn't a number changes nothing");
    }
    {
        planeboost::Hold h;
        bool on = true;
        for (int i = 0; i < 100; ++i) on = on && h.frame(false, 1.f, i % 2 ? 1.f : 0.f);
        check(on, "a car, boat or helicopter braking: boosted as before");
        h.frame(true, 1.f, 0.f);
        check(h.frame(false, 0.f, 0.f) && h.frame(true, 0.f, 0.f), "out of a braked plane into a car: nothing carried over");
    }
    printf("%s\n", failed ? "FAILED" : "all passed");
    return failed ? 1 : 0;
}

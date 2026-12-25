// How Kerosene's cameras move (src/camera_motion.h), and the old way beside it.
//   cl /std:c++17 /EHsc /W4 /WX tests\camera_motion_test.cpp
#include "../src/camera_motion.h"
#include <cstdio>
#include <random>
#include <vector>

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) {
    ok ? ++g_pass : ++g_fail;
    if (!ok) printf("FAILED: %s\n", what);
}
using namespace cammotion;

// How uneven the steps are: the mean change from one to the next, in percent of the mean step.
static double rough(const std::vector<double>& s) {
    double sum = 0., d = 0.;
    for (size_t i = 0; i < s.size(); ++i) {
        sum += s[i];
        if (i) d += std::fabs(s[i] - s[i - 1]);
    }
    return 100. * (d / double(s.size() - 1)) / (sum / double(s.size()));
}

int main() {
    std::mt19937 rng(7);
    const int rates[] = {30, 60, 144};
    for (int hz : rates) {  // even frames, Kerosene's turn up to 3 ms (or a fifth of a frame) late
        const double frame = 1. / hz, late = std::min(0.003, frame * 0.2);
        std::uniform_real_distribution<double> u(0., late);
        FrameClock c;
        std::vector<double> was, now;
        double last = 0., sumWas = 0., sumNow = 0.;
        for (int i = 1; i <= hz * 20; ++i) {
            const double t = i * frame + u(rng), dt = t - last;
            last = t;
            const float s = c.step(float(dt));
            sumWas += dt, sumNow += s;
            if (i > hz) was.push_back(dt), now.push_back(s);
        }
        printf("  %3d fps: steps uneven by %.2f%% before, %.2f%% now\n", hz, rough(was), rough(now));
        check(rough(now) < rough(was) * 0.25, "the clock's steps are at least four times as even");
        check(std::fabs(sumWas - sumNow) < frame, "and no time is lost or made up");
    }
    {
        FrameClock c;
        for (int i = 0; i < 60; ++i) c.step(1.f / 60.f);
        check(std::fabs(c.step(0.08f) - 0.08f) < 0.004f, "a hitch goes through at once");
        float s = 0.f;
        for (int i = 0; i < 5; ++i) s = c.step(1.f / 60.f);
        check(std::fabs(s - 1.f / 60.f) < 0.003f, "and is over with it");
        for (int i = 0; i < 40; ++i) s = c.step(1.f / 30.f);
        check(std::fabs(s - 1.f / 30.f) < 0.002f, "another frame rate is followed");
        check(c.step(5.f) <= 0.21f, "a load of seconds isn't one leap");
        check(c.step(0.f) >= 0.f, "never backwards");
    }
    {  // a second of flying and half a second of stopping, at each rate
        float way[3];
        for (int k = 0; k < 3; ++k) {
            Flight f;
            float x = 0.f;
            for (int i = 0; i < rates[k]; ++i) x += f.step(10.f, 1.f / rates[k], 0.09f);
            for (int i = 0; i < rates[k] / 2; ++i) x += f.step(0.f, 1.f / rates[k], 0.09f);
            way[k] = x;
        }
        printf("  a flight of 10 m: %.3f %.3f %.3f m\n", way[0], way[1], way[2]);
        check(std::fabs(way[0] - way[2]) < 0.03f && std::fabs(way[1] - way[2]) < 0.03f, "the same way at 30, 60 and 144");
        check(std::fabs(way[0] - 10.f) < 0.05f, "easing in and out cancel out");
        Flight f;
        check(f.step(10.f, 0.033f, 0.09f) < 0.1f, "a soft start");
        for (int i = 0; i < 60; ++i) f.step(0.f, 0.033f, 0.09f);
        check(f.speed() == 0.f, "a full stop");
        check(Flight{}.step(10.f, 0.1f, 0.f) == 1.f, "no easing: the whole way");
    }
    {
        Glide g;
        g.add(1.f);
        check(g.step(0.033f, 0.f) == 1.f && g.left() == 0.f, "smoothing 0: the mouse at once");
        g.add(15.f);
        float sum = 0.f, first = g.step(0.033f, 0.05f, 0.01f);
        sum += first;
        for (int i = 0; i < 40; ++i) sum += g.step(0.033f, 0.05f, 0.01f);
        check(first < 8.f && std::fabs(sum - 15.f) < 0.0001f && g.left() == 0.f, "a wheel click is let out, all of it");
        Glide h;
        h.add(1.f);
        float at = 0.f;
        for (int i = 0; i < 3; ++i) at += h.step(1.f / 30.f, lookTau(0.3f));
        check(at > 0.95f, "the default smoothing is there within 0.1 s");
    }
    {  // a hand turning evenly, 1000 counts a second
        std::uniform_real_distribution<double> u(0., 0.003);
        Glide g;
        FrameClock c;
        std::vector<double> was, now;
        double last = 0.;
        long lastX = 0;
        for (int i = 1; i <= 600; ++i) {
            const double t = i / 30. + u(rng);
            const long x = long(t * 1000.);
            const double lost = i % 3 ? 0. : 2.;  // moved between reading the cursor and putting it back
            was.push_back(double(x - lastX) - lost);
            g.add(float(x - lastX));
            now.push_back(g.step(c.step(float(t - last)), lookTau(0.3f)));
            lastX = x;
            last = t;
        }
        was.erase(was.begin(), was.begin() + 60), now.erase(now.begin(), now.begin() + 60);
        printf("  an even turn of the mouse at 30 fps: uneven by %.2f%% before, %.2f%% now\n", rough(was), rough(now));
        check(rough(now) < rough(was) * 0.6, "the mouse's turn is more even");
    }
    {
        Source s;
        check(!s.raw(true, false, true) && s.raw(true, true, true) && s.raw(true, false, false), "the mouse itself once it's seen, and from then on");
        check(!s.raw(false, true, true) && !s.raw(true, false, false), "not while the pad still turns the game's camera");
        s.raw(true, true, true);
        bool on = true;
        for (int i = 0; i < 9; ++i) on = on && s.raw(true, false, true);
        check(on && s.raw(true, true, true), "a few frames without counts aren't the end of it");
        for (int i = 0; i < 10; ++i) on = s.raw(true, false, true);
        check(!on, "another program took the mouse's counts: back to the cursor");
    }
    {
        float x, y;
        stick(0.1f, 0.1f, 0.16f, &x, &y);
        check(x == 0.f && y == 0.f, "the stick's dead zone");
        stick(0.17f, 0.f, 0.16f, &x, &y);
        check(x > 0.f && x < 0.01f, "no jump at its edge");
        stick(1.f, 0.f, 0.16f, &x, &y);
        check(std::fabs(x - 1.f) < 0.001f, "all the way: full speed");
        stick(0.7071f, 0.7071f, 0.16f, &x, &y);
        check(std::fabs(x - y) < 0.001f && std::fabs(x * x + y * y - 1.f) < 0.01f, "the same speed in every direction");
    }
    {
        Shown s;
        for (int i = 0; i < 30; ++i) {
            if (i >= 2) s.seen(float(i - 2), 0.f, 0.f);  // the place set two frames before this one's
            s.set(float(i), 0.f, 0.f);
        }
        check(s.count() > 20 && std::fabs(s.frames() - 1.) < 0.01, "one frame between setting the camera and seeing it");
        Shown still;
        for (int i = 0; i < 9; ++i) still.seen(0, 0, 0), still.set(0, 0, 0);
        check(still.count() == 0, "a still camera tells nothing");
    }
    {
        Stats s;
        for (int i = 0; i < 30; ++i) s.frame(i % 2 ? 0.034f : 0.032f, 0.033f);
        check(std::fabs(s.fps() - 30.3) < 0.1 && std::fabs(s.wobbleMs() - 2.) < 0.01 && s.usedMs() < 0.01, "the log's numbers");
    }
    printf("camera_motion_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}

#include "../src/drivetrain_hud.h"
#include "../src/drivetrain_visibility.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
using namespace drive;
static int samples = 0;
static void check(float actual, double expected, double tolerance = .001) {
    if (std::abs(actual - expected) > tolerance) {
        std::fprintf(stderr, "Expected %.6f, got %.6f\n", expected, actual);
        std::exit(1);
    }
}
struct Rig {
    Acceleration a;
    Input x;
    Command y;
    uint32_t clock = 0;
    void sample(float speed, int dt, int gear = 1, bool pause = false) {
        x.time += dt;
        if (!pause) clock += dt;
        x.speed = speed;
        x.forward = speed;
        a.sample(x, y, gear, clock);
        ++samples;
    }
    void wait(int n = 20) {
        for (int i = 0; i < n; ++i) sample(0, 20);
    }
    void launch(bool lc = true) {
        wait();
        y.launched = lc;
        sample(0, 16);
        y.launched = false;
    }
    void pull(int dt, float acceleration, int limit, float initial = 0) {
        for (int ms = dt; ms <= limit; ms += dt) sample(initial + acceleration * (.001f * ms), dt);
    }
};
int main() {
    HudVisibility hud;
    assert(hud.visible(1000, 100, false, true));
    assert(!hud.visible(1032, 132, true, true));
    assert(!hud.visible(1232, 332, false, true));
    assert(hud.visible(1300, 400, false, true));
    assert(!hud.visible(1316, 416, false, false));
    assert(!hud.visible(1440, 416, false, true));
    assert(hud.visible(1460, 436, false, true));
    assert(!hud.visible(1900, 452, false, true));
    assert(hud.visible(1980, 532, false, true));
    assert(hud.visible(10, 0, false, true));
    Options defaults;
    assert(!defaults.times && !defaults.launchLight);
    for (bool lc : {false,true}) for (int dt : {4,7,11,16,24,33,50,80,125,166})
        for (float acc : {3.5f,6.f,10.f,18.f,24.f}) {
            Rig r;
            r.x.time = 9123456789ull;
            r.clock = 0xffffff00u;
            r.launch(lc);
            r.pull(dt, acc, int(61000.f / acc) + dt);
            for (int metric : {0, 1}) {
                const double a = metric ? 100. / 3.6 : 60. * .44704;
                const double b = metric ? 200. / 3.6 : 130. * .44704;
                auto& t = r.a.units[metric].times;
                check(t[0].last, a / acc, lc ? .001 : .12 / acc + .001);
                check(t[1].last, b / acc, lc ? .001 : .12 / acc + .001);
                check(t[2].last, (b-a) / acc);
                check(t[0].last + t[2].last, t[1].last);
                for (auto& s : t) assert(s.last == s.best && !s.running());
            }
        }
    Rig roll;
    roll.sample(22, 16);
    roll.pull(17, 8, 5000, 22);
    check(roll.a.units[0].times[2].last, (130-60) * .44704 / 8.);
    check(roll.a.units[1].times[2].last, 100 / 3.6 / 8.);
    for (auto& group : roll.a.units) assert(!group.times[0].last && !group.times[1].last);
    Rig record;
    record.launch();
    record.pull(15, 10, 6200);
    record.launch();
    record.pull(11, 5, 12000);
    auto& t = record.a.units[1].times[0];
    check(t.last, 100 / 3.6 / 5.);
    check(t.best, 100 / 3.6 / 10.);
    record.launch();
    record.pull(20, 6, 1000);
    check(t.seconds(record.x.time, 1), 1.);
    check(t.seconds(record.x.time, 2), 100 / 3.6 / 5.);
    check(t.seconds(record.x.time, 3), 100 / 3.6 / 10.);
    record.x.brake = 1;
    record.sample(6, 20);
    assert(!t.running());
    check(t.last, 100 / 3.6 / 5.);
    for (int i=0; i<10; ++i) {
        Rig r;
        r.launch();
        r.pull(20, 10, 3500);
        auto& m = r.a.units[1].times;
        assert(m[0].last && m[1].running() && m[2].running());
        switch(i) {
        case 0: r.x.brake = .3f; break;
        case 1: r.x.hand = true; break;
        case 2: r.x.side = 32.f; break;
        case 3: r.y.nativeDrive = true; break;
        case 4: r.x.time -= 1000; break;
        case 5: r.x.time += 250; break;
        case 6: r.sample(30, 25); break;
        case 7: r.sample(67, 25); break;
        case 8: r.sample(35, 25, -1); break;
        case 9: for(int j=0;j<20;++j) r.sample(35, 20, 1, true); break;
        }
        r.sample(35, 20);
        for (auto& s : m) assert(!s.running());
        assert(m[0].best && !m[1].last && !m[2].last);
    }
    Rig staged;
    staged.x.hand = true;
    staged.wait(100);
    staged.x.hand = false;
    staged.y.launched = true;
    staged.sample(0, 16);
    staged.y.launched = false;
    staged.wait(15);
    staged.pull(20, 10, 6000);
    check(staged.a.units[1].times[0].last, .3 + 100 / 3.6 / 10.);
    LaunchLight light;
    Input x;
    Command y;
    x.time = 5000;
    x.gas = 1;
    y.stage = true;
    light.sample(2,x,y,1);
    assert(!light.intensity(2,x.time));
    y.pulse = true;
    light.sample(2,x,y,1);
    assert(!light.intensity(0,x.time));
    check(light.intensity(1,x.time), .68);
    check(light.intensity(2,x.time), 1.);
    check(light.intensity(2,x.time+350), .34);
    x.time += 800;
    y.stage = y.pulse = false;
    y.launched = true;
    light.sample(2,x,y,1);
    check(light.intensity(2,x.time+210), .5);
    assert(!light.intensity(2,x.time+421));
    y.launched = false;
    light.sample(2,x,y,2);
    assert(!light.intensity(2,x.time));
    std::printf("HUD checks passed: %d samples, both units, standing and rolling starts, PB, aborts, light states.\n",samples);
}

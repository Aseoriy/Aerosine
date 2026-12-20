#include "../src/drivetrain_tuning_logic.h"
#include <cassert>
#include <cstdio>
#include <limits>
using namespace drive;

static bool shift(Options c, Input x, bool up, int rpm) {
    Command out;
    Rhythm rhythm;
    x.time = 100;
    x.rpm = float(rpm);
    rhythm.shouldPop(c, x, up ? 1 : 2, out, false);
    x.time += 25;
    return rhythm.shouldPop(c, x, up ? 2 : 1, out, false);
}

static bool overrun(Options c, Input x, int rpm) {
    tuning::Tune t;
    t.burble = true;
    t.minRpm = 4800;
    tuning::Sound sound;
    x.rpm = float(rpm);
    x.gas = 1.f;
    x.speed = x.forward = 15.f;
    for (x.time = 100; x.time <= 400; x.time += 25)
        sound.tick(t, x, {}, 2, false, false, false, false, false, &c);
    x.gas = 0.f;
    sound.tick(t, x, {}, 2, false, false, false, false, false, &c);
    return sound.end > x.time;
}

int main() {
    Options c;
    c.launchRpm = 4250;
    c.dip = 200;
    c.launch = c.fast = c.pedals = true;
    c.launchRelease = 1;
    c.launchMs = 100;
    c.up = {true, 1, 100, 1450};
    c.down = {true, 1, 100, 2350};
    c.upPct = 50;
    c.downPct = 40;
    assert(!c.rpmMode && c.launchPct == 60 && c.burblePct == 70 && c.dipPct == 3);
    for (int limit : {2500, 7000, 13750, 25000}) {
        Input x;
        x.redline = float(limit);
        c.rpmMode = 1;
        const int aim = limit * 60 / 100;
        const int drop = (limit * 3 + 50) / 100;
        assert(launchTarget(c, x) == aim);
        assert(launchDrop(c, x, float(aim)) == drop);
        for (bool up : {false,true}) {
            int floor = limit * (up ? 50 : 40) / 100;
            assert(!shift(c, x, up, floor - 1));
            assert(shift(c, x, up, floor));
        }
        assert(!overrun(c, x, limit * 70 / 100 - 1));
        assert(overrun(c, x, limit * 70 / 100));
        for (int mode : {0, 1}) {
            c.mode = mode;
            Box b;
            Input a = x;
            a.time = 1000;
            a.hand = true;
            a.gas = 1.f;
            a.rpm = float(aim);
            auto first = b.tick(c, a);
            assert(first.stage && first.rev == aim && b.release.target == aim);
            a.time += 30;
            auto next = b.tick(c, a);
            assert(next.stage && std::abs(next.rev - (aim-drop)) < .01f);
        }
        c.rpmMode = 0;
        assert(launchTarget(c, x) == std::min(4250,limit));
        assert(launchDrop(c,x,4250) == 200);
        assert(shiftMinimum(c,x,true) == 1450 && shiftMinimum(c,x,false) == 2350);
        assert(tuning::overrunMinimum(c, tuning::Tune{}, x) == 5000);
        std::printf("limit %d: launch %d, dip %d, overrun %d, up %d, down %d OK\n",
                    limit, aim, drop, limit*70/100, limit/2, limit*40/100);
    }
    int checks = 0;
    for (int rpm=1000; rpm<=25000; ++rpm) {
        int prior=0;
        for (int pct=0; pct<=100; ++pct) {
            const int v = rpmAt(float(rpm),pct);
            assert(v>=prior && v<=rpm && std::abs(v*100-rpm*pct)<=50);
            prior=v;
            ++checks;
        }
    }
    c.rpmMode=1;
    Input truck;
    truck.redline=2500;
    truck.idle=850;
    c.launchPct=20;
    assert(launchTarget(c,truck)==850 && !launchDrop(c,truck,850));
    c.upPct=c.downPct=0;
    assert(shift(c,truck,true,850) && shift(c,truck,false,850));
    assert(!rpmAt(0,100) && !rpmAt(std::numeric_limits<float>::quiet_NaN(),50));
    std::printf("%d conversions, idle floor, unrestricted pops and invalid limits OK\n", checks);
}

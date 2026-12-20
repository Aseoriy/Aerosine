#include "../src/drivetrain_logic.h"
#include <cassert>
#include <cstdio>
using namespace drive;
namespace {
struct Start {
    Box b;
    Options c;
    Rhythm sound;
    Input x;
    Command q;
    bool pop = false;
    Start(int mode, int profile, int interval = 200) {
        c.mode = mode;
        c.launch = c.launchPops = c.fast = c.pedals = true;
        c.launchRpm = 5000;
        c.dip = 200;
        c.launchMs = interval;
        c.launchRelease = profile;
        c.releasePops = 3;
        c.up = {true, 2, 100, 0};
        x.time = 1000;
        x.hand = true;
        x.gas = 1.f;
        x.rpm = 1000;
        step(0);
    }
    void step(int ms) {
        x.time += ms;
        q = b.tick(c, x);
        pop = sound.shouldPop(c, x, b.gear, q, false);
    }
    void ready(int phase = 0) {
        step(500 + phase);
        assert(q.stage && q.pulse && pop && q.disengage && q.overrideGas && q.gas == 0.f);
        x.hand = false;
        x.rpm = 1800;
    }
};
}
int main() {
    int runs = 0, checks = 0;
    for (int mode : {0, 1}) for (int profile : {0, 1, 2}) for (int dt : {4, 8, 11, 16, 25, 33, 50, 80, 125})
        for (int interval : {40, 100, 200}) for (int phase = 0; phase < interval; ++phase) {
            Start t(mode, profile, interval);
            t.ready(phase);
            const float launchRpm = t.q.rev;
            t.step(dt);
            assert(t.q.launched && !t.q.disengage && !t.q.stage && !t.q.overrideBrake);
            assert(t.q.assisting == bool(profile) && t.q.overrideGas == bool(profile));
            if (profile) assert(t.q.gas == t.x.gas);
            assert(std::abs(t.q.rev - (profile == 2 ? 5000.f : profile == 1 ? 4700.f : .78f * launchRpm)) < .01f);
            int pops = t.pop ? 1 : 0;
            float previous = t.q.rev;
            for (int ms = dt; ms <= 1200; ms += dt) {
                t.step(dt);
                assert(!t.q.launched && !t.q.overrideGas && !t.q.overrideBrake && !t.q.disengage);
                assert(t.q.rev <= previous + .01f);
                if (!profile && ms >= 90) assert(t.q.rev == -1.f);
                if (profile == 1 && ms <= 180) assert(t.q.rev == 4700);
                if (profile == 2 && ms <= 440) assert(t.q.rev == 5000);
                if (ms >= (profile == 2 ? 900 : 500)) assert(!t.q.assisting && t.q.rev == -1.f);
                previous = t.q.rev;
                if (t.pop) ++pops;
                ++checks;
            }
            assert(pops <= 3);
            if (!profile) assert(pops == 0);
            if (profile == 2 && dt <= 50) assert(pops == 3);
            ++runs;
        }
    for (int mode : {0, 1}) for (int profile : {1, 2}) {
        Start early(mode, profile);
        early.x.hand = false;
        early.step(10);
        assert(!early.q.assisting && !early.q.launched && !early.pop);
        for (int variant = 0; variant < 15; ++variant) {
            Start t(mode, profile);
            t.ready();
            t.step(16);
            assert(t.q.assisting);
            switch (variant) {
            case 0: t.x.gas = .8f; break;
            case 1: t.x.brake = .15f; break;
            case 2: t.x.neutral = true; break;
            case 3: t.x.shift = 1; break;
            case 4: t.x.hand = true; break;
            case 5: t.x.current = t.x.target = 2; break;
            case 6: t.x.speed = 16.f; break;
            case 7: t.x.side = -3; break;
            case 8: t.x.forward = -1; break;
            case 9: t.x.customRatio = true; break;
            case 10: t.x.time += 250; break;
            case 11: t.x.time -= 500; break;
            case 12: t.c.mode = 1 - mode; break;
            case 13: t.c.launch = false; break;
            case 14: t.c.launchRelease = 0; break;
            }
            t.step(20);
            assert(!t.q.assisting && !t.sound.releaseLeft);
            if (variant == 4) continue;
            t.x = {};
            t.x.time = t.b.last + 16;
            t.x.gas = 1;
            t.step(16);
            assert(!t.q.assisting && !t.q.launched && !t.sound.releaseLeft);
        }
        Start shift(mode, profile, 80);
        shift.ready();
        shift.step(16);
        shift.x.rpm = 6500;
        shift.step(90);
        assert(shift.pop && shift.q.rev < 0 && !shift.q.overrideGas);
        shift.x.target = 2;
        shift.x.shift = mode ? 0 : 1;
        shift.step(10);
        assert(!shift.q.assisting && shift.q.rev < 0 && shift.pop && !shift.sound.releaseLeft);
        shift.x.shift = 0;
        shift.x.current = 2;
        shift.x.rpm = 1800;
        shift.step(99);
        assert(!shift.pop && shift.q.rev < 0 && !shift.q.assisting);
        shift.step(1);
        assert(shift.pop);
        Start capped(mode, profile);
        capped.x.redline = 4000;
        capped.ready();
        capped.step(20);
        assert(capped.q.rev >= 3700 && capped.q.rev <= 3800);
        Start quiet(mode, profile);
        quiet.ready();
        quiet.c.launchPops = false;
        for (int n = 0; n < 100; ++n) {
            quiet.step(12);
            assert(!quiet.pop);
        }
    }
    for (int mode : {0, 1}) for (int profile : {0, 1, 2}) for (int variant = 0; variant < 10; ++variant) {
        Start t(mode, profile);
        t.c.up.count = 1;
        t.c.firstShiftPops = variant == 1 ? 0 : 3;
        if (variant == 2) t.c.up.on = false;
        if (variant == 3) t.c.up.minimum = 6800;
        t.ready();
        t.step(16);
        t.x.rpm = 6000;
        // Allow D's 240 ms native-drive window after the simulated slide.
        for (int ms = 100; ms <= (variant == 4 ? 4000 : 1400); ms += 100) {
            t.x.gas = (variant == 5 && ms == 200) ? .55f : 1.f;
            t.x.brake = (variant == 6 && ms == 300) ? .15f : 0.f;
            t.x.side = (variant == 7 && ms == 1000) ? 3.f : 0.f;
            if (variant == 9 && ms == 200) t.c.launch = false;
            t.step(ms == 600 && variant == 8 ? 225 : 100);
        }
        assert(!t.q.assisting);
        for (int gear : {2, 3}) {
            t.x.target = gear;
            t.x.shift = mode ? 0 : 1;
            t.step(16);
            assert(t.b.gear == gear && !t.q.assisting);
            t.x.current = gear;
            t.x.shift = 0;
            int pops = t.pop ? 1 : 0;
            for (int i = 0; i < 6; ++i) {
                t.step(50);
                pops += int(t.pop);
            }
            const int expected = (variant == 2 || variant == 3) ? 0 :
                                 (profile && variant == 0 && gear == 2 ? 3 : 1);
            assert(pops == expected);
        }
    }
    for (int dt : {5, 16, 29, 55, 125}) for (int profile : {0, 1, 2}) {
        Start t(1, profile);
        LaunchTimer timer;
        t.ready();
        bool heldRpm = false;
        for (int ms = 0; ms <= 6000; ms += dt) {
            // Synthetic 20 km/h per second to check interpolation, not a physics model.
            t.x.speed = t.x.forward = float(ms) / 180.f;
            t.step(dt);
            timer.sample(t.x, t.q, t.b.gear);
            if (t.q.assisting && t.q.rev > t.x.rpm) heldRpm = true;
        }
        assert(!timer.running && std::abs(timer.to50 - 2.5f) < .001f && std::abs(timer.to100 - 5.f) < .001f);
        assert(heldRpm == bool(profile));
        Start bad(1, profile);
        bad.ready();
        bad.step(dt);
        timer.sample(bad.x, bad.q, bad.b.gear);
        assert(timer.running && !timer.to50 && !timer.to100);
        bad.step(225);
        timer.sample(bad.x, bad.q, bad.b.gear);
        assert(!timer.running && !timer.to50 && !timer.to100);
    }
    std::printf("%d simulated releases, %d post-release samples, cancellation, audio and timer checks passed.\n", runs, checks);
}

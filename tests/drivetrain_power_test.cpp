#include "../src/drivetrain_tuning_logic.h"
#include <cassert>
#include <cstdio>
using namespace drive;
using namespace drive::tuning;
struct Rig {
    Options opt;
    Tune t;
    Box b;
    Input x;
    SelectorControl controller;
    Ratios rs{{0, 4.f, 2.8f, 2.f, 1.5f, 1.2f, 1.f}};
    Rig(int gear = 3) {
        opt.mode = 1;
        opt.fast = opt.pedals = true;
        t.shiftPct = 45;
        x.current = x.target = gear;
        x.speed = x.forward = 27;
        x.rpm = 3150;
        x.time = 1000;
        x.gas = 1;
        b.start(opt, x);
    }
    Command step(int dt = 16, bool blocked = false) {
        x.time += dt;
        return controller.tick(b, opt, t, x, rs, blocked);
    }
};
static int runs = 0, frames = 0;
static void checkHunt(int period, int pct, int top, int stale, int fast, int redline) {
    Rig rig(1);
    auto& x = rig.x;
    x.top = top;
    x.redline = float(redline);
    x.idle = float(redline) * .113f;
    rig.t.shiftPct = pct;
    rig.opt.fast = fast != 0;
    for (int i = 1; i <= top; i++)
        rig.rs.value[i] = 4.6f * std::pow(top == 5 ? .64f : top == 6 ? .755f : .85f, float(i - 1));
    float base = rig.rs.value[1];
    // Load then accelerate smoothly. Simulate a conflicting native request
    // every frame and stale sensor RPM for up to 140 ms after shifts.
    int previous = 1;
    int changed = 0, changes = 0;
    float oldRPM = 0;
    const float limit = x.redline * pct / 100.f;
    for (int i = 0; i < 18000; i += period) {
        x.speed = x.forward = 4.f + .003f * i;
        const float rpm = limit * (.6f + .00036f * i) * rig.rs.value[x.current] / base;
        x.rpm = (changed && i - changed < stale) ? oldRPM : std::max(x.idle, std::min(x.redline, rpm));
        x.target = x.current == 1 ? 2 : x.current - 1;
        x.gas = i % 2400 < 1800 ? 1.f : .71f;
        const auto y = rig.step(period);
        ++frames;
        assert(y.ownRange && !y.disengage && y.lo == y.hi && y.lo >= 1 && y.hi <= top);
        if (y.lo != previous) {
            assert(y.lo == previous + 1);
            assert(x.rpm + .5f >= limit);
            assert(y.force == y.lo);
            assert(!changed || i - changed >= 210);
            oldRPM = x.rpm;
            changed = i;
            ++changes;
        }
        x.current = previous = y.lo;
    }
    assert(x.current == top && changes == top - 1);
    ++runs;
}
static void transitions() {
    // At 45%, 3149 rpm should hold and 3150 should shift despite a contradictory target.
    Rig a;
    a.x.rpm = 3149;
    a.x.target = 4;
    assert(a.step().hi == 3);
    a.x.rpm = 3150;
    assert(a.step().force == 4);
    // Previous gear stays visible for another sample.
    a.x.target = 2;
    assert(a.step().force == 4);
    a.x.current = 4;
    a.x.rpm = 2362;
    for (int i = 0; i < 200; i++) assert(a.step().lo == 4);
    a.x.rpm = 1150;
    for (int i = 0; i < 60; i++) assert(a.step().lo == 4);
    a.x.speed = a.x.forward = 14;
    assert(a.step().force == 3);
    a.x.current = 3;
    a.x.rpm = 1650;
    for (int i = 0; i < 50; i++) assert(a.step().hi == 3);
    a.x.rpm = 3200;
    a.x.speed = a.x.forward = 24;
    assert(a.step().force == 4);
    a.x.current = 4;
    a.x.gas = .72f;
    a.x.rpm = 2300;
    assert(a.step().ownRange);
    a.x.gas = .4f;
    assert(!a.step().ownRange);
    for (int i = 0; i < 17; i++) {
        Rig r;
        r.x.rpm = 3000;
        assert(r.step().ownRange);
        switch (i) {
        case 0:
            r.x.hand = true;
            break;
        case 1:
            r.x.brake = .4f;
            break;
        case 2:
            r.x.side = 32;
            break;
        case 3:
            r.x.forward = -1;
            break;
        case 4:
            r.t.shiftPct = 0;
            break;
        case 5:
            r.x.neutral = true;
            break;
        case 6:
            r.x.customRatio = true;
            break;
        case 7:
            r.x.gas = 0;
            break;
        case 8:
            r.x.current = -1;
            break;
        case 9:
            r.x.speed = .25f;
            break;
        case 10:
            r.rs.value[2] = 0;
            break;
        case 11:
            r.rs.value[3] = NAN;
            break;
        case 12:
            r.x.shift = -1;
            r.x.padShift = true;
            break;
        case 13:
            r.opt.mode = 0;
            break;
        case 14:
            r.b.release.active = true;
            break;
        case 15:
            r.b.staged = true;
            break;
        }
        auto y = r.step(20, i == 16);
        assert(!r.controller.power.selected);
        if (i == 13) {
            // Switching to manual holds the engaged gear without resyncing the clutch.
            assert(y.ownRange && y.lo == r.x.current && y.hi == r.x.current && !y.force);
        } else assert(!y.ownRange);
        if (i == 5 || i == 12) assert(y.neutral);
    }
    Rig z;
    z.x.rpm = 3200;
    z.x.target = 2;
    z.t.paddles = true;
    z.x.shift = -1;
    z.x.padShift = true;
    auto c = z.step();
    assert(c.ownRange && c.lo == 2 && z.controller.holdGear == 2 && !z.controller.power.selected);
    z.x.shift = 0;
    z.x.rpm = 4600;
    z.x.current = 2;
    for (int i = 0; i < 249; i++) assert(z.step(20).lo == 2);
    assert(z.step(20).lo == 3);
    Rig w;
    w.x.rpm = 3149;
    w.x.target = 2;
    for (int i = 0; i < 240; i++) {
        w.x.shift = 1;
        w.x.padShift = true;
        assert(w.step().hi == 3 && w.b.selector == Drive);
    }
    w.x.speed = w.x.forward = 0;
    w.x.gas = 0;
    w.x.brake = 1;
    w.x.shift = 0;
    w.x.current = 1;
    auto rev = w.step();
    assert(!rev.ownRange && w.b.selector == Reverse && rev.force == -1);
    Rig l;
    l.t.shiftPct = 5;
    l.x.rpm = 850;
    assert(l.step().lo == 3);
    // A native downshift observed one frame after selecting an upshift
    // does not change the commanded gear when it remains safe.
    Rig n;
    n.x.rpm = 3400;
    assert(n.step().lo == 4);
    n.x.current = 4;
    n.x.rpm = 2550;
    for (int i = 0; i < 20; i++) assert(n.step().lo == 4);
    n.x.current = 3;
    n.x.rpm = 3400;
    assert(n.step().lo == 4);
}
int main() {
    for (int dt : {4, 8, 11, 16, 22, 33, 67})
        for (int pct : {20, 35, 45, 50, 55, 60, 75, 85, 90, 95, 100})
            for (int top : {5, 6, 8, 10})
                for (int stale : {0, 70, 140})
                    for (int fast : {0, 1})
                        for (int redline : {4200, 7000, 9200}) checkHunt(dt, pct, top, stale, fast, redline);
    transitions();
    printf("PASS power shift: %d sweeps, %d frames, plus release and manual priority tests\n", runs, frames);
}

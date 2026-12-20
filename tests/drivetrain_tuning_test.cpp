#include "../src/drivetrain_tuning_logic.h"
#include <cassert>
#include <cstdio>
using namespace drive;
using namespace drive::tuning;
static Ratios r{{0, 4.f, 2.8f, 2.f, 1.5f, 1.2f, 1.f}};
static Input road() {
    Input x;
    x.time = 1000;
    x.current = x.target = 3;
    x.rpm = 4000;
    x.speed = x.forward = 27.f;
    return x;
}
static void audio(int hz) {
    Tune t;
    assert(!t.burble && !t.coastBurble && t.style == nativeLiftStyle);
    assert(t.minRpm == 5000 && t.minLoad == 50 && t.intensity == 38);
    t.burble = true;
    assert(t.duration == 2000 && t.gap == 105 && t.jitter == 45 && t.chance == 100 && t.fade);
    assert(!t.shiftPct && !t.guard && !t.paddles);
    Sound f;
    Input x = road();
    x.rpm = 5600;
    Command c;
    int hits = 0;
    for (int i = 0; i < 4 * hz; i++) {
        x.time = 1000 + i * 1000 / hz;
        x.gas = i < hz ? .82f : 0;
        f.tick(t, x, c, 3, false, false, false, false, false);
        if (f.shot) {
            assert(x.time >= 2035 && x.time < 4000);
            assert(f.note.nativeLift && f.note.db <= 0.f && f.note.db >= -8.f);
            assert(f.note.intensity >= .01f && f.note.intensity <= .381f);
            hits++;
        }
    }
    assert(hits >= 4 && hits <= 25 && !f.end);
    for (int test = 0; test < 14; ++test) {
        x = road();
        x.rpm = 5600;
        c = {};
        f = {};
        t.chance = 100;
        for (int i = 0; i <= hz; i++) {
            x.time = 1000 + i * 1000 / hz;
            x.gas = .8f;
            f.tick(t, x, c, 3, false, false, false, false, false);
        }
        x.time += 15;
        x.gas = 0;
        if (test == 0) x.brake = 1;
        if (test == 1) x.hand = true;
        if (test == 2) x.forward = -5;
        if (test == 3) x.rpm = 1400;
        if (test == 4) c.stage = true;
        if (test == 5) x.customRatio = true;
        if (test == 6) c.nativeDrive = true;
        if (test == 7) x.time += 300;
        if (test == 8) t.chance = 0;
        if (test == 9) x.gas = .2f;
        if (test == 10) x.side = 25;
        if (test == 11) c.assisting = true;
        f.tick(t, x, c, 3, false, test == 12, false, false, test == 13);
        assert(!f.shot && !f.end);
    }
    x = {};
    c = {};
    f = {};
    t = {};
    x.time = 1100;
    for (int style : {originalStyle, nativeLiftStyle}) {
        t.style = style;
        x = {};
        x.time = 1100;
        f = {};
        f.tick(t, x, c, 1, false, false, true, false, false);
        assert(f.shot && f.note.nativeLift == rumbleStyle(style));
        assert((f.note.intensity < 1.f) == rumbleStyle(style));
        x.time += 15;
        f.tick(t, x, c, 1, false, false, false, true, false);
        assert(f.preview && !f.singleLift);
        bool fired = f.shot;
        x.time += 70;
        f.tick(t, x, c, 1, false, false, false, false, false);
        assert((fired || f.shot) && f.note.nativeLift == rumbleStyle(style));
        x.speed = 1;
        x.time += 80;
        f.tick(t, x, c, 1, false, false, false, false, false);
        assert(!f.preview && !f.end && !f.shot && !c.overrideGas && c.rev < 0);
    }
    printf("%d Hz   lift pulses %d", hz, hits);
}
static void track(int hz, bool km) {
    Input x;
    Command c;
    Meter m;
    Tune t;
    t.rolling = t.delta = t.graph = true;
    float low = km ? 100 / 3.6f : 60 * .44704f;
    for (int j = 0; j < 2; j++) {
        float accel = 5 + j;
        for (int i = -hz; i <= 15 * hz; i++) {
            x.time = 2000 + j * 18000 + i * 1000 / hz;
            x.speed = x.forward = std::max(0.f, i * accel / hz);
            m.sample(t, x, c, 1, {x.speed, 0, 1, 0, true}, (uint32_t)x.time, km);
            if (i == 4 * hz && j == 1) assert(m.compare && m.delta < -.2f);
        }
        double margin = .031 + 1. / hz;
        assert(std::abs(m.best.speed[100] - low / accel) < margin);
        assert(std::abs(m.best.quarter - std::sqrt(2 * 402.336f / accel)) < margin);
        assert(std::abs(m.best.trap - std::sqrt(2 * 402.336f * accel)) < .2f);
        assert(std::abs(m.best.eighth - std::sqrt(2 * 201.168f / accel)) < margin);
        assert(std::abs(m.best.rolling - (km ? 80 / 3.6f : 80 * .44704f) / accel) < margin);
        assert(m.best.zeroHigh > 0 && m.best.split > 0);
    }
    x.brake = 1;
    for (int i = 1; i <= 15 * hz; i++) {
        x.time = 35000 + i * 1000 / hz;
        x.speed = x.forward = std::max(0.f, 90.f - i * 7.f / hz);
        m.sample(t, x, c, 1, {x.speed, 0, 1, 0, true}, (uint32_t)x.time, km);
    }
    assert(std::abs(m.best.braking - low * low / 14.f) < .18f);
    if (km)
        printf("   0-100 %.3f s   1/4 mi %.3f s   100-0 %.2f m\n", m.best.speed[100], m.best.quarter, m.best.braking);
    x.speed = 24;
    x.time += 25;
    x.brake = 0;
    m.sample(t, x, c, 1, {21, 12, 1, 0, true}, (uint32_t)x.time, km);
    assert(m.driftSince);
    x.time += 500;
    m.sample(t, x, c, 1, {24, 0, 1, 0, true}, (uint32_t)x.time, km);
    assert(m.start < 0 && !m.driftSince);
}
static void selector() {
    Tune t;
    Options o;
    Box b;
    Input x = road();
    SelectorControl q;
    auto step = [&](bool blocked = false) {
        x.time += 25;
        return q.tick(b, o, t, x, r, blocked);
    };
    b.start(o, x);
    t.paddles = true;
    x.padShift = true;
    x.shift = 1;
    auto next = step();
    assert(next.force == 4 && b.selector == Drive && q.holdGear == 4);
    x.current = x.target = 4;
    x.shift = 0;
    for (int i = 0; i < 215; ++i) step();
    assert(!q.holdGear && b.selector == Drive);
    x = road();
    b.start(o, x);
    q = {};
    x.padShift = true;
    x.shift = -1;
    auto y = step();
    assert(y.force == 2 && b.selector == Drive && q.holdGear == 2);
    x.shift = 0;
    x.current = x.target = 2;
    x.rpm = 5600;
    y = step();
    assert(q.actualMs == 25 && y.lo == 2 && y.hi == 2);
    for (int i = 0; i < 210; i++) step();
    assert(!q.holdGear);
    x.shift = -1;
    y = step();
    assert(q.denied > x.time && b.selector == Drive && !q.holdGear);
    x.shift = 0;
    x.neutral = true;
    y = step();
    assert(y.neutral && !y.force);
    x = road();
    b.start(o, x);
    q = {};
    t = {};
    t.shiftPct = 90;
    x.gas = 1;
    x.target = 4;
    y = step();
    assert(y.lo == 3 && y.hi == 3);
    x.rpm = 6500;
    y = step();
    assert(y.force == 4);
    x.current = 4;
    x.target = 5;
    y = step();
    assert(y.hi == 4);
    x = road();
    b.start(o, x);
    q = {};
    t = {};
    o.mode = 0;
    o.cut = false;
    b.start(o, x);
    x.shift = -1;
    y = step();
    assert(b.gear == 2);
    x = road();
    b.start(o, x);
    q = {};
    t.guard = true;
    x.shift = -1;
    x.rpm = 6200;
    y = step();
    assert(b.gear == 3 && q.denied > x.time);
}
static void transparent() {
    for (int n = 0; n < 16; n++) {
        Options o;
        o.mode = n & 1;
        o.pedals = n & 2;
        o.fast = n & 4;
        o.launch = n & 8;
        Input x = road();
        Box a, b;
        a.start(o, x);
        b.start(o, x);
        SelectorControl s;
        Tune t;
        for (int i = 0; i < 1500; i++) {
            x.time += 17;
            x.gas = (i % 21) * .05f;
            x.brake = i % 19 == 0 ? .8f : 0;
            x.current = i / 76 % 6 + 1;
            x.target = i / 35 % 6 + 1;
            x.rpm = 900 + (i * 91) % 5900;
            x.shift = i % 51 == 0 ? 1 : i % 64 == 0 ? -1 : 0;
            x.hand = i % 77 == 0;
            x.neutral = i % 309 == 0;
            x.speed = x.forward = (i % 50) * .5f;
            auto c = a.tick(o, x);
            auto d = s.tick(b, o, t, x, r, false);
            assert(c.lo == d.lo && c.hi == d.hi && c.force == d.force && c.disengage == d.disengage &&
                   c.overrideGas == d.overrideGas && c.gas == d.gas && c.brake == d.brake && c.rev == d.rev &&
                   c.neutral == d.neutral && a.gear == b.gear && a.selector == b.selector);
        }
    }
}
int main() {
    for (int hz : {15, 30, 45, 60, 90, 120, 240}) {
        audio(hz);
        track(hz, true);
        track(hz, false);
    }
    selector();
    transparent();
    puts("PASS - integrated audio, gears, telemetry and 24000 default comparisons");
}

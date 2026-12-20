#include "../src/drivetrain_tuning_logic.h"
#include <cassert>
#include <cstdio>

using namespace drive;
using namespace drive::tuning;
struct Fixture {
    Options o;
    Input x;
    Box b;
    Tune t;
    SelectorControl s;
    Ratios ratios{{0.f, 3.4f, 2.4f, 1.8f, 1.35f, 1.f, .75f}};
    Fixture() {
        o.fast = o.coast = o.pedals = true;
        t.paddles = true;
        x.current = x.target = 3;
        x.time = 1000;
        x.rpm = 4100;
        x.speed = x.forward = 26;
        x.gas = .45f;
        b.start(o, x);
    }
    Command next(int ms, int shift = 0, bool blocked = false) {
        x.time += ms;
        x.shift = shift;
        x.padShift = shift != 0;
        auto y = s.tick(b, o, t, x, ratios, blocked);
        if (y.force > 0) {
            x.rpm = ratios.predict(x, y.force);
            x.current = x.target = y.force;
        }
        x.neutral = false;
        return y;
    }
};
static void sequence(int interval, int gap, int cancel) {
    Fixture a;
    assert(a.next(16, 1).force == 4);
    assert(a.next(gap, 1).force == 0 && a.s.pendingTap == 1);
    switch (cancel) {
        case 1: a.x.neutral = true; break;
        case 2: a.x.hand = true; break;
        case 3: a.t.paddles = false; break;
        case 4: a.x.side = 29.f; break;
        case 5: a.x.speed = a.x.forward = 5.f; break;
        case 6: a.x.customRatio = true; break;
        case 7: a.x.rpm = a.x.idle * 1.11f; break;
        case 8: a.ratios.value[5] = 0.f; break;
        case 9: a.x.time += 450; break;
        case 10: a.o.mode = 0; break;
        case 11: break; // priority to the phone, game prompt or trainer UI
    }
    int shifts = 0;
    for (int i = 0; i < 550; i += interval) {
        auto y = a.next(interval, 0, i == 0 && cancel == 11);
        shifts += y.force == 5;
        if (y.force == 5) assert(a.x.time >= 1196);
    }
    assert(!a.s.pendingTap && shifts == int(cancel == 0));
}
static void neutral(bool automatic) {
    Fixture a;
    a.o.mode = automatic;
    a.t.guard = true;
    a.b.start(a.o,a.x);
    a.x.rpm = 5700;
    a.x.neutral = true;
    assert(a.next(16).neutral);
    if (automatic) {
        a.o.mode = 0;
        a.s = {};
        assert(a.next(16).neutral);
    }
    assert(a.next(75, 1).neutral);
    a.x.rpm = a.x.idle;
    if (!automatic) assert(a.next(75, 1).neutral);
    a.x.forward = a.x.speed = 0.f;
    assert(a.next(75, 1).force == 1);
}
static void clutch(int wait, int abort) {
    Fixture a;
    a.x.gas=1.f;a.x.rpm=3500;a.x.speed=a.x.forward=0;
    a.x.current=a.x.target=1;
    a.x.clutch=a.x.hand=true;
    a.o.manualClutch=a.o.launch=true;a.o.mode=0;a.o.launchRelease=2;
    a.b.start(a.o,a.x);
    assert(a.next(16).stage);
    a.x.hand=false;
    assert(!a.next(16).launched);
    for (int i=0; i<wait; i+=10) {
        if (abort==1) a.x.brake=.5f;
        if (abort==2) a.x.gas=.12f;
        if (abort==3) a.x.neutral = true;
        if (abort==4) a.o.launch=false;
        auto y=a.next(10);
        assert(!y.launched && !y.assisting && y.disengage && y.overrideGas && y.gas==0.f);
    }
    a.o.launch=true;a.x.brake=0.f;a.x.gas=1.f;a.x.clutch=false;
    auto y=a.next(10);
    assert(y.launched==(!abort && wait+10<=500));
    assert(!a.next(10).launched);
}
// A 1 -> 2 after lifting out of first is different from a normal shift:
// let second settle before the stock gearbox can queue third and fourth.
static void liftSequence(int dt, int cancel) {
    Fixture a;
    a.x.current = a.x.target = 1;
    a.x.speed = a.x.forward = 14.f;
    a.x.rpm = 5100.f;
    a.x.gas = 1.f;
    a.b.start(a.o, a.x);
    assert(!a.next(dt).force);
    a.x.gas = .18f;
    const auto start = a.x.time;
    while (a.x.current == 1 && a.x.time < start + 350) {
        const auto y = a.next(dt);
        assert(!y.overrideGas && (y.force == 0 || y.force == 2));
    }
    assert(a.x.current == 2 && a.x.time - start >= 145 && a.x.time - start <= Ms(145 + 2 * dt));
    const auto second = a.x.time;
    a.x.target = 1;
    auto held = a.next(dt);
    assert(!held.force && held.lo == 2 && held.hi == 2 && held.ownRange);
    a.x.target = 3;
    switch (cancel) {
        case 1: a.x.gas = 1.f; break;
        case 2: a.x.brake = .6f; break;
        case 3: a.o.fast = false; break;
        case 4: a.x.hand = true; break;
        case 5: a.x.neutral = true; break;
        case 6: a.x.customRatio = true; break;
        case 7: a.x.side = 18.f; break;
        case 8: a.x.speed = a.x.forward = 2.f; break;
        case 9: a.x.gas = 0.f; break;
        case 10: a.x.rpm = .8f * a.x.idle; a.x.target = 1; break;
        case 11: break;
        case 12: a.ratios.value[2] = 0.f; break;
        case 13: a.x.target = 2; break;
    }
    if (cancel) {
        const auto y = a.next(dt, cancel == 13 ? 1 : 0, cancel == 11);
        if (cancel == 1 || cancel == 13) assert(y.force == 3);
        if (cancel == 9) assert(y.hi == 2 && !y.force);
        if (cancel == 10) assert(y.force == 1);
        if (cancel != 9) assert(!a.s.lift.secondSpeed);
        return;
    }
    // Requests for third and fourth remain pending for a short time,
    // with no clutch churn or artificial acceleration.
    for (int gear : {2, 3}) {
        const auto since = a.x.time;
        a.x.target = gear + 1;
        while (a.x.current == gear && a.x.time < since + 1100) {
            const auto y = a.next(dt);
            assert(!y.overrideGas && !y.disengage);
            if (a.x.current == gear) assert(!y.force && y.hi == gear && y.ownRange);
        }
        assert(a.x.current == gear + 1 && a.x.time - since >= 800);
    }
    assert(a.x.time - second >= 1600);
}
static void liftRelease(int dt) {
    Fixture a;
    a.x.current = a.x.target = 1;
    a.x.rpm = 5100.f;
    a.b.start(a.o, a.x);
    for (int t = 0; t < 1400; t += dt) {
        a.x.gas = std::max(0.f, 1.f - float(t) / 420.f);
        assert(!a.next(dt).force && a.x.current == 1);
    }
    // A wide ratio step would leave second below idle.
    a.ratios.value[2] = .21f;
    a.x.gas = .18f;
    for (int t = 0; t < 600; t += dt) assert(!a.next(dt).force && a.x.current == 1);
}
// Isolated 2 -> 3 on the road still has the original short delay.
static void shiftGate() {
    Fixture a;
    a.x.current=a.x.target=2;
    a.b.start(a.o,a.x);
    a.x.rpm=5400;
    a.x.gas=.22f;
    a.x.target=3;
    assert(a.next(16).force==3);
    for(int t=16;t<320;t+=16) {
        a.x.target=4;
        Command y=a.next(16);
        assert(y.hi==3 && !y.force && y.ownRange && !y.overrideGas);
    }
    assert(a.next(16).force==4);
    a.x.target=5;
    a.x.gas=1;
    assert(a.next(16).force==5);
}
static void burst(bool up) {
    Rhythm a;
    Options o;
    Input x; x.time=1000;
    o.up=o.down={true,5,50,0};
    a.shouldPop(o,x,3,{},false);
    x.time+=100;
    int g=up?4:2;
    assert(a.shouldPop(o,x,g,{},false));
    (up?o.down:o.up).on=false;
    x.time+=50;assert(a.shouldPop(o,x,g,{},false));
    (up?o.up:o.down).on=false;
    x.time+=16;assert(!a.shouldPop(o,x,g,{},false));
    (up?o.up:o.down).on=true;
    x.time+=50;assert(!a.shouldPop(o,x,g,{},false) && !a.count);
}
int main() {
    int taps=0;
    for (int dt:{4,8,16,25,33,50,67})for(int gap:{45,70,95,115,160,179})for(int cancel=0;cancel<12;cancel++){
        sequence(dt,gap,cancel);taps++;
    }
    for (int wait:{10,40,120,350,490,500,630})for(int abort=0;abort<5;abort++)clutch(wait,abort);
    for(bool up:{false,true}){neutral(up);burst(up);}
    shiftGate();
    for (int dt : {4, 8, 16, 25, 33, 50, 67}) {
        for (int cancel = 0; cancel < 14; ++cancel) liftSequence(dt, cancel);
        liftRelease(dt);
    }
    Button button;
    bool hide=false;
    assert(!button.update(true,2000,true,hide,shiftRole(true,Drive,true,6.45f)));
    assert(!button.update(false,2130,true,hide,shiftRole(true,Drive,true,5.94f)));
    assert(!button.update(true,2200,true,hide,shiftRole(true,Drive,true,5.94f)));
    assert(button.update(false,2320,true,hide,shiftRole(true,Drive,true,5.1f)));
    std::printf("PASS: %d paddle buffer cases, 35 launches, neutral, burst cancellation and shift spacing\n",taps);
}
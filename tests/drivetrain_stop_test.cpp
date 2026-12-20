#ifdef OLD
#include "../../Kerosene-Drivetrain-Experimental02/src/drivetrain_trial_logic.h"
using namespace drive::trial;
#else
#include "../src/drivetrain_tuning_logic.h"
using namespace drive::tuning;
#endif
#include <cassert>
#include <cstdio>
using namespace drive;
int runs = 0, stops = 0, reverse = 0, launchCount = 0;
float error = 0;
static void stopping(int ms, bool km, float a, int offset) {
    Tune t;
    t.brake = true;
    t.burble = true;
    Meter m;
    Input x;
    Options o;
    o.mode = o.pedals = o.fast = 1;
    Box b;
    float threshold = km ? 100 / 3.6f : 60 * .44704f;
    const float expected = threshold * threshold / (2 * a);
    x.time = 400;
    x.brake = 1;
    x.forward = x.speed = threshold + 1;
    b.start(o, x);
    float captured = 0;
    ++runs;
    for (int tick = -ms; tick <= int(1000 * (threshold + 1.5) / a) + 1200; tick += ms) {
        float v = threshold + 1.5f - a * ((tick + offset) * .001f);
        x.forward = std::max(-7.f, v);
        x.speed = std::abs(x.forward);
        x.time += ms;
        auto y = b.tick(o, x);
        m.sample(t, x, y, b.gear, {x.forward, 0, 1, 0, true}, uint32_t(x.time), km);
        if (m.recent.braking > 0) {
            if (!captured) captured = m.recent.braking;
            assert(m.recent.braking == captured && m.best.braking == captured && !m.braking);
        }
        if (b.gear < 0) x.current = x.target = -1;
    }
    if (b.gear < 0) ++reverse;
    if (captured > 0) {
        ++stops;
        error = std::max(error, std::abs(captured - expected));
        assert(m.recent.braking == captured && !m.braking);
    }
#ifndef OLD
    if (!(captured > 0 && std::abs(captured - expected) < .025f))
        fprintf(stderr, "bad dt=%d km=%d a=%f offset=%d captured=%f expected=%f\n", ms, km, a, offset, captured,
                expected);
    assert(captured > 0 && std::abs(captured - expected) < .025f);
    // A second interrupted run must leave the result intact.
    x.time += 400;
    x.brake = 1;
    for (float v : {threshold + 1, threshold - .1f, threshold - 1, threshold - 2}) {
        x.time += ms;
        x.speed = x.forward = v;
        if (v < threshold - .5f) x.brake = 0;
        m.sample(t, x, {}, 2, {v, 0, 1, 0, true}, uint32_t(x.time), km);
    }
    assert(!m.braking && m.recent.braking == captured && m.best.braking == captured);
#endif
}
#ifndef OLD
static void staging(int ms, bool launchPops, bool burble, int style, int point) {
    Options o;
    o.mode = 1;
    o.enabled = o.fast = o.pedals = o.launch = true;
    o.launchPops = launchPops;
    o.launchRpm = 3750;
    o.launchMs = 150;
    o.dip = 200;
    o.launchRelease = 2;
    o.releasePops = 3;
    o.firstShiftPops = 4;
    o.up.on = true;
    Tune t;
    t.burble = burble;
    t.style = style;
    t.shiftPct = point;
    t.paddles = t.guard = t.brake = true;
    Input x;
    x.time = 1500;
    x.hand = true;
    x.gas = 1;
    x.speed = x.forward = 0;
    Box a, b;
    a.start(o, x);
    b.start(o, x);
    SelectorControl selector;
    Sound v;
    Rhythm baseline, live;
    Ratios r{{0, 4.f, 2.8f, 2.f, 1.5f, 1.2f, 1.f}};
    int hits = 0;
    for (int dt = 0; dt < 3500; dt += ms) {
        x.time += ms;
        auto y = a.tick(o, x);
        auto z = selector.tick(b, o, t, x, r, false);
        bool original = baseline.shouldPop(o, x, a.gear, y, false);
        bool pop = live.shouldPop(o, x, b.gear, z, false);
        v.tick(t, x, z, b.gear, false, pop, false, false, false);
        assert(y.stage && z.stage && z.rev == y.rev && original == pop && z.pulse == y.pulse && !v.shot && !v.preview && !v.end && z.overrideGas == y.overrideGas);
        if (pop) hits++;
    }
    if (launchPops)
        assert(hits >= 12);
    else
        assert(!hits);
    x.hand = false;
    x.time += ms;
    int releases = 0;
    for (int dt = 0; dt < 800; dt += ms) {
        x.time += ms;
        auto y = a.tick(o, x);
        auto z = selector.tick(b, o, t, x, r, false);
        if (!dt) assert(z.launched && z.assisting);
        const bool orig = baseline.shouldPop(o, x, a.gear, y, false);
        const bool pop = live.shouldPop(o, x, b.gear, z, false);
        assert(orig == pop);
        releases += pop;
    }
    assert(releases == (launchPops ? 3 : 0));
    ++launchCount;
}
#endif
int main() {
    for (int ms : {4, 8, 11, 16, 22, 33, 50, 67}) {
        for (int offset = 0; offset < ms; offset++) {
            for (bool km : {true, false})
                for (float a : {4.f, 7.f, 9.f, 12.f, 16.f, 22.f, 32.f}) stopping(ms, km, a, offset);
        }
#ifndef OLD
        for (bool pop : {true, false})
            for (bool burble : {true, false})
                for (int style = 0; style < 6; style++)
                    for (int point : {0, 45, 95}) staging(ms, pop, burble, style, point);
#endif
    }
    printf("Braking results held after crossing zero %d/%d, reverse selected %d, max distance error %.4f m, launch "
           "cases %d\n",
           stops, runs, reverse, error, launchCount);
}

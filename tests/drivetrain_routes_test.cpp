#include "../src/drivetrain_routes.h"
#include "../src/drivetrain_logic.h"
#include <cassert>
#include <cstdio>
using namespace drive;
static void checkAudio() {
    using namespace drive::exhaust;
    constexpr uint32_t all = (1u << count) - 1;
    auto mock = [](uint32_t slot) -> uint32_t {
        for (const auto& r : routes) {
            if (r.source == slot) return r.sourceHash;
            if (r.pair == slot) return r.pairHash;
            if (r.pair + 1 == slot) return r.sharpHash;
            if (r.pair + 2 == slot) return r.bassHash;
        }
        return 0;
    };
    assert(count == 19 && verified(mock) == all);
    assert(match(0x001fffff001230f9ull, all)->pair == 0x12326au);
    assert(match(0x001fffff001232b2ull, all)->pair == 0x12340du);
    assert(!match(0, all) && !match(voiceId(0x1230ffu), all));
    for (unsigned i = 0; i < count; ++i) {
        const auto& r = routes[i];
        assert(match(voiceId(r.source), all) == &r);
        assert(!match(voiceId(r.pair), all) && !match(voiceId(r.pair+1), all));
        assert(!match(r.source, all) && !match(voiceId(r.source), 0));
        for (auto wrong : {r.source, r.pair, r.pair+1, r.pair+2}) {
            auto valid = verified([&](uint32_t id){ return id == wrong ? 0u : mock(id); });
            assert(valid == (all ^ (1u << i)));
            assert(!match(voiceId(r.source), valid));
        }
    }
}
int main() {
    checkAudio();
    unsigned n = 0;
    for (int top = 3; top <= 10; ++top)
    for (int start = 1; start+2 <= top; ++start)
    for (unsigned step : {4u, 8u, 16u, 25u, 33u, 50u, 67u, 83u, 100u, 120u})
    for (int scenario = 0; scenario < 4; ++scenario) {
        Options c;
        c.fast = true;
        Input f;
        f.top = top; f.speed = f.forward = 22; f.gas = 1; f.rpm = 6980;
        f.current = f.target = start; f.time = 1000;
        Box box;
        assert(!box.tick(c,f).force);
        f.time += step;
        f.current = scenario == 2 ? start + 2 : start;
        f.target = scenario == 0 ? start+1 : start+2;
        auto out = box.tick(c, f);
        assert(out.force == start + 1 && box.gear == start+1);
        const Ms shifted = f.time;
        for (f.time += step; f.time-shifted < 140; f.time += step) {
            f.current = scenario == 1 ? start + 2 : start+1;
            f.target = scenario == 3 ? start : start+2;
            out = box.tick(c, f);
            assert(out.force == start+1 && box.gear == start+1);
            assert(!out.overrideGas && !out.overrideBrake && !out.disengage);
        }
        f.current = f.target = start+1;
        assert(!box.tick(c, f).force);
        f.time += step; f.target = start+2;
        assert(box.tick(c, f).force == start+2);
        // Kickdown after the upshift has settled, with no intermediate gear.
        f.time += 155; f.current = start+2; f.target = start;
        assert(box.tick(c,f).force == start);
        ++n;
    }
    for (int exit = 0; exit < 10; ++exit) {
        Options c; c.fast = true;
        Input f;
        f.speed = f.forward = 30; f.gas = 1; f.rpm = 6950;
        f.current = 2; f.target = 3; f.time = 1000;
        Box b;
        assert(b.tick(c,f).force == 3);
        f.current = 3; f.target = 4; f.time += 20;
        switch (exit) {
            case 0: f.gas = .4f; break;
            case 1: f.gas = 0; break;
            case 2: f.hand = true; break;
            case 3: f.brake = .6f; break;
            case 4: c.fast = false; break;
            case 5: f.side = 33; break;
            case 6: f.neutral = true; break;
            case 7: c.mode = 0; break;
            case 8: f.time = 800; break;
            case 9: f.time += 220; break;
        }
        auto out = b.tick(c, f);
        if (exit <= 7) assert(!b.drivenGear);
        if (exit == 0 || exit >= 8) assert(out.force == 4);
        if (exit == 5) assert(out.nativeDrive);
        if (exit == 6) assert(out.neutral && out.disengage);
    }
    std::printf("PASS: %u fast shift sequences, 10 interruptions, 19 routes and 76 invalid layer checks\n", n);
}

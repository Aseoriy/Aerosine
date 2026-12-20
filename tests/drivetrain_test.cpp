#include "../src/drivetrain_logic.h"
#include <iostream>
#include <cstdlib>
using namespace drive;
int checks = 0;
#define TEST(x)                                                                                                                  \
    do {                                                                                                                         \
        ++checks;                                                                                                                \
        if (!(x)) {                                                                                                              \
            std::cerr << "Failed at " << __LINE__ << ": " #x "\n";                                                               \
            std::exit(1);                                                                                                        \
        }                                                                                                                        \
    } while (0)
int main() {
    // At road speed N must not pin the old gear, even with full throttle
    // and an incomplete shift. Preserve the actual brake request.
    for (int automatic : {0, 1}) for (int gear = 1; gear <= 8; ++gear)
        for (int step : {8, 16, 25, 33, 50, 80}) for (int speed : {0, 8, 25, 50}) {
            Options opt;
            opt.mode = automatic;
            opt.fast = opt.pedals = opt.limitPops = opt.launch = opt.cut = true;
            Input x;
            x.time = 1000;
            x.top = 8;
            x.current = x.target = gear;
            x.speed = x.forward = float(speed);
            x.gas = 1.f;
            x.rpm = 3500;
            Box box;
            box.tick(opt, x);
            x.time += 100;
            x.neutral = true;
            for (int n = 0; n < 100; ++n) {
                x.time += step;
                x.brake = n > 90 ? .625f : 0.f;
                const Command cmd = box.tick(opt, x);
                TEST(!box.gear && cmd.neutral && cmd.disengage && !cmd.stage && !cmd.stall && !cmd.nativeDrive);
                TEST(cmd.overrideGas && cmd.gas == 0.f && cmd.overrideBrake && cmd.brake == x.brake);
                TEST(!cmd.force && cmd.lo == 1 && cmd.hi == x.top);
                TEST(cmd.rev >= x.idle && cmd.rev <= x.redline);
                TEST(std::abs(neutralPitch(x,cmd) - (cmd.rev-x.idle)/(x.redline-x.idle)) < .00001f);
                if (n >= 60) TEST(cmd.rev == x.redline && neutralPitch(x,cmd) == 1.f);
                x.neutral = false;
            }
            x.shift = 1;
            x.hand = false;
            x.brake = 0;
            x.time += 100;
            const auto back = box.tick(opt,x);
            TEST(!back.neutral && !back.disengage && !back.nativeDrive && !back.overrideGas);
            TEST(back.rev < 0 && !box.biteUntil);
        }
    {
        Options opt;
        opt.mode = 0;
        opt.cut = true;
        Input x;
        x.time = 5000; x.gas = 1; x.speed = 20;
        Box box;
        box.tick(opt,x);
        x.shift = 1; x.time += 100;
        TEST(box.tick(opt,x).disengage && box.cutUntil > x.time);
        x.neutral = true; x.shift = 0; x.time += 10;
        TEST(box.tick(opt,x).neutral && !box.cutUntil);
        opt.mode = 1;
        x.neutral = false; x.shift = -1; x.time += 100;
        TEST(box.tick(opt,x).neutral && box.selector == Neutral);
        x.speed = 0; x.time += 100;
        TEST(!box.tick(opt,x).neutral && box.selector == Reverse);
        x.time += 100;
        TEST(!box.tick(opt,x).neutral && box.selector == Park);
    }
    {
        // A rolling engine can run at a different speed than the virtual
        // engine in N. The HUD, audio and limiter must use the same source.
        Options opt;
        opt.limitPops = true;
        Rhythm audio;
        Input x;
        x.idle = 1000; x.redline = 7300; x.gas = 1.f;
        x.rpm = x.redline; x.time = 1000;
        Command out;
        out.neutral = true;
        out.rev = x.idle;
        TEST(neutralPitch(x,out)==0.f && !audio.shouldPop(opt,x,0,out,false));
        out.rev = 4150;
        TEST(neutralPitch(x,out)==.5f);
        x.rpm = x.idle;
        out.rev = 7300;
        TEST(neutralPitch(x,out)==1.f && audio.shouldPop(opt,x,0,out,false));
        out.neutral = false;
        TEST(neutralPitch(x,out)<0.f);
        out.neutral = true;
        x.redline = x.idle;
        TEST(neutralPitch(x,out)<0.f);
    }
    // A held accelerator must not be replaced by a series of zero-value pedal
    // writes just because the wheels spin. Cover both gearbox modes and low FPS.
    for (int step : {8, 16, 25, 33, 50, 80}) {
        for (int automatic : {0, 1}) {
            Options opt;
            opt.mode = automatic;
            opt.launch = opt.limitPops = opt.limiter = opt.pedals = opt.fast = true;
            Input wheel;
            wheel.time = 1000;
            wheel.speed = wheel.forward = 5.f;
            wheel.gas = 1.f;
            Box run;
            Rhythm sound;
            int pops = 0;
            for (int n = 0; n < 180; ++n) {
                wheel.time += step;
                wheel.rpm = wheel.redline + (n % 3 - 1) * 90.f;
                const Command out = run.tick(opt, wheel);
                TEST(!out.overrideGas && !out.overrideBrake && !out.disengage && !out.nativeDrive);
                TEST(out.rev == (wheel.rpm > wheel.redline ? wheel.redline : -1.f));
                if (sound.shouldPop(opt, wheel, run.gear, out, false)) ++pops;
            }
            TEST(pops > 1);
            opt.limiter = false;
            TEST(run.tick(opt, wheel).rev < 0);
        }
    }
    {
        Options opt;
        opt.launch = opt.pedals = opt.fast = true;
        Input x;
        x.time = 5000; x.speed = 8; x.gas = 1;
        x.forward = 7.9f; x.side = .1f;
        x.target = 2;
        Box run;
        TEST(run.tick(opt,x).force == 2);
        x.time += 25; x.forward = 1.f; x.side = 7.9f;
        auto y = run.tick(opt, x);
        TEST(y.nativeDrive && !y.force && !y.overrideGas && !y.overrideBrake);
        x.time += 25; x.forward = -2; x.target = x.current = -1;
        y = run.tick(opt, x);
        TEST(y.nativeDrive && run.selector == Drive && !y.overrideGas && !y.overrideBrake);
        // Same roll after a fresh vehicle sample, with native R and full R2.
        run.start(opt, x);
        y = run.tick(opt, x);
        TEST(y.nativeDrive && run.selector == Drive && !y.overrideGas && !y.overrideBrake);
        x.current = x.target = 1;
        x.side = x.speed = x.forward = 0;
        x.time += 120; x.hand = true;
        y = run.tick(opt, x);
        TEST(y.nativeDrive && !y.stage && !y.overrideGas);
        x.time += 140; x.hand = false;
        y = run.tick(opt, x);
        TEST(!y.nativeDrive && !y.overrideGas);
        x.speed = x.forward = 5; x.target = 2;
        TEST(run.tick(opt, x).force == 2);
        // An intentional L2 reverse still treats R2 as a brake until a stop.
        x.speed = x.forward = 0; x.target = 1; x.gas = 0; x.brake = 1; x.time += 100;
        TEST(run.tick(opt, x).gas == -1 && run.selector == Reverse);
        x.speed = 5; x.forward = -5; x.current = -1; x.gas = 1; x.brake = 0; x.time += 100;
        y = run.tick(opt, x);
        TEST(!y.nativeDrive && run.selector == Reverse && y.brake == 1);
        x.speed = x.forward = 0; x.time += 100;
        TEST(run.tick(opt, x).lo == 1 && run.selector == Drive);
        x.current = x.target = 1; x.hand = true; x.time += 100;
        y = run.tick(opt, x);
        TEST(y.stage && y.disengage && y.overrideGas && y.gas == 0);
        x.hand = false; x.speed = 6; x.forward = -2; x.side = 5; x.time += 100;
        x.customRatio = true;
        TEST(!run.tick(opt, x).nativeDrive);
        x.customRatio = false; opt.mode = 0;
        y = run.tick(opt,x);
        TEST(!y.nativeDrive && y.ownRange && y.lo == 1 && y.hi == 1 && !y.force && !y.overrideGas);
    }
    // Hold the handbrake and R2 while backing up. Brake to a stop, then
    // stage in first without requiring a handbrake release or a second tap.
    for (bool fast : {false, true}) for (bool fresh : {false, true}) {
        Options o;
        o.fast = fast;
        o.pedals = o.launch = o.launchPops = true;
        Input p;
        p.time = 1000;
        p.current = p.target = -1;
        p.speed = 3.f;
        p.forward = -p.speed;
        Box b;
        if (!fresh) TEST(b.tick(o, p).force == -1);
        p.hand = true;
        p.gas = 1.f;
        for (float v : {2.7f, .52f, .3f, .11f}) {
            p.speed = v;
            p.forward = -v;
            p.time += 100;
            const auto q = b.tick(o, p);
            TEST(b.selector == Reverse && !q.stage && q.brake == 1.f && q.gas == 0.f);
        }
        p.speed = .08f;
        p.forward = -.08f;
        p.time += 50;
        auto q = b.tick(o, p);
        TEST(b.selector == Drive && b.gear == 1 && q.force == 1 && q.stage && q.disengage);
        TEST(q.overrideGas && q.gas == 0.f && q.overrideBrake && q.brake == 0.f);
        p.speed = p.forward = 0;
        p.current = p.target = 1;
        p.time += 500;
        q = b.tick(o, p);
        TEST(q.stage && q.pulse && q.rev <= o.launchRpm && q.rev >= o.launchRpm - o.dip);
        p.hand = false;
        p.time += 20;
        q = b.tick(o, p);
        TEST(b.selector == Drive && !q.stage && !q.disengage && !q.overrideGas && !q.overrideBrake);
    }
    // The handbrake still prevents ordinary pedal changes. Explicit
    // selections and a conflicting brake input take precedence.
    for (int variant = 0; variant < 9; ++variant) {
        Options o;
        o.pedals = variant != 0;
        o.launch = variant != 1;
        o.mode = variant == 2 ? 0 : 1;
        Input p;
        p.time = 1000;
        p.current = p.target = variant == 8 ? 1 : -1;
        p.speed = 3.f;
        Box b;
        b.tick(o, p);
        p.speed = 0.f;
        p.gas = variant == 8 ? 0.f : variant == 3 ? .84f : 1.f;
        p.brake = variant == 8 ? 1.f : variant == 4 ? .1f : 0.f;
        p.hand = true;
        p.neutral = variant == 5;
        p.shift = variant == 6 ? -1 : variant == 7 ? 1 : 0;
        const int expected = variant == 8 ? Drive : variant == 6 ? Park :
                             (variant == 5 || variant == 7) ? Neutral : Reverse;
        for (int i = 0; i < 10; ++i) {
            p.time += 100;
            const auto q = b.tick(o, p);
            TEST(!q.stage && b.selector == expected);
            p.neutral = false;
            p.shift = 0;
        }
    }
    // A burnout must start in D regardless of trigger order. Once in D,
    // pass both pedals through and leave the clutch and launch control alone.
    for (int lead : {-70, 0, 15, 70, 200}) for (bool fast : {false, true}) {
        Options o;
        o.fast = fast;
        o.launch = o.pedals = true;
        Input p;
        p.time = 1000;
        Box b;
        b.tick(o, p);
        p.time += 16;
        p.gas = lead < 0 ? 1.f : 0.f;
        p.brake = lead > 0 ? 1.f : 0.f;
        b.tick(o, p);
        TEST(b.selector == (lead > 0 ? Reverse : Drive));
        p.current = p.target = b.gear;
        p.time += std::abs(lead);
        p.gas = p.brake = 1.f;
        for (int i = 0; i < 10; ++i) {
            const auto q = b.tick(o, p);
            TEST(b.selector == Drive && b.gear == 1 && q.lo == 1 && !q.nativeDrive);
            TEST(!q.stage && !q.disengage && !q.overrideGas && !q.overrideBrake);
            TEST(q.force == (i == 0 && lead > 0 ? 1 : 0));
            p.time += 16;
            p.current = p.target = 1;
            p.speed = .05f;
        }
        p.brake = 0;
        TEST(!b.tick(o, p).overrideGas && b.selector == Drive);
    }
    // A rolling R must brake first. Partial overlap, the handbrake,
    // and manual gear selection do not request an automatic burnout.
    for (int variant = 0; variant < 7; ++variant) {
        Options o;
        o.mode = variant == 1 ? 0 : 1;
        o.pedals = variant != 2;
        Input p;
        p.time = 1000;
        p.speed = 3.f;
        p.current = p.target = -1;
        Box b;
        b.tick(o, p);
        p.hand = variant == 3;
        p.gas = variant == 4 ? .35f : 1.f;
        p.brake = variant == 5 ? .35f : 1.f;
        p.neutral = variant == 6;
        for (float v : {2.f, .45f, .11f, .05f}) {
            p.speed = v;
            p.forward = -v;
            p.time += 100;
            const auto q = b.tick(o, p);
            if (variant == 6)
                TEST(q.neutral && b.selector == Neutral);
            else if (variant != 0)
                TEST(b.selector == Reverse && q.force == -1);
            else if (v > .10f)
                TEST(q.force == -1 && q.overrideGas && q.gas == 0 && q.overrideBrake && q.brake == 1);
            else
                TEST(b.selector == Drive && q.force == 1 && !q.disengage && !q.overrideGas && !q.overrideBrake);
            p.neutral = false;
        }
    }
    // Slow parking, trigger overlap, low sample rates and directional changes.
    for (int dir : {-1,1}) for (int dt : {8,16,25,33,50,100,150}) {
        for (float v : {0.f, .45f, .52f, .65f, -.80f}) {
            Options o;
            o.pedals = o.fast = true;
            Input p;
            p.time = 1000;
            p.current = p.target = dir;
            p.speed = 4;
            p.forward = 4.f * dir;
            Box b;
            b.tick(o, p);
            p.gas = dir < 0 ? 1.f : .07f;
            p.brake = dir < 0 ? .07f : 1.f;
            p.forward = float(dir) * v;
            p.speed = std::abs(v);
            p.hand = true;
            p.time += dt;
            b.tick(o,p);
            const int from = dir > 0 ? Drive : Reverse;
            TEST(b.selector == from);
            p.hand = false;
            for (int elapsed = 0; elapsed < 600; elapsed += dt) {
                p.time += dt;
                const Command q = b.tick(o, p);
                if (p.speed > .45f && elapsed < 220) {
                    TEST(b.selector == from);
                    continue;
                }
                TEST(b.selector == (dir < 0 ? Drive : Reverse));
                TEST(!q.neutral && !q.nativeDrive && !q.stage);
                if (dir > 0) TEST(q.force == -1 && q.gas == -1.f && q.brake == 0.f);
                else TEST(q.force >= 0 && !q.overrideGas && !q.overrideBrake);
                p.current = p.target = -dir;
            }
        }
        // Never reverse on normal rolling, drifting, conflicting inputs,
        // missing reverse gear or an explicit neutral selection.
        for(int variant = 0; variant < 7; ++variant) {
            Options o;
            o.pedals = variant != 5;
            Input p;
            p.time = 5000; p.current = p.target = dir;
            p.speed = 10; p.forward = 10.f*dir;
            Box b;
            b.tick(o,p);
            p.forward = (.55f + (variant == 0 ? .2f : 0.f)) * dir;
            p.side = variant == 1 ? .4f : 0.f;
            p.speed = std::hypot(p.forward,p.side);
            p.brake = dir > 0 ? 1.f : (variant == 2 ? .22f : 0.f);
            p.gas = dir < 0 ? 1.f : (variant == 2 ? .22f : 0.f);
            p.hasR = variant != 3;
            p.hand = variant == 4;
            p.neutral = variant == 6;
            for(int elapsed = 0; elapsed < 900; elapsed += dt) {
                p.time += dt;
                b.tick(o,p);
                p.neutral = false;
                TEST(b.selector != (dir > 0 ? Reverse : Drive));
                if (variant == 6) TEST(b.selector == Neutral);
            }
        }
    }
    Button a, b;
    bool ma, mb;
    TEST(!a.update(false, 99, true, ma) && ma);
    TEST(!a.update(true, 100, true, ma) && ma);
    TEST(a.update(false, 399, true, ma) && ma);
    TEST(!a.update(true, 500, true, ma) && ma);
    TEST(!a.update(true, 799, true, ma) && ma);
    TEST(!a.update(true, 800, true, ma) && !ma);
    TEST(!b.update(true, 805, true, mb) && mb && !ma);
    TEST(!a.update(true, 890, true, ma) && !ma);
    TEST(b.update(false, 899, true, mb) && mb);
    TEST(!a.update(false, 901, true, ma));
    TEST(!a.update(false, 922, true, ma) && ma);
    TEST(!a.update(true, 990, false, ma) && !ma);
    TEST(!a.update(true, 1050, true, ma) && !ma);
    TEST(!a.update(false, 1080, true, ma));
    TEST(!a.update(true, 1100, true, ma) && ma);
    TEST(!a.update(false, 1400, true, ma));
    // A carjacking can start during a shift tap. The press belongs to
    // the game from that point, even when held beyond the last event.
    {
        PadPriority prompt;
        Button square;
        bool mask = false;
        auto press = [&](Ms time, bool targeted, bool down) {
            return square.update(down, time, !prompt.update(time, targeted), mask);
        };
        TEST(!press(1000, false, true) && mask);
        TEST(!press(1020, true, false) && !mask);
        for (Ms i = 0; i < 12; ++i) {
            TEST(!press(1050 + 80 * i, true, true) && !mask);
            TEST(!press(1090 + 80 * i, false, false) && !mask);
        }
        TEST(!press(2229, false, true) && !mask);
        TEST(!press(2230, false, true) && !mask);
        TEST(!press(2260, false, false) && !mask);
        TEST(!press(2300, false, true) && mask);
        TEST(press(2360, false, false) && mask);
        TEST(prompt.update(2400, true));
        TEST(!prompt.update(10, false));
    }
    // Repeat Circle in D, both during an SMS and with no phone task.
    // A missed phone signal must not clamp the box on a fast road.
    for (int step : {4, 8, 16, 22, 33, 50, 67}) {
        for (int duration : {65, 110, 180, 280, 300, 360, 750}) {
            for (int pattern = 0; pattern < 4; ++pattern) {
                for (int gear : {1, 2, 4, 6}) {
                    for (int fast = 0; fast < 2; ++fast) {
                        Options opt;
                        opt.mode = 1;
                        opt.pedals = true;
                        opt.fast = fast != 0;
                        Input x;
                        x.time = 1000;
                        x.speed = x.forward = gear == 1 ? 0.f : 39.f;
                        x.current = x.target = gear;
                        x.rpm = 3800;
                        x.gas = .45f;
                        Box automatic;
                        automatic.start(opt, x);
                        Button circle;
                        PadPriority phone;
                        for (int n = 0; n < 3; ++n) {
                            for (int dt = 0; dt < duration + 160; dt += step) {
                                x.time += step;
                                const bool task = pattern == 1 || (pattern == 2 && dt < 80) ||
                                                  (pattern == 3 && dt >= step && dt < duration + step);
                                bool hide = false;
                                const bool tap = circle.update(dt < duration, x.time, !phone.update(x.time, task), hide);
                                if (task || phone.active) TEST(!tap && !hide);
                                if (dt >= 300 && dt < duration) TEST(!hide);
                                x.padShift = tap;
                                x.shift = tap ? 1 : 0;
                                auto y = automatic.tick(opt, x);
                                TEST(automatic.selector == Drive && y.hi == x.top && !y.disengage);
                                TEST(!y.force || y.force == gear);
                            }
                        }
                        x.time += 75;
                        x.shift = 0;
                        x.padShift = false;
                        x.gas = 0;
                        x.brake = 1;
                        x.current = x.target = 1;
                        x.forward = x.speed = 0;
                        const auto rev = automatic.tick(opt, x);
                        TEST(automatic.selector == Reverse && rev.force == -1);
                    }
                }
            }
        }
    }
    {
        Input r;
        r.time = 1000;
        r.padShift = true;
        r.shift = 1;
        Options o;
        o.start = 0;
        Box a;
        a.start(o, r);
        a.tick(o, r);
        TEST(a.selector == Drive); // a tap still exits neutral
        r.time += 100;
        a.tick(o, r);
        TEST(a.selector == Drive);
        r.time += 100;
        r.padShift = false;
        TEST(a.tick(o, r).hi == 2 && a.selector == Second);
        r.time += 100;
        TEST(a.tick(o, r).hi == 1 && a.selector == First);
        r.time += 100;
        r.padShift = true;
        o.mode = 0;
        o.start = 1;
        o.cut = false;
        a.start(o, r);
        TEST(a.tick(o, r).force == 2 && a.gear == 2);
    }
    Box box;
    Options cfg;
    Input x;
    x.time = 400;
    x.speed = 140 / 3.6f;
    x.current = 5;
    x.target = 6;
    x.rpm = 4000;
    TEST(cfg.coast);
    TEST(cfg.preset == 0);
    box.start(cfg, x);
    for (int i = 0; i < 200; ++i) {
        x.time += 20;
        x.target = (i % 2) ? 6 : 4;
        auto y = box.tick(cfg, x);
        TEST(y.lo == 5 && y.hi == 5 && y.force == 0);
    }
    x.rpm = 6800;
    auto overrun = box.tick(cfg, x);
    TEST(overrun.hi == 6 && overrun.lo == 5);
    x.rpm = 1800;
    x.gas = .8f;
    x.target = 6;
    auto stock = box.tick(cfg, x);
    TEST(stock.lo == 1 && stock.hi == 6 && stock.force == 0);
    cfg.fast = true;
    TEST(box.tick(cfg, x).force == 6);
    x.current = 6;
    x.target = 6;
    x.gas = 0;
    x.brake = .5f;
    TEST(box.tick(cfg, x).lo == 1);
    TEST(box.selector == Drive);
    x.speed = 0;
    x.current = x.target = 1;
    TEST(box.tick(cfg, x).force == 0 && box.selector == Drive);
    cfg.pedals = true;
    auto r = box.tick(cfg, x);
    TEST(r.force == -1 && r.overrideGas && r.gas == -.5f && r.brake == 0);
    x.brake = 0;
    x.gas = .5f;
    TEST(box.tick(cfg, x).lo == 1 && box.selector == Drive);
    x.speed = 15;
    x.shift = -1;
    x.time += 100;
    box.tick(cfg, x);
    TEST(box.selector == Neutral);
    x.time += 100;
    box.tick(cfg, x);
    TEST(box.selector == Neutral);
    x.speed = 0;
    x.time += 100;
    x.hasR = false;
    box.tick(cfg, x);
    TEST(box.selector == Neutral);
    x.hasR = true;
    x.time += 100;
    cfg.pedals = false;
    TEST(box.tick(cfg, x).gas == -.5f && box.selector == Reverse);
    x.time += 100;
    TEST(box.tick(cfg, x).brake == 1 && box.selector == Park);
    x = {};
    cfg = {};
    cfg.mode = 0;
    cfg.manualClutch = cfg.stall = true;
    x.time = 1000;
    box.start(cfg, x);
    x.shift = 1;
    auto held = box.tick(cfg, x);
    TEST(!held.force && held.ownRange && held.lo == 1 && held.hi == 1);
    x.clutch = true;
    TEST(box.tick(cfg, x).force == 2);
    x.shift = 0;
    x.clutch = false;
    x.time += 100;
    TEST(!box.tick(cfg, x).stall);
    x.time += 400;
    TEST(box.tick(cfg, x).stall);
    x.neutral = true;
    TEST(!box.tick(cfg, x).stall && box.gear == 0);
    cfg = {};
    x = {};
    x.time = 1200;
    x.gas = 1;
    x.hand = true;
    cfg.launch = true;
    cfg.launchPops = true;
    cfg.launchRpm = 4500;
    cfg.launchMs = 40;
    cfg.dip = 200;
    box.start(cfg, x);
    auto stage = box.tick(cfg, x);
    TEST(stage.stage && !stage.pulse && stage.disengage && stage.gas == 0);
    x.time += 450;
    stage = box.tick(cfg, x);
    TEST(stage.stage && stage.pulse && stage.rev == 4500);
    Rhythm rhythm;
    TEST(rhythm.shouldPop(cfg, x, 1, stage, false));
    x.time += 12;
    stage = box.tick(cfg, x);
    TEST(stage.rev == 4300 && !rhythm.shouldPop(cfg, x, 1, stage, false));
    x.time += 28;
    stage = box.tick(cfg, x);
    TEST(stage.rev == 4500 && rhythm.shouldPop(cfg, x, 1, stage, false));
    x.hand = false;
    x.time += 40;
    auto driveOff = box.tick(cfg, x);
    TEST(!driveOff.stage && !driveOff.disengage);
    cfg.up = {true, 2, 100, 0};
    cfg.down = {true, 1, 120, 1500};
    x.rpm = 3000;
    TEST(rhythm.shouldPop(cfg, x, 2, driveOff, false));
    x.time += 99;
    TEST(!rhythm.shouldPop(cfg, x, 2, driveOff, false));
    x.time++;
    TEST(rhythm.shouldPop(cfg, x, 2, driveOff, false));
    x.time += 30;
    TEST(rhythm.shouldPop(cfg, x, 1, driveOff, false));
    x.rpm = 900;
    x.time += 100;
    rhythm.shouldPop(cfg, x, 2, driveOff, false);
    TEST(!rhythm.shouldPop(cfg, x, 1, driveOff, false));
    // Separate signals still emit single, rate-limited events without an audio level.
    Rhythm limiter, neutral, engineBrake;
    cfg.limitPops = true;
    cfg.limitMs = 155;
    x.gas = 1.f;
    x.rpm = x.redline;
    TEST(limiter.shouldPop(cfg, x, 3, driveOff, false));
    x.time += 154;
    TEST(!limiter.shouldPop(cfg, x, 3, driveOff, false));
    ++x.time;
    TEST(limiter.shouldPop(cfg, x, 3, driveOff, false));
    cfg.limitPops = false;
    cfg.freePops = true;
    TEST(!neutral.shouldPop(cfg, x, 0, driveOff, false));
    x.gas = 0.f;
    x.time += 20;
    TEST(neutral.shouldPop(cfg, x, 0, driveOff, false));
    x.time += 120;
    TEST(!neutral.shouldPop(cfg, x, 0, driveOff, false));
    TEST(!cfg.jakeSound && !engineBrake.shouldPop(cfg, x, 2, driveOff, true));
    cfg.jakeSound = true;
    TEST(engineBrake.shouldPop(cfg, x, 2, driveOff, true));
    x.time += 20;
    TEST(!engineBrake.shouldPop(cfg, x, 2, driveOff, true));
    cfg.jakeSound = false;
    x.time += 500;
    TEST(!engineBrake.shouldPop(cfg, x, 2, driveOff, true));
    x.gas = 1.f; // The neutral lift-off scenario above ends at zero throttle.
    Exhaust fx;
    TEST(fx.sample(cfg, x, true) < 0);
    cfg.smoke = 1;
    cfg.density = 200;
    TEST(fx.sample(cfg, x, true) == 1.f && fx.sample(cfg, x, false) < 0);
    cfg.smoke = 2;
    x.rpm = 6000;
    x.time += 20;
    x.speed = 5;
    TEST(fx.sample(cfg, x, false) > 0);
    x.gas = 0;
    for (int i = 0; i < 60; ++i) {
        x.time += 20;
        fx.sample(cfg, x, false);
    }
    TEST(fx.level < .001f);
    x.gas = .25f;
    x.time += 200;
    TEST(fx.sample(cfg, x, false) == 0);
    x.gas = .9f;
    x.time += 20;
    TEST(fx.sample(cfg, x, false) > .1f && fx.level < .15f);
    x.time += 400;
    TEST(fx.sample(cfg, x, false) == 1.f);
    cfg.smoke = 0;
    TEST(fx.sample(cfg, x, false) < 0 && fx.level == 0);
    unsigned seed = 499;
    for (int i = 0; i < 60000; ++i) {
        auto next = [&](unsigned n) {
            seed = seed * 1664525u + 1013904223u;
            return (seed >> 8) % n;
        };
        x.time += 16 + next(25);
        if (i % 100 == 0) {
            cfg.mode = next(2);
            x.top = 1 + next(12);
            x.hasR = !!next(2);
            x.current = 1;
            box.start(cfg, x);
        }
        x.speed = next(4) ? next(1000) / 10.f : 0.f;
        x.rpm = 800.f + next(6300);
        x.shift = int(next(3)) - 1;
        x.hand = !next(10);
        x.gas = next(5) / 4.f;
        x.brake = !next(3) ? .5f : 0.f;
        x.neutral = !next(20);
        x.current = 1 + int(next(x.top));
        x.target = 1 + int(next(x.top));
        cfg.pedals = !!next(2);
        cfg.fast = !!next(2);
        cfg.coast = !!next(2);
        cfg.manualClutch = !!next(2);
        x.clutch = !next(6);
        auto y = box.tick(cfg, x);
        TEST(y.lo <= y.hi && y.hi <= x.top && (y.lo >= 1 || (x.hasR && y.lo == -1)));
        TEST(!y.force || (y.force >= y.lo && y.force <= y.hi));
        TEST(std::isfinite(y.rev) && y.rev >= -1 && y.rev <= x.redline);
        TEST(y.gas >= -1 && y.gas <= 1 && y.brake >= 0 && y.brake <= 1);
    }
    std::cout << checks << " checks passed, including 60000 mixed simulation steps.\n";
}

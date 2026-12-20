// Standalone driving rules. Deliberately independent of the UI, loader and game objects.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace drive {
using Ms = uint64_t;
struct Burst {
    bool on = false;
    int count = 1, interval = 100, minimum = 0;
};
struct Options {
    bool enabled = false, hud = false, passenger = false, fast = false, showGear = false, pedals = false, coast = true;
    bool manualClutch = false, armed = true, stall = false, cut = false, limiter = false, launch = false;
    bool launchTurbo = true;
    bool launchPops = false, freePops = false, limitPops = false, clean = false, rangeFree = false, jakeSound = false;
    int mode = 1, start = 1, units = 1, layout = 0, brake = 1, creep = 0, bite = 1, preset = 0, clutch = 0, keys = 0;
    int launchRpm = 3500, dip = 120, launchMs = 65, limitMs = 125;
    // Separate banks. A vehicle change never rewrites either set of values.
    int rpmMode = 0, launchPct = 60, dipPct = 3, upPct = 0, downPct = 0, burblePct = 70;
    int launchRelease = 0, releasePops = 0, firstShiftPops = 0;
    int times = 0, launchLight = 0, hudStyle = 0;
    // Keep the D-pad available for vehicle actions such as detaching trailers.
    int smoke = 0, density = 100, range = 0, rangePad = 0, splitPad = 0, modePad = 0, jake = 0, jakeLevel = 2;
    int asrMode = 0, asrSlip = 20, asrStrength = 85, asrRecovery = 550, asrLamp = 2;
    bool asrLaunch = true, wheelPanel = false;
    Burst up, down;
};
enum Selector { Park, Reverse, Neutral, Drive, Second, First };
inline const char* letter(int s) {
    constexpr const char* labels[] = {"P", "R", "N", "D", "2", "1"};
    return labels[std::clamp(s, 0, 5)];
}
// Keep button events with the game through short task gaps, including
// transitions between phone pages or from vehicle to grapple tasks.
struct PadPriority {
    Ms last = 0;
    bool active = false;
    bool update(Ms now, bool targeted) {
        if (targeted) {
            active = true;
            last = now;
        } else if (now < last || now - last >= 300) {
            active = false;
        }
        return active;
    }
};
// Taps are delivered on release. If their meaning changes mid-press,
// discard that tap instead of turning a downshift into a shift to N.
inline int shiftRole(bool automatic, int selector, bool paddles, float speed) {
    if (!automatic) return -1;
    return selector == Drive && paddles && speed > 6.f ? 6 : selector;
}
struct Button {
    int pressedRole = 0;
    bool down = false, passed = false, ignore = false;
    Ms since = 0;
    // The mask is normally armed before a press. Release the mask at the hold
    // boundary, not the next time a key goes down. A held key never shifts.
    bool update(bool pressed, Ms t, bool valid, bool& mask, int role = 0) {
        mask = false;
        if (!valid) {
            ignore = pressed;
            passed = down = false;
            return false;
        }
        if (ignore) {
            ignore = pressed;
            return false;
        }
        if (!down && pressed) {
            since = t;
            pressedRole = role;
            passed = false;
        }
        if (t < since) {
            *this = {};
            return false;
        }
        const bool held = (pressed || down) && t - since >= 300;
        if (held) passed = true;
        const bool tap = down && !pressed && !passed && pressedRole == role;
        mask = !passed;
        down = pressed;
        if (!down) passed = false;
        return tap;
    }
};
struct Input {
    Ms time = 0;
    float speed = 0, gas = 0, brake = 0, rpm = 900, idle = 800, redline = 7000;
    // Ground velocity projected on the car, in m/s. Speed alone cannot distinguish
    // normal driving from a spin. Never infer reverse intent from motion.
    float forward = 0, side = 0;
    bool customRatio = false;
    int current = 1, target = 1, top = 6, shift = 0;
    bool clutch = false, hand = false, neutral = false, hasR = true, armed = false;
    bool padShift = false;
    bool acceleratorHeld = false;
    bool sliding() const {
        return forward < -.40f || (std::abs(side) > 1.1f && std::abs(side) > .70f * std::abs(forward));
    }
};
// Read the current engine limit, including on bikes. Round once to whole RPM
// before applying the percentage, avoiding jitter from radians/sec conversion.
inline int rpmAt(float limit, int pct) {
    if (!(limit >= 1000.f && limit <= 25000.f)) return 0;
    return (int(limit + .5f) * std::clamp(pct, 0, 100) + 50) / 100;
}
inline float launchTarget(const Options& c, const Input& x) {
    const int rpm = c.rpmMode ? rpmAt(x.redline, c.launchPct) : c.launchRpm;
    return std::clamp(float(rpm), x.idle, x.redline);
}
inline float launchDrop(const Options& c, const Input& x, float target) {
    if (!c.rpmMode) return float(c.dip);
    return std::min(float(rpmAt(x.redline, c.dipPct)), std::max(0.f, target - x.idle));
}
inline int shiftMinimum(const Options& c, const Input& x, bool up) {
    return c.rpmMode ? rpmAt(x.redline, up ? c.upPct : c.downPct) : (up ? c.up : c.down).minimum;
}
// Both triggers can arrive via more than one pad provider. Treat a small
// resting value as released only when the other pedal is clearly pressed.
inline int pedalIntent(const Input& in) {
    if (in.brake >= .15f && in.gas <= .10f) return -1;
    if (in.gas >= .15f && in.brake <= .10f) return 1;
    return 0;
}
struct Command {
    int lo = 1, hi = 1, force = 0; // logical gears; force 0 means leave the native choice alone
    bool disengage = false, stage = false, pulse = false, stall = false;
    float rev = -1, gas = 0, brake = 0;
    bool overrideGas = false, overrideBrake = false;
    bool nativeDrive = false, neutral = false, ownRange = false;
    bool launched = false, assisting = false;
    int tractionMs = 0;
    bool escLimit = false;
    void throttle(float x) {
        gas = std::clamp(x, -1.f, 1.f);
        overrideGas = true;
    }
    void braking(float x) {
        brake = std::clamp(x, 0.f, 1.f);
        overrideBrake = true;
    }
};
// Match the engine mixer: 0 is idle, 1 is the redline. The negative
// sentinel leaves the audio snapshot entirely to the game outside N.
inline float neutralPitch(const Input& in, const Command& out) {
    if (!out.neutral || !std::isfinite(out.rev) || out.rev < 0.f ||
        !std::isfinite(in.idle) || !std::isfinite(in.redline) || in.redline <= in.idle)
        return -1.f;
    return std::clamp((out.rev - in.idle) / (in.redline - in.idle), 0.f, 1.f);
}
inline constexpr float launchThrottle = .85f;
// A release is armed only by a completed staging ramp. A gear change, a
// pedal lift or an interruption ends it permanently for that launch.
struct LaunchRelease {
    bool ready = false, active = false;
    Ms start = 0, clutchUntil = 0;
    float target = 0;
    void update(const Options& c, const Input& in, int gear, Command& out) {
        if (out.stage) {
            active = false;
            clutchUntil = 0;
            ready = out.pulse;
            target = launchTarget(c, in);
            return;
        }
        if (!ready && !active) return;
        if (!c.launch || in.hand || in.gas < launchThrottle || in.brake >= .10f || in.shift || gear != 1 ||
            in.current != 1 || (c.mode && in.target != 1) || out.nativeDrive || out.stall ||
            in.customRatio || in.sliding() || (ready && in.speed > 1.5f) ||
            (clutchUntil && in.time > clutchUntil)) {
            *this = {};
            return;
        }
        // Releasing the handbrake slightly before the clutch is normal.
        // Do not start the timer or apply torque until the clutch actually closes.
        if (ready && !c.mode && in.clutch && out.disengage) {
            if (!clutchUntil) clutchUntil = in.time + 500;
            return;
        }
        if (out.disengage) {
            *this = {};
            return;
        }
        const bool armed = ready;
        clutchUntil = 0;
        ready = false;
        if (armed) {
            out.launched = true;
            start = in.time;
        }
        if (!c.launchRelease) {
            active = false;
            return;
        }
        const bool hard = c.launchRelease == 2;
        const float hold = hard ? 440.f : 180.f;
        const float fade = hard ? 460.f : 320.f;
        const float speedLimit = hard ? 15.f : 11.f;
        const float t = std::max((float(in.time - start) - hold) / fade,
                                 (in.speed - .65f * speedLimit) / (.35f * speedLimit));
        if (t >= 1.f) {
            active = false;
            return;
        }
        active = out.assisting = true;
        // Hand the actual trigger back once, replacing the zero used while staged.
        // Do not keep writing pedals, restrain climbing revs or force the first gear.
        if (armed) out.throttle(in.gas);
        const float u = std::max(0.f, t);
        const float peak = std::min(target * (hard ? 1.f : .94f), in.redline * .95f);
        const float floor = peak - (peak - in.idle) * u * u * (3.f - 2.f * u);
        if (in.rpm < floor) out.rev = std::max(out.rev, floor);
    }
};
struct Box {
    LaunchRelease release;
    int drivenGear = 0, coastingNext = 0, lightGear = 0;
    Ms lightUntil = 0;
    Ms settleUntil = 0;
    int selector = Drive, gear = 1, previous = 1, mode = -1, held = 0;
    Ms slideUntil = 0, creepSince = 0;
    int creepDirection = 0;
    bool acquired = false;
    Ms last = 0, since = 0, stallAt = 0, cutUntil = 0, biteUntil = 0, lastShift = 0;
    float seed = 0, freeRpm = 0;
    bool stalled = false, staged = false, wasOpen = false;
    void start(const Options& cfg, const Input& in) {
        *this = {};
        mode = cfg.mode;
        gear = in.current < 0 && in.hasR ? -1 : std::clamp(in.current, 1, in.top);
        if (in.speed < .45f) gear = cfg.start;
        previous = gear;
        selector = gear < 0 ? Reverse : (gear ? Drive : Neutral);
        freeRpm = in.rpm;
    }
    // Normal stop first. A short hold also permits low-speed parking creep
    // and crossing zero between samples. A powered spin is never a request
    // to change direction. Keep the explicit N/P/1/2 selections.
    bool pedalChange(const Input& in, int intent) {
        const bool opposite = (selector == Drive && intent < 0) || (selector == Reverse && intent > 0);
        const bool aligned = std::abs(in.side) <= .35f && std::abs(in.forward) >= .25f;
        const bool crawling = aligned && (in.speed <= .65f || (in.speed <= 1.2f && intent * in.forward > .25f));
        if (!opposite || in.hand || !in.hasR || (in.speed > .45f && !crawling)) {
            creepDirection = 0;
            return false;
        }
        if (creepDirection != intent) {
            creepDirection = intent;
            creepSince = in.time;
        }
        if (in.speed > .45f && in.time - creepSince < 220) return false;
        creepDirection = 0;
        return true;
    }
    Command tick(const Options& c, const Input& in) {
        Command out;
        const auto now = in.time;
        if (mode != c.mode || now < last) {
            // In N the physical gearbox still reports the last engaged gear.
            const bool keepNeutral = mode >= 0 && mode != c.mode && !gear && (!mode || selector == Neutral);
            start(c, in);
            if (keepNeutral) {
                gear = previous = 0;
                selector = Neutral;
            }
        }
        const float ms = last ? (float)std::min<Ms>(now - last, 80) : 16.f;
        if (now - last > 200) {
            creepDirection = 0;
            drivenGear = 0;
            release = {};
        }
        // Only consecutive samples of uninterrupted, powered driving can
        // carry a fast-shift decision across frames (including early exits).
        const int allowed = now - last <= 200 ? coastingNext : 0;
        const int lastLight = now - last <= 200 ? lightGear : 0;
        coastingNext = lightGear = 0;
        const int lastDriven = drivenGear;
        drivenGear = 0;
        const bool newSelection = !acquired;
        acquired = true;
        last = now;
        const bool stopped = in.speed <= .45f;
        const bool manual = !c.mode;
        const bool needsClutch = manual && c.manualClutch && !(in.armed && c.armed);
        const bool useClutch = manual && in.clutch && !(in.armed && c.armed);
        const bool canShift = !lastShift || now - lastShift >= 45;
        // The selector is ordered P R N D 2 1. In D a pad upshift used to
        // select the 2 range, then 1, clamping the box even at speed.
        // Temporary paddle shifts are consumed before selector handling.
        // Keep deliberate keyboard range selection and N -> D intact.
        const bool atDrive = !manual && selector == Drive && in.padShift && in.shift > 0;
        const int shift = canShift && !atDrive ? std::clamp(in.shift, -1, 1) : 0;
        const int intent = c.mode && c.pedals ? pedalIntent(in) : 0;
        // Read the physical triggers before R remaps the accelerator to the brake.
        const bool launchInput = c.launch && in.hand && in.gas >= launchThrottle && in.brake < .1f;
        // A firm two-pedal burnout is forward even if the brake arrived first.
        // Leave partial overlap during parking and handbrake use alone.
        const bool burnoutInput = !in.hand && in.gas >= .75f && in.brake >= .75f;
        bool returningToDrive = false;
        if (c.mode) {
            if (in.neutral || shift || !c.pedals) creepDirection = 0;
            // On reacquisition a spinning car can briefly report native R. In pedal
            // mode, adopting R then turns the already-held accelerator into full brake.
            // A previously selected R still brakes normally with R2 until stopped.
            if (newSelection && c.pedals && !shift && !in.neutral && in.hasR && in.current < 0 && selector != Neutral) {
                if (launchInput || burnoutInput)
                    selector = Reverse; // Apply the same stop check even on the first sample.
                else if (in.gas > .2f && in.brake < .05f)
                    selector = Drive;
            }
            // Both starts need first gear at rest. Only launch uses the handbrake.
            const bool forwardStart = selector == Reverse && in.hasR && in.speed <= .10f && (launchInput || burnoutInput);
            if (in.neutral)
                selector = Neutral;
            else if (shift) {
                int next = std::clamp(selector + shift, 0, 5);
                if ((next != Park && next != Reverse) || stopped) {
                    if (next != Reverse || in.hasR) selector = next;
                }
                lastShift = now;
            } else if (c.pedals && (pedalChange(in, intent) || forwardStart)) {
                returningToDrive = forwardStart || intent > 0;
                selector = returningToDrive ? Drive : Reverse;
                if (forwardStart) out.force = 1;
                slideUntil = 0;
            }
            if (selector == Reverse && !in.hasR) selector = Neutral;
            gear = selector == Reverse ? -1 : selector < Drive ? 0 : std::clamp(in.current, 1, in.top);
            if (out.force) gear = out.force;
        } else {
            if (in.neutral)
                gear = 0;
            else if (shift) {
                const int next = std::clamp(gear + shift, in.hasR ? -1 : 0, in.top);
                if ((!needsClutch || useClutch || !next) && (next != -1 || stopped)) {
                    if (c.cut && next > gear && gear > 0) cutUntil = now + 65;
                    gear = next;
                    lastShift = now;
                }
            }
        }
        const bool reverse = gear < 0;
        const bool park = c.mode && selector == Park;
        const bool reversePedals = reverse && c.mode && c.pedals;
        // While still rolling backwards, brake instead of feeding reverse torque.
        const bool brakingInR = in.gas >= .15f && in.gas > in.brake;
        const float gas = reversePedals ? (brakingInR || burnoutInput ? 0.f : in.brake) : in.gas;
        const float brake = reversePedals ? (intent < 0 ? 0.f : in.gas) : in.brake;
        const float load = in.rpm / std::max(1.f, in.redline);
        // In D, give a powered slide the normal automatic gearbox. Otherwise a
        // transient reverse target causes a forced forward gear and clutch reset
        // every tick. Use hysteresis when the car rotates through zero velocity.
        if (!manual && !returningToDrive && selector == Drive && !in.customRatio && gas > .15f && brake < .05f) {
            if (in.sliding() || (in.speed > .45f && (in.current < 0 || in.target < 0)))
                slideUntil = now + 240;
            if (now < slideUntil) {
                out.nativeDrive = true;
                out.hi = in.top;
                held = 0;
                cutUntil = biteUntil = stallAt = 0;
                staged = wasOpen = stalled = false;
                release = {};
                previous = gear;
                return out;
            }
        } else {
            slideUntil = 0;
        }
        if (!gear || !needsClutch || !c.stall || useClutch) {
            stallAt = 0;
            stalled = false;
        } else if (in.speed > 1.0f || gas > .15f || in.hand) {
            // Extra throttle can prevent a stall, but a stalled manual needs N or clutch.
            stallAt = 0;
        } else if (!stallAt)
            stallAt = now;
        else if (now - stallAt >= 380)
            stalled = true;
        out.stall = stalled;
        const bool launch = launchInput && !stalled && gear == 1 && in.speed < 1.f;
        out.neutral = !gear && !park;
        if (out.neutral) {
            // N overrides a pending manual shift. Free revs must not become
            // launch assist when the driver goes back into gear.
            cutUntil = biteUntil = 0;
        }
        const bool open = !gear || useClutch || now < cutUntil || launch || stalled;
        if ((staged || release.ready) && c.launchRelease)
            biteUntil = 0;
        else if (!open && wasOpen && previous != 0 && gas > .4f && c.bite && freeRpm > 0.f)
            biteUntil = now + (c.bite == 2 ? 185 : 90);
        if (launch) {
            if (!staged) {
                since = now;
                seed = in.rpm;
            }
            const float target = launchTarget(c, in);
            const float first = std::clamp(seed, in.idle, target);
            const Ms rise = Ms(std::ceil((target - first) / 8.f));
            const Ms elapsed = now - since;
            out.stage = true;
            if (elapsed < rise)
                out.rev = first + 8.f * float(elapsed);
            else {
                const Ms cycle = std::clamp(c.launchMs, 40, 200);
                const float f = float((elapsed - rise) % cycle) / float(cycle);
                out.rev = std::max(in.idle, target - launchDrop(c, in, target) * (f < .3f ? f / .3f : (1 - f) / .7f));
                out.pulse = true;
            }
            freeRpm = out.rev;
        } else if (open && now >= cutUntil && !stalled) {
            if (!wasOpen) freeRpm = in.rpm;
            const float target = in.idle + (in.redline - in.idle) * gas;
            freeRpm += std::clamp(target - freeRpm, -5.f * ms, 10.f * ms);
            out.rev = std::clamp(freeRpm, in.idle, in.redline);
        } else if (stalled)
            out.rev = 0;
        else if (now < biteUntil && c.bite && gas > .4f)
            out.rev = std::min(in.redline, std::max(in.rpm, freeRpm * (c.bite == 2 ? .91f : .78f)));
        staged = launch;
        wasOpen = open;
        out.disengage = open;
        if (open) {
            out.throttle(0);
            out.braking(park ? 1.f : brake);
        } else if (reverse) {
            out.throttle(-gas);
            out.braking(brake);
        } else if (c.limiter && in.rpm > in.redline && gas > .2f) {
            // Bound actual overshoot only. Never renew a zero-throttle input at
            // redline: when wheels spin, consecutive pedal overrides overlap.
            out.rev = in.redline;
        } else if (c.creep && !needsClutch && gear == 1 && in.speed < 2.1f && gas < .03f && brake < .03f && !in.hand) {
            out.throttle(.028f * c.creep * (1.f - in.speed / 2.1f));
        }
        if (gear > 0 && !open && gas < .04f && brake < .03f && !in.hand && in.speed > 2.f) {
            if (c.brake == 0) out.disengage = true;
            if (c.brake == 2) out.braking(std::clamp(.095f * load, 0.f, .1f));
        }
        if (out.neutral) {
            // Physical index 0 can be reverse. Neutral is an open driveline,
            // not a request to keep forcing the last physical gear.
            out.hi = in.top;
            held = 0;
        } else if (manual && gear > 0) {
            // Hold the permitted range. A force on an already engaged gear
            // resets the shift progress, clutch and effective ratio every tick.
            out.lo = out.hi = gear;
            out.ownRange = true;
            if (gear != in.current) out.force = gear;
            held = 0;
        } else if (gear <= 0) {
            out.lo = out.hi = out.force = gear ? gear : std::clamp(in.current, 1, in.top);
            held = 0;
        } else {
            const int top = std::min(in.top, selector == Second ? 2 : selector == First ? 1 : in.top);
            out.hi = top;
            // A gentle start is not coasting. Leave first open to the automatic
            // gearbox under power and let a pending 1 -> 2 shift finish on lift.
            const bool leavingFirst = in.current == 1 && (gas > 0.f || (in.target == 2 && in.speed >= 2.f));
            if (c.coast && selector == Drive && !leavingFirst && !in.acceleratorHeld &&
                gas <= 0.f && brake < .05f && !in.hand) {
                if (!held) held = std::clamp(gear, 1, top);
                if (in.speed < 2.f)
                    held = 1;
                else if (allowed == in.current && allowed > 0)
                    held = std::min(top, in.current);
                else if (load > .94f && in.current > held)
                    held = std::min(top, in.current);
                else if (in.current < held && in.current > 0 && in.speed < 5.f * (held - 1))
                    held = in.current;
                out.lo = out.hi = held;
                if (load > .94f)
                    out.hi = std::min(held + 1, top);
                else if (held > 1 && (in.speed < 4.f || (in.speed <= 5.f * (held - 1) && load < .24f)))
                    out.lo--;
                if (out.lo != out.hi) coastingNext = out.hi > held ? out.hi : out.lo;
            } else {
                held = 0;
                const bool lowWait = c.fast && !open && lastLight > 0 && lastLight == in.current &&
                                     now < lightUntil && selector == Drive && !in.customRatio &&
                                     gas > 0.f && gas < .8f && brake < .05f && !in.hand &&
                                     in.speed > 1.f && in.rpm < in.redline * .97f && in.target >= in.current;
                if (lowWait) {
                    lightGear = in.current;
                    out.hi = in.current;
                    out.ownRange = true;
                } else if (c.fast && !open && gas > .08f && brake <= .05f && !in.hand && in.current > 0 && in.target >= 1 &&
                    in.target <= top && !out.force) {
                    int next = in.target;
                    const bool regularD = selector == Drive && in.speed > 1.f && in.current <= top && !in.customRatio;
                    if (regularD && (gas >= .8f || (lastDriven && now < settleUntil && gas >= .70f))) {
                        // Fast mode completes a shift before the next engine
                        // speed sample. Ignore follow-up requests on stale RPM,
                        // even when the native box has already switched gears.
                        const bool continuous = lastDriven > 0 && lastDriven <= top;
                        const int from = continuous ? lastDriven : in.current;
                        if (!continuous) settleUntil = 0;
                        if (now < settleUntil)
                            next = from;
                        else if (next > from) {
                            next = from + 1;
                            settleUntil = now + 140;
                        }
                        drivenGear = next;
                    } else if (regularD && next > in.current) {
                        // Allow the first request immediately, then give the engine
                        // time to settle before accepting another upshift at light load.
                        lightGear = next = in.current + 1;
                        const float soft = std::clamp((.8f - gas) / .55f, 0.f, 1.f);
                        lightUntil = now + 140 + Ms(180.f * soft);
                        out.hi = next;
                    }
                    if (next != in.current || next != in.target || previous != next) out.force = next;
                }
            }
            if (out.force) gear = out.force;
        }
        release.update(c, in, gear, out);
        // A manual throttle cut can open and close the clutch without a
        // free-rev sample. Don't let it reuse the staged RPM in second gear.
        if (out.launched && out.assisting) freeRpm = 0.f;
        previous = gear;
        return out;
    }
};
// For comparing launches on the same road. Measure from handbrake release
// using the game's speed samples BEFORE applying commands. Clock is real time.
struct LaunchTimer {
    bool running = false;
    Ms start = 0, last = 0;
    float speed = 0, to50 = 0, to100 = 0;
    void sample(const Input& x, const Command& y, int gear) {
        if (y.launched) {
            *this = {};
            if (x.speed > .45f) return;
            running = true;
            start = last = x.time;
            speed = x.speed * 3.6f;
        }
        if (!running) return;
        if (x.time < last || x.time - last > 200 || x.time - start > 20000 || x.hand || x.brake >= .1f ||
            x.gas < .75f || gear < 1 || y.nativeDrive || x.sliding() || x.customRatio) {
            running = false;
            return;
        }
        const float current = x.speed * 3.6f;
        auto crossing = [&](float kph) {
            return .001f * (float(last - start) + float(x.time - last) * (kph - speed) / (current - speed));
        };
        if (!to50 && speed < 50 && current >= 50) to50 = crossing(50);
        if (speed < 100 && current >= 100) {
            to100 = crossing(100);
            running = false;
        }
        last = x.time;
        speed = current;
    }
};
// Visual request only. Map pedal travel to smoke with a soft knee and a
// time-based fade. A gap in sampling or a change of mode clears the envelope.
struct Exhaust {
    Ms last = 0;
    float level = 0;
    float sample(const Options& cfg, const Input& x, bool free) {
        if (!cfg.smoke || (!free && cfg.smoke == 1)) {
            level = 0;
            last = 0;
            return -1.f; // leave this frame to the vehicle
        }
        const float strength = cfg.density / 100.f;
        if (free) {
            last = 0;
            level = 0;
            return std::clamp(x.gas * strength, 0.f, 1.f);
        }
        // Show a short plume under load, with little smoke at cruising throttle.
        const float pedal = std::clamp((x.gas - .30f) / .70f, 0.f, 1.f);
        const float revs = std::clamp((x.rpm - x.idle) / std::max(1.f, x.redline - x.idle), 0.f, 1.f);
        const float demand = pedal * pedal * (3.f - 2.f * pedal);
        const float target = std::min(1.f, strength * demand * (.40f + .60f * revs));
        if (!last || x.time < last || x.time - last > 300)
            level = target;
        else {
            const float dt = float(x.time - last) * .001f;
            level += std::clamp(target - level, -4.f * dt, 7.f * dt);
        }
        last = x.time;
        return level;
    }
};
struct Rhythm {
    Ms last = 0, due = 0;
    Ms firstShiftUntil = 0, previousSample = 0;
    int previous = 0, count = 0, gap = 0, releaseLeft = 0;
    bool burstUp = false;
    float lastRpm = 0, lastGas = 0;
    bool pulse(Ms now, int interval) {
        if (last && now >= last && now - last < Ms(interval)) return false;
        last = now;
        return true;
    }
    bool shouldPop(const Options& c, const Input& in, int gear, const Command& out, bool jake) {
        const int before = previous;
        const float rpm = out.neutral && out.rev >= 0.f ? out.rev : in.rpm;
        const float peak = std::max(lastRpm, rpm);
        const bool lift = lastGas > .3f && in.gas < .05f;
        lastGas = in.gas;
        previous = gear;
        lastRpm = rpm;
        // The engine assist must be gone before the shift. Remember just the
        // pending exhaust event past that point, while still accelerating.
        if (out.launched && out.assisting && c.up.on && c.firstShiftPops)
            firstShiftUntil = in.time + 4000;
        else if (firstShiftUntil && (in.time > firstShiftUntil || in.time - previousSample > 200 ||
                 !c.launch || !c.launchRelease || !c.up.on || in.hand || in.gas < .75f || in.brake >= .10f ||
                 out.nativeDrive || in.customRatio || in.sliding()))
            firstShiftUntil = 0;
        previousSample = in.time;
        const bool firstShift = firstShiftUntil && before == 1 && gear == 2;
        if (gear != 1) firstShiftUntil = 0;
        if (!out.assisting || !c.launchPops || gear != 1)
            releaseLeft = 0;
        else if (out.launched)
            releaseLeft = c.releasePops;
        if (!gear || gear != before || out.stage || (count && !(burstUp ? c.up : c.down).on)) count = 0;
        if (out.stage) return c.launchPops && out.pulse && pulse(in.time, c.launchMs);
        if (before > 0 && gear > 0 && gear != before) {
            const Burst& b = gear > before ? c.up : c.down;
            if (b.on && peak >= shiftMinimum(c, in, gear > before)) {
                burstUp = gear > before;
                count = firstShift && c.firstShiftPops ? c.firstShiftPops : b.count;
                gap = b.interval;
                due = in.time;
            }
        }
        if (count && in.time >= due) {
            if (in.time - due > 350)
                count = 0;
            else {
                --count;
                due = in.time + gap;
                last = in.time;
                return true;
            }
        }
        if (releaseLeft && pulse(in.time, c.launchMs)) {
            --releaseLeft;
            return true;
        }
        if (c.limitPops && std::max(rpm, out.rev) >= in.redline * .975f && in.gas > .75f && pulse(in.time, c.limitMs))
            return true;
        if (c.freePops && !gear && lift && peak > in.idle + 700 && pulse(in.time, 100)) return true;
        if (jake && c.jakeSound && pulse(in.time, 145 - c.jakeLevel * 20)) return true;
        return false;
    }
};
} // namespace drive

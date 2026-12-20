// Per-vehicle drive settings, automatic gear selection, exhaust and telemetry.
#pragma once
#include "drivetrain_logic.h"
#include <array>
namespace drive::tuning {
inline constexpr int originalStyle = 0, nativeLiftStyle = 1;
inline constexpr bool rumbleStyle(int style) { return style == nativeLiftStyle; }
// Keep the two existing on-disk IDs for rollback. Retired presets use the new default.
inline constexpr int storedStyle(int style) { return rumbleStyle(style) ? 6 : 0; }
inline constexpr int menuStyle(int saved) { return saved == 0 ? originalStyle : nativeLiftStyle; }
struct Tune {
    bool burble = false, fade = true, coastBurble = false;
    int style = nativeLiftStyle, intensity = 38, minRpm = 5000, minLoad = 50, duration = 2000, gap = 105, jitter = 45,
        chance = 100;
    bool guard = false, paddles = false, lamp = false;
    int holdSec = 5, shiftPct = 0, flashPct = 90;
    bool pedals = false, globe = false, drift = false, prediction = false, timing = false, quarter = false,
         brake = false;
    bool rolling = false, delta = false, graph = false, records = false;
    int from = 80, to = 160, angle = 15;
    bool measure() const { return quarter || brake || rolling || delta || records || graph; }
    bool anyHUD() const { return pedals || globe || drift || prediction || timing || measure(); }
};
inline int overrunMinimum(const Options& c, const Tune& t, const Input& x) {
    return c.rpmMode ? rpmAt(x.redline, c.burblePct) : t.minRpm;
}
struct Ratios {
    float value[17]{};
    float predict(const Input& x, int next) const {
        if (x.current < 1 || x.current > 16 || next < 1 || next > x.top || next > 16 || x.customRatio) return 0;
        float a = value[x.current], b = value[next];
        if (!(a > 0 && a < 100 && b > 0 && b < 100)) return 0;
        float p = x.rpm * b / a;
        return std::isfinite(p) && p > 0 ? p : 0;
    }
};
struct Note {
    float intensity = 1.f;
    float db = 0.f;
    bool nativeLift = false;
};
inline Note timbre(const Tune& t, float progress) {
    if (!rumbleStyle(t.style)) return {};
    float f = t.fade ? 1.f - .8f * std::clamp(progress, 0.f, 1.f) : 1;
    const float raw = .01f * t.intensity;
    return {std::clamp(raw * f, .01f, 1.f), -8.f * (1.f-f), true};
}
struct Sound {
    Ms last = 0, loaded = 0, expires = 0, next = 0, begin = 0, end = 0;
    unsigned previewNoise = 137;
    bool shot = false, armed = false, preview = false, singleLift = false;
    int gear = 0;
    int observed = 0, lower = 0;
    Ms lowerUntil = 0;
    unsigned noise = 137;
    Note note{};
    static bool parked(const Input& x) { return x.speed < .35f && x.gas < .05f; }
    bool startingLiftPreview() const { return preview && shot && note.nativeLift && last == begin; }
    bool keepLift(const Tune& t, const Input& x) const {
        if (!rumbleStyle(t.style) || end <= x.time) return false;
        if (preview) return parked(x);
        return t.burble && x.speed > 3.f && x.gas < .05f && x.brake < .15f && !x.hand;
    }
    void acceptedLift(Ms now, unsigned gap) {
        // The emitter reports clip length plus its scheduling margin. One
        // preview must never schedule a second clip, even on a slow frame.
        if (preview && singleLift) end = next = std::min(end, now + gap);
        else next = std::max(next, now + gap);
    }
    unsigned draw() {
        noise = noise * 1664525u + 1013904223u;
        return noise >> 8;
    }
    void cancel() {
        begin = end = next = loaded = expires = 0;
        armed = shot = preview = singleLift = false;
        observed = lower = 0;
        lowerUntil = 0;
    }
    void play(const Input& x, const Tune& t, bool test) {
        preview = test;
        singleLift = false;
        if (test) previewNoise = 137;
        begin = x.time;
        // Leave the actual pedal release to the game. Follow it with this
        // car's own event, keeping its built-in cooldown intact.
        // Reserve half the window for the first request even at low frame rates.
        const int delay = std::min(std::clamp(t.gap, 75, 135), t.duration / 2);
        next = begin + (rumbleStyle(t.style) ? (test ? 0 : delay) : 35);
        end = begin + t.duration;
    }
    void tick(const Tune& t, const Input& x, const Command& y, int g, bool shift, bool regular, bool samplePop,
              bool sampleRun, bool blocked, const Options* options = nullptr) {
        const Ms now = x.time;
        shot = false;
        const bool interrupted = last && (now <= last || now - last > 180);
        const bool running = x.rpm >= x.idle * .70f && !y.stall;
        last = now;
        const bool parkedLift = rumbleStyle(t.style) && parked(x) && (samplePop || sampleRun || preview);
        if (!running || interrupted || blocked || y.stage || y.launched || y.assisting ||
            (!parkedLift && (g < 0 || x.customRatio))) {
            cancel();
            gear = g;
            return;
        }
        const bool stopped = parkedLift || (parked(x) && (!y.disengage || y.neutral) && x.rpm < x.idle * 1.65f);
        const bool changed = g != gear;
        gear = g;
        bool revving = g > 0 && !y.disengage && !x.clutch && !x.hand && !x.sliding() && !y.nativeDrive;
        const bool drive = revving && x.speed > 3 && x.forward > x.speed * .65f && x.brake < .15f;
        const bool liftAllowed = drive && x.rpm >= (options ? overrunMinimum(*options, t, x) : t.minRpm);
        if (!liftAllowed || changed || shift) {
            loaded = expires = 0;
            armed = false;
        }
        if (liftAllowed && !changed && !shift) {
            if (x.gas >= t.minLoad * .01f) {
                if (!loaded) loaded = now;
                if (now - loaded >= 175) armed = true;
                expires = now + 320;
            } else {
                loaded = 0;
                if (now > expires) armed = false;
                if (armed && x.gas < .05f) {
                    armed = false;
                    if (t.burble && draw() % 100 < unsigned(t.chance)) play(x, t, false);
                }
            }
        }
        if (!t.burble || !liftAllowed || shift || changed || x.gas > .12f || regular ||
            (rumbleStyle(t.style) && x.gas >= .05f)) {
            if (!preview) end = 0;
        }
        // A confirmed shift into a lower forward gear can bring RPM back
        // above the threshold without a second pedal press. The controller's
        // requested gear can lead the physical gearbox by one or more ticks.
        const bool rolling = t.burble && t.coastBurble && rumbleStyle(t.style) &&
            x.current > 0 && g > 0 && !x.neutral && !y.neutral && x.speed > 3.f &&
            x.forward > .65f*x.speed && !x.sliding() && !x.hand && !y.nativeDrive &&
            x.brake < .15f && x.gas < .05f;
        if (!rolling || now > lowerUntil || x.current != lower) lower = 0;
        if (rolling && observed > x.current && observed <= x.top) {
            lower = x.current;
            lowerUntil = now + 450;
            end = 0;
            armed = false;
            loaded = expires = 0;
        }
        observed = rolling ? x.current : 0;
        if (lower && !regular && !changed && !shift && liftAllowed &&
            g == lower && x.target == lower && !preview) {
            lower = 0;
            if (draw() % 100 < unsigned(t.chance)) play(x, t, false);
        }
        if (sampleRun && stopped) play(x, t, true);
        if (preview && !stopped) end = 0;
        if (end <= now) {
            preview = false;
            end = 0;
        }
        if (regular) {
            end = 0;
            preview = false;
            return;
        }
        if (samplePop && stopped) {
            if (rumbleStyle(t.style)) {
                play(x, t, true);
                singleLift = true;
                // Bounded until acceptedLift supplies the selected clip length.
                end = next = now + 3525;
            } else {
                end = 0;
                preview = false;
            }
            shot = true;
            note = timbre(t, 0);
            return;
        }
        if (end && now >= next) {
            const float p = float(now - begin) / float(end - begin);
            note = timbre(t, p);
            shot = true;
            if (preview) previewNoise = previewNoise * 1664525u + 1013904223u;
            const int variation = int((preview ? previewNoise >> 8 : draw()) % (2 * t.jitter + 1)) - t.jitter;
            const float ms = t.gap * (1.f + variation * .01f) * (t.fade ? 1.f + .9f * p : 1.f);
            // Schedule against the preceding deadline so slow frames don't
            // continually stretch the sequence. Never issue catch-up bursts.
            if (rumbleStyle(t.style))
                next = std::max(now + 65, next + Ms(std::max(65.f, ms)));
            else
                next = std::max(now + 50, next + Ms(std::max(55.f, ms)));
        }
    }
};

// Hold both gearbox bounds for the whole high-load period. Otherwise a
// native downshift can undo our upshift as soon as the short shift delay ends.
struct PowerShift {
    int selected = 0;
    Ms settleUntil = 0;
    float lastSpeed = 0.f;
    int direction = 0;

    static bool valid(const Ratios& rs, int top) {
        if (top < 2 || top > 16) return false;
        for (int i = 1; i <= top; i++) {
            const float r = rs.value[i];
            if (!(r > 0.f && r < 100.f) || (i > 1 && r >= rs.value[i - 1])) return false;
        }
        return true;
    }
    // A very low user setting cannot put the next gear below idle.
    // Always use the same boundary for both directions of a gear pair.
    static float boundary(const Ratios& rs, int lower, float idle, float target) {
        return std::max(target, 1.22f * idle * rs.value[lower] / rs.value[lower + 1]);
    }
    int choose(const Input& x, const Ratios& rs, int pct, bool available) {
        if (!available || pct <= 0 || x.gas < (selected ? .63f : .78f) || x.brake >= .05f || x.current < 1 ||
            x.current > x.top || selected > x.top || !valid(rs, x.top) ||
            !(x.rpm > 0.f && x.idle > 0.f && x.redline > x.idle)) {
            *this = {};
            return 0;
        }
        if (!selected) selected = x.current;
        const float target = .01f * std::clamp(pct, 1, 100) * x.redline;
        // A sample still in the previous gear is not RPM feedback for
        // another shift. Keep the pending request for a short time only.
        if (x.current != selected) {
            const auto estimated = rs.predict(x, selected);
            if (std::abs(x.current - selected) > 1 || estimated <= 0.f ||
                (x.current > selected && estimated > x.redline * .985f) ||
                (x.time >= settleUntil && estimated < x.idle * .95f)) {
                selected = x.current;
                direction = 0;
                settleUntil = x.time + 180;
            }
            return selected;
        }
        if (x.time < settleUntil) return selected;
        const int gear = selected;
        if (gear < x.top) {
            float threshold = boundary(rs, gear, x.idle, target);
            const bool risingAgain = direction != -1 || x.speed > lastSpeed * 1.04f || x.rpm >= threshold * 1.10f ||
                                     x.rpm >= .975f * x.redline;
            if (risingAgain && x.rpm >= threshold && rs.predict(x, gear + 1) >= 1.18f * x.idle) {
                ++selected;
                direction = 1;
                lastSpeed = x.speed;
                settleUntil = x.time + 210;
                return selected;
            }
        }
        if (gear > 1) {
            float previous = boundary(rs, gear - 1, x.idle, target);
            const float lowerRPM = rs.predict(x, gear - 1);
            // Shift back only when genuinely bogging. A rev dip after
            // engagement at the same road speed must not trigger hunting.
            const float limit = std::max(1.09f * x.idle, .49f * target);
            const bool slowed = direction != 1 || x.speed < lastSpeed * .90f || x.rpm < x.idle * .90f;
            if (slowed && x.rpm < limit && lowerRPM > x.rpm && lowerRPM < previous * .84f &&
                lowerRPM < x.redline * .92f) {
                --selected;
                direction = -1;
                lastSpeed = x.speed;
                settleUntil = x.time + 260;
            }
        }
        return selected;
    }
};
// On a large throttle lift the native shift point falls slowly. It can hold
// first for seconds and then request several gears at nearly constant speed.
// Only intervene in fast D. Let the native box decide every gear after second.
struct LiftShift {
    int gear = 0;
    Ms lightSince = 0, shifted = 0;
    bool fromPower = false;
    float secondSpeed = 0.f, lightPedal = 0.f;

    bool update(const Input& x, const Ratios& rs, bool available) {
        if (!available || x.brake >= .05f || x.speed < 3.f || x.target < 1 ||
            x.top < 2 || !PowerShift::valid(rs, x.top) || !(x.redline > x.idle && x.idle > 0.f)) {
            *this = {};
            return false;
        }
        // Pace the sequence out of first only. An isolated highway shift
        // does not start a hold, and a fresh acceleration cancels it.
        if (shifted && x.time - shifted > 3000) shifted = 0;
        if ((gear == 1 || shifted) && x.current > gear) shifted = x.time;
        if (x.current < gear || x.gas >= .80f) *this = {};
        gear = x.current;
        if (gear != 1) {
            if (gear != 2 || x.time - shifted >= 2400 || x.speed < .90f * secondSpeed ||
                x.rpm < 1.25f * x.idle)
                secondSpeed = 0.f;
            lightSince = 0;
            fromPower = false;
            return false;
        }
        if (x.gas >= .80f) fromPower = true;
        if (x.gas >= .80f || (x.gas <= 0.f && !x.acceleratorHeld)) {
            lightSince = 0;
            return false;
        }
        // Wait for the pedal to settle. A gradual release all the way
        // to zero must still enter the user's coast mode in the same gear.
        if (!lightSince || x.gas < lightPedal - .09f) {
            lightSince = x.time;
            lightPedal = x.gas;
        }
        const float minimum = fromPower ? .39f + .30f * x.gas : .55f + .30f * x.gas;
        if (x.time - lightSince < (fromPower ? 145u : 300u) || x.target != 1 ||
            x.rpm < minimum * x.redline || x.speed < 4.5f ||
            rs.predict(x, 2) < std::max(1.55f * x.idle, (.19f + .22f * x.gas) * x.redline))
            return false;
        secondSpeed = x.speed;
        return true;
    }
    bool wait(const Input& x) const {
        if (!shifted || x.gas >= .80f || (x.target < x.current && !secondSpeed) ||
            (x.gas <= 0.f && !x.acceleratorHeld))
            return false;
        // The first RPM sample can still belong to the previous gear.
        if (x.time - shifted >= 140 && x.rpm >= x.redline * .91f) return false;
        const float light = std::clamp((.80f - x.gas) / .55f, 0.f, 1.f);
        return x.time - shifted < Ms(520.f + 310.f * light);
    }
};
struct SelectorControl {
    LiftShift lift;
    int holdGear = 0, request = 0, actualMs = -1, pendingTap = 0;
    float firstPerSpeed = 0;
    Ms last = 0, holdUntil = 0, settle = 0, requestAt = 0, denied = 0;
    float up = 0, down = 0;
    PowerShift power;
    void observe(const Input& x) {
        if (!last || x.time <= last || x.time - last > 180) *this = {};
        last = x.time;
        if (request && x.current == request) {
            actualMs = int(x.time - requestAt);
            request = 0;
        }
        if (request && x.time - requestAt > 1100) request = 0;
    }
    Command tick(Box& b, Options opt, const Tune& t, const Input& x, const Ratios& rs, bool blocked) {
        observe(x);
        Input p = x;
        up = rs.predict(x, x.current + 1);
        down = rs.predict(x, x.current - 1);
        const bool straight = !blocked && !x.neutral && !x.hand && !x.customRatio && !x.sliding() && !x.clutch &&
                              x.current > 0 && x.current <= x.top && x.top > 1 && x.speed > 1.3f &&
                              x.forward > .6f * x.speed;
        const bool normal = straight && x.speed > 3.f;
        const bool automatic = opt.mode && b.selector == Drive && b.mode == opt.mode;
        const bool inD = normal && automatic && x.speed > 6.f;
        int tap = 0;
        if (opt.mode && b.selector == Drive && t.paddles && x.speed > 6.f && !x.neutral) {
            if (inD) tap = x.shift;
            p.shift = 0;
        }
        // An open clutch can let the engine fall to idle. Retain the last
        // road-speed estimate before neutral so N -> 1 cannot bypass the guard.
        if (x.speed <= 2.f || x.customRatio || !t.guard) firstPerSpeed = 0;
        else if (b.gear > 0 && x.current == b.gear && !x.sliding() && !x.clutch &&
                 !b.wasOpen && x.rpm > x.idle * 1.05f)
            firstPerSpeed = rs.predict(x, 1) / x.speed;
        if (!opt.mode && t.guard && x.speed > 2.f && !x.customRatio && !x.neutral) {
            const bool lower = x.shift < 0 && b.gear > 1;
            const bool fromN = x.shift > 0 && !b.gear;
            const float first = rs.predict(x, 1);
            const float limit = x.redline * .985f;
            if ((lower && (!down || b.gear != x.current || down > limit)) ||
                (fromN && (!first || std::max(first, firstPerSpeed * x.speed) > limit))) {
                p.shift = 0;
                denied = x.time + 700;
            }
        }
        if (!inD || !t.paddles || x.time >= holdUntil || holdGear > x.top ||
            (x.time >= settle && (x.rpm >= .977f * x.redline || x.rpm < x.idle * 1.1f))) {
            holdGear = pendingTap = 0;
            settle = 0;
        }
        // Buffer at most one more tap, then check the actual gear and RPM again.
        // Cancellation, menu/phone priority and loss of D invalidate it immediately.
        if (holdGear && x.time < settle) {
            if (tap) pendingTap = tap;
            tap = 0;
        } else if (pendingTap) {
            if (!tap && holdGear == x.current) tap = pendingTap;
            pendingTap = 0;
        }
        if (tap) {
            const int g = x.current + tap;
            const float pred = rs.predict(x, g);
            if (pred >= x.idle * .95f && pred < x.redline * .98f) {
                holdGear = g;
                holdUntil = x.time + 1000 * t.holdSec;
                settle = x.time + 180;
            } else
                denied = x.time + 700;
        }
        const bool drive = straight && automatic && !holdGear && !b.staged && !b.release.active && !b.release.ready &&
                           x.time >= b.slideUntil && (!p.shift || (p.padShift && p.shift > 0));
        int selected = power.choose(x, rs, t.shiftPct, drive);
        if (holdGear) selected = holdGear;
        if (lift.update(x, rs, drive && opt.fast && !selected && !x.shift)) selected = 2;
        const bool wait = lift.wait(x);
        // Until the stock shift points catch up, do not immediately undo an
        // early 1 -> 2 at unchanged demand. Braking and kickdown always win.
        const bool protectSecond = lift.secondSpeed > 0.f && x.current == 2;
        if (wait || (protectSecond && x.target < 2)) p.target = x.current;
        if (selected) {
            // Do not feed GTA's pending target to the base fast-shift path.
            opt.fast = false;
            p.target = selected;
        } else if (x.target > 0 && x.current > 0 && x.target != x.current && x.target != request) {
            request = x.target;
            requestAt = x.time;
            actualMs = -1;
        }
        Command y = b.tick(opt, p);
        if ((wait || protectSecond) && !y.disengage && !y.nativeDrive && !y.force && y.lo <= x.current &&
            y.hi >= x.current) {
            if (wait) y.hi = x.current;
            if (protectSecond) y.lo = x.current;
            y.ownRange = true;
        }
        if (selected && b.selector == Drive && !y.disengage && !y.nativeDrive && !y.stage && !y.launched &&
            !y.assisting) {
            y.lo = y.hi = selected;
            y.force = selected != x.current ? selected : 0;
            y.ownRange = true;
            b.gear = b.previous = selected;
            b.held = b.drivenGear = 0;
            b.settleUntil = 0;
        } else if (selected) {
            power = {};
            holdGear = pendingTap = 0;
            settle = 0;
        }
        if (y.force > 0 && y.force != x.current && request != y.force) {
            request = y.force;
            requestAt = x.time;
            actualMs = -1;
        }
        return y;
    }
};

struct Track {
    float speed[101]{}; // elapsed seconds at 1% intervals of 100 km/h or 60 mph
    float eighth = 0, eighthSpeed = 0, quarter = 0, trap = 0, rolling = 0, braking = 0, zeroHigh = 0, split = 0;
};
struct Motion {
    float vx = 0, vy = 0, fx = 0, fy = 0;
    bool valid = false;
};
struct Meter {
    Track run{}, recent{}, best{};
    Ms last = 0, idle = 0, driftSince = 0;
    uint32_t clock = 0;
    float prior = 0, distance = 0, peak = 0, top = 0, brakeDistance = 0, angle = 0, driftTime = 0, gx = 0, gy = 0,
          delta = 0;
    double start = -1, rollingAt = -1;
    Motion before{};
    bool braking = false, armed = false, compare = false, metric = true;
    int from = 0, to = 0;
    static float faster(float a, float b) { return b > 0 && (!a || b < a) ? b : a; }
    void stop() {
        start = rollingAt = -1;
        idle = driftSince = last = 0;
        armed = braking = compare = false;
        angle = gx = gy = 0;
    }
    void sample(const Tune& t, const Input& x, const Command& y, int gear, Motion m, uint32_t game, bool km) {
        const Ms now = x.time;
        const float v = x.speed;
        if (metric != km) {
            *this = {};
            metric = km;
        }
        if (from != t.from || to != t.to) {
            rollingAt = -1;
            recent.rolling = best.rolling = 0;
            from = t.from;
            to = t.to;
        }
        if (!m.valid || !std::isfinite(v) || !std::isfinite(m.vx + m.vy + m.fx + m.fy) || v < 0 || v > 250) {
            stop();
            return;
        }
        if (last && (now <= last || now - last > 180 || game < clock || game - clock > 220 || game == clock ||
                     std::abs(v - prior) > std::max(5.f, (now - last) * .075f)))
            stop();
        float dt = last ? (now - last) * .001f : 0;
        const float unit = km ? 1.f / 3.6f : .44704f;
        const float low = km ? 100 * unit : 60 * unit, high = km ? 200 * unit : 130 * unit;
        if (dt > 0) {
            float dx = (m.vx - before.vx) / dt / 9.80665f, dy = (m.vy - before.vy) / dt / 9.80665f;
            float a = dt / (.12f + dt);
            gx += a * (std::clamp(dx * m.fx + dy * m.fy, -4.f, 4.f) - gx);
            gy += a * (std::clamp(dx * m.fy - dy * m.fx, -4.f, 4.f) - gy);
        }
        const float fw = m.vx * m.fx + m.vy * m.fy, side = m.vx * m.fy - m.vy * m.fx;
        angle = v >= 4 && fw > 0 ? std::atan2(side, fw) * 57.29578f : 0;
        if (std::abs(angle) >= t.angle && gear > 0) {
            if (!driftSince) driftSince = now;
            driftTime = (now - driftSince) * .001f;
        } else
            driftSince = 0;
        const bool valid = gear > 0 && (v < .5f || fw > v * .8f) && !y.nativeDrive && !x.customRatio;
        if (valid) top = std::max(top, v);
        auto at = [&](float threshold) {
            return double(last) + double(now - last) * std::clamp((threshold - prior) / (v - prior), 0.f, 1.f);
        };
        float step = dt * (prior + v) * .5f;
        // Pedal reverse may select R at 0.45 m/s before the first
        // stationary sample. Finish on road motion, not the gear letter.
        const float priorForward = before.vx * before.fx + before.vy * before.fy;
        const bool crossed =
            last && priorForward > 0.f && fw <= 0.f && prior <= 3.f && v <= 2.f && std::abs(side) < .55f;
        const bool stopped = v < .18f || crossed;
        const bool changingDirection = gear < 0 && x.brake >= .15f && v < 1.25f && fw > 0.f && std::abs(side) < .55f;
        if (braking && stopped && !x.hand && !x.customRatio && !y.nativeDrive) {
            // A sample can straddle the zero crossing. Integrate only
            // the part before zero, never the first metres in reverse.
            if (crossed)
                brakeDistance += .5f * prior * dt * priorForward / (priorForward - fw);
            else
                brakeDistance += step;
            braking = false;
            recent.braking = brakeDistance;
            best.braking = faster(best.braking, recent.braking);
        } else if ((!valid && !changingDirection) || y.nativeDrive || x.customRatio || x.hand || x.brake < .15f ||
                   v > prior + .5f) {
            braking = false;
        } else if (valid && last && prior >= low && v < low) {
            braking = true;
            brakeDistance = .5f * (low + v) * float(now - at(low)) * .001f;
        } else if (braking) {
            brakeDistance += step;
        }
        if (!valid || x.brake >= .15f || x.hand || v < peak - 2.25f) {
            start = rollingAt = -1;
            peak = v;
            compare = false;
            armed = false;
        }
        if (v <= .12f && (start < 0 || now - start > 1500)) {
            if (!idle) idle = now;
            if (now - idle >= 180) {
                armed = true;
                start = rollingAt = -1;
                peak = 0;
            }
        } else
            idle = 0;
        if (valid && last && !x.hand && x.brake < .15f) {
            if ((armed && v > .015f && (prior <= .015f || v > .12f)) || (y.launched && v < .46f)) {
                start = double(y.launched ? now : last);
                armed = false;
                run = {};
                peak = 0;
                distance = 0;
                compare = false;
            }
            if (t.to > t.from && v > prior) {
                if (prior < t.from * unit && v >= t.from * unit) rollingAt = at(t.from * unit);
                if (rollingAt >= 0 && prior < t.to * unit && v >= t.to * unit) {
                    recent.rolling = float(at(t.to * unit) - rollingAt) * .001f;
                    best.rolling = faster(best.rolling, recent.rolling);
                    rollingAt = -1;
                }
            }
            if (start >= 0) {
                if (v > prior) {
                    const int end = std::min(100, int(100 * v / low));
                    for (int i = std::max(1, int(prior * 100 / low) + 1); i <= end; i++) {
                        if (run.speed[i]) continue;
                        float time = float(at(low * i / 100.f) - start) * .001f;
                        run.speed[i] = time;
                        compare = best.speed[i] > 0;
                        delta = time - best.speed[i];
                        if (i == 100) {
                            std::copy_n(run.speed, 101, recent.speed);
                            if (!best.speed[100] || time < best.speed[100]) std::copy_n(run.speed, 101, best.speed);
                        }
                    }
                    if (!run.zeroHigh && v >= high && prior < high && run.speed[100]) {
                        run.zeroHigh = float(at(high) - start) * .001f;
                        recent.zeroHigh = run.zeroHigh;
                        recent.split = run.zeroHigh - run.speed[100];
                        best.zeroHigh = faster(best.zeroHigh, recent.zeroHigh);
                        best.split = faster(best.split, recent.split);
                    }
                }
                auto crossing = [&](float mark, float& elapsed, float& trap) {
                    if (step <= 0 || distance >= mark || distance + step < mark) return;
                    float a = std::clamp((mark - distance) / step, 0.f, 1.f);
                    elapsed = float(last - start) * .001f + a * dt;
                    trap = prior + (v - prior) * a;
                };
                if (now > start) {
                    crossing(201.168f, run.eighth, run.eighthSpeed);
                    crossing(402.336f, run.quarter, run.trap);
                    distance += step;
                }
                if (run.eighth && recent.eighth != run.eighth) {
                    recent.eighth = run.eighth;
                    recent.eighthSpeed = run.eighthSpeed;
                    if (!best.eighth || run.eighth < best.eighth) {
                        best.eighth = run.eighth;
                        best.eighthSpeed = run.eighthSpeed;
                    }
                }
                if (run.quarter && recent.quarter != run.quarter) {
                    recent.quarter = run.quarter;
                    recent.trap = run.trap;
                    if (!best.quarter || run.quarter < best.quarter) {
                        best.quarter = run.quarter;
                        best.trap = run.trap;
                    }
                }
                if ((run.quarter && run.zeroHigh) || now - start > 90000) start = -1;
            }
        }
        if (v > .12f || y.launched) armed = false;
        peak = std::max(peak, v);
        before = m;
        prior = v;
        clock = game;
        last = now;
    }
};
} // namespace drive::tuning

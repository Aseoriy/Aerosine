#pragma once
#include "drivetrain_logic.h"

namespace drive {
// Store times in seconds. Mark crossings from the unrounded road speed, never
// the speedometer digits. Metric and US results are independent, even when
// changing the display units partway through a run.
struct Split {
    float last = 0, best = 0;
    double since = -1;
    Ms finished = 0;
    bool running() const { return since >= 0; }
    float seconds(Ms now, int view) const {
        if (view == 1 && running()) return float(std::max(0., double(now) - since) * .001);
        return view == 3 ? best : last;
    }
    void finish(double when, Ms now) {
        if (!running()) return;
        const double elapsed = (when - since) * .001;
        since = -1;
        if (elapsed <= 0 || elapsed > 90) return;
        last = float(elapsed);
        if (!best || last < best) best = last;
        finished = now;
    }
};
struct Intervals {
    Split times[3]; // from rest to low, from rest to high, low to high
    bool below = false;
    void cancel() {
        for (auto& s : times) s.since = -1;
        below = false;
    }
    void begin(Ms when) {
        times[0].since = times[1].since = double(when);
        times[2].since = -1;
        below = true;
    }
    void sample(Ms last, Ms now, float prev, float speed, bool metric) {
        const float low = metric ? 100.f / 3.6f : 60.f * .44704f;
        const float high = metric ? 200.f / 3.6f : 130.f * .44704f;
        for (auto& s : times)
            if (s.running() && double(now) - s.since > 90000.) s.since = -1;
        // The small re-arm margin prevents repeated starts around the mark.
        if (speed <= low - .5f) {
            if (times[2].running()) cancel();
            below = true;
        }
        auto cross = [&](float mark) {
            return double(last) + double(now - last) * (mark - prev) / (speed - prev);
        };
        if (below && prev < low && speed >= low) {
            const double at = cross(low);
            times[0].finish(at, now);
            times[2].since = at;
            below = false;
        }
        if (prev < high && speed >= high) {
            const double at = cross(high);
            times[1].finish(at, now);
            times[2].finish(at, now);
        }
    }
};
struct Acceleration {
    Intervals units[2];
    Ms last = 0, stoppedSince = 0, lastGameTick = 0;
    uint32_t gameTime = 0;
    float previous = 0, peak = 0;
    bool stopped = false, started = false, ready = false;
    void interrupt() {
        for (auto& p : units) p.cancel();
        last = stoppedSince = lastGameTick = 0;
        stopped = started = ready = false;
        previous = peak = 0;
    }
    void sample(const Input& x, const Command& y, int gear, uint32_t gameMs) {
        const Ms now = x.time;
        const float speed = x.speed;
        if (!std::isfinite(speed) || speed < 0.f || x.sliding() || y.nativeDrive ||
            (speed > 1.f && (gear < 0 || x.forward < speed * .35f))) {
            interrupt();
            return;
        }
        if (last && (now < last || now - last > 200 || gameMs - gameTime > 250 ||
            speed - previous > std::max(5.f, float(now - last) * .12f))) interrupt();
        if (!last || gameMs != gameTime) lastGameTick = now;
        gameTime = gameMs;
        if (now - lastGameTick > 200) {
            interrupt();
            return;
        }
        // Leave completed results visible on an abort. A normal shift or a
        // short throttle lift is fine. Braking or a large speed loss ends a pull.
        if (x.brake >= .15f || x.hand || speed < peak - 2.25f || (speed <= .12f && previous > .45f)) {
            for (auto& p : units) p.cancel();
            started = false;
            peak = speed;
        }
        if (speed <= .12f) {
            if (!stopped) stoppedSince = now;
            stopped = true;
            if (now - stoppedSince >= (started ? 1500u : 180u)) {
                ready = true;
                started = false;
                for (auto& p : units) p.cancel();
            }
        } else {
            stopped = false;
        }
        // Use the same release timestamp as Last Launch. For a normal start,
        // use the last stationary observation before the first forward motion.
        const bool launch = y.launched && speed <= .45f;
        const bool moved = ready && last && speed > .12f && previous <= .12f;
        if ((launch || (moved && !started)) && !x.hand && x.brake < .15f && gear > 0) {
            for (auto& p : units) p.begin(launch ? now : last);
            started = true;
            stoppedSince = now;
            peak = speed;
        }
        if (speed > .12f || launch) ready = false;
        if (!last && !x.hand && x.brake < .15f) {
            units[0].below = speed < 60.f * .44704f;
            units[1].below = speed < 100.f / 3.6f;
        }
        if (last && now > last && !x.hand && x.brake < .15f) {
            for (int i = 0; i < 2; ++i) units[i].sample(last, now, previous, speed, i == 1);
        }
        peak = std::max(peak, speed);
        previous = speed;
        last = now;
    }
};

struct LaunchLight {
    Ms readyAt = 0, releasedAt = 0;
    void sample(int mode, const Input& x, const Command& y, int gear) {
        if (!mode || x.time < readyAt || x.time < releasedAt) {
            *this = {};
        } else if (y.stage && y.pulse) {
            if (!readyAt || releasedAt) readyAt = x.time;
            releasedAt = 0;
        } else if (y.launched) {
            releasedAt = x.time;
        } else if (!releasedAt || x.time - releasedAt >= 420 || gear != 1 || x.gas < .75f ||
                   x.hand || x.brake >= .1f || y.nativeDrive) {
            *this = {};
        }
    }
    float intensity(int mode, Ms now) const {
        if (!mode || (!readyAt && !releasedAt) || now < readyAt || now < releasedAt) return 0.f;
        if (releasedAt) return std::max(0.f, 1.f - float(now - releasedAt) / 420.f);
        if (mode == 1) return .68f;
        // Smooth pulse confined to the instrument, independent of pop rate.
        return .67f + .33f * std::cos(float((now - readyAt) % 700) * (6.2831853f / 700.f));
    }
};
} // namespace drive
